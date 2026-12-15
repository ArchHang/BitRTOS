/**
 * @file    port.c
 * @brief   Arm GNU Cortex-M23 整数端口，单核、特权线程。
 *
 * @details 与同版本的 Core/Inc 和 Core/Private 头文件一起使用，每个工程仅编译一个端口。
 *          初始栈为 10 字软件帧和 8 字硬件基本帧，BSP 提供时钟和异常向量。
 *          C 无法直接切换 PSP 或执行异常返回，裸异常入口必须保留 LR 和 MSP。
 */
#if !defined(__ARM_ARCH_8M_BASE__)
#error "The selected Cortex-M23 port does not match the target architecture"
#endif

#include "rtos_port.h"
#include "rtos_internal.h"
#include "rtos_sched.h"
#include "rtos_task.h"
#include "rtos_perf.h"

#if !defined(__GNUC__) || !defined(__thumb__) || defined(__ARMEB__)
#error "Use little-endian Arm GNU Thumb code"
#endif

#if defined(__ARM_FP) && (__ARM_FP != 0)
#error "Use -mfloat-abi=soft or select the matching FPU port"
#endif

/* 只访问所需的系统寄存器，不依赖某个厂商的 CMSIS 设备头。 */
#define PORT_REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))
#define PORT_ICSR PORT_REG32(0xE000ED04UL)
#define PORT_SCR PORT_REG32(0xE000ED10UL)
#define PORT_SHPR3 PORT_REG32(0xE000ED20UL)
#define PORT_PENDSV_SET (1UL << 28U)
#define PORT_SYSTICK_CTRL PORT_REG32(0xE000E010UL)
#define PORT_SYSTICK_LOAD PORT_REG32(0xE000E014UL)
#define PORT_SYSTICK_VAL PORT_REG32(0xE000E018UL)
#define PORT_SYSTICK_ENABLE (1UL << 0U)
#define PORT_SYSTICK_IRQ (1UL << 1U)
#define PORT_SYSTICK_CLOCK (1UL << 2U)
#define SYSTICK_RELOAD_MAX UINT32_C(0x00FFFFFF)

/* 最外层临界区记录入口屏蔽值。中断屏蔽改变与嵌套计数更新必须成对。 */
volatile uint32_t rtos_port_crit_nest = 0U;
volatile uint32_t rtos_port_saved_mask = 0U;

#if RTOS_CONFIG_TICKLESS_IDLE
#define PORT_IRQ_PENDING (1UL << 22U)
#define PORT_TICK_PENDING (1UL << 26U)
#define PORT_TICK_CTRL (PORT_SYSTICK_CLOCK | PORT_SYSTICK_IRQ)
#define PORT_SYSTICK_POLL_LIMIT 16U
#define PORT_MIN_RELOAD_CYCLES 128U

/** @brief 必须在 PRIMASK 下检查，不能跨越一个到期节点或省去同级轮转。 */
static uint32_t idle_sleep_ticks(uint32_t period)
{
    const rtos_tcb_t *idle = rtos_kernel.idle_tcb;
    const rtos_tcb_t *head = rtos_kernel.delay_head;
    uint32_t limit = (SYSTICK_RELOAD_MAX + 1U) / period;

    if ((rtos_kernel.sched_state != RTOS_SCHED_RUNNING) || (idle == NULL) ||
        (rtos_kernel.current_tcb != idle) || (idle->next_ready != idle) ||
        (rtos_kernel.ready_bitmap != (1UL << (RTOS_CONFIG_MAX_PRIORITIES - 1U))) ||
        (rtos_kernel.next_tcb != NULL) || ((PORT_SCR & (1UL << 2U)) != 0U) ||
        ((PORT_ICSR & (PORT_TICK_PENDING | PORT_PENDSV_SET)) != 0U)) {
        return 0U;
    }

    if (head != NULL) {
        const uint32_t distance = head->wake_tick - rtos_kernel.tick_count;

        if (distance > INT32_MAX) {
            return 0U;
        }
        if (distance < limit) {
            limit = distance;
        }
    }

    return limit;
}

/**
 * @brief 在同一扩展周期内等待唤醒，避免无中断返回时反复重装 SysTick。
 * @param interval 本次扩展周期的时钟数。
 * @note PRIMASK 保持置位。每次返回先查挂起位，连续未观察到计数推进时退出。
 */
static void idle_wait_for_wake(uint32_t interval)
{
    uint32_t previous = interval;
    uint32_t stalled = 0U;

    do {
        __asm__ __volatile__("dsb\n wfi\n isb" ::: "memory");
        if ((PORT_ICSR & (PORT_IRQ_PENDING | PORT_TICK_PENDING | PORT_PENDSV_SET)) != 0U) {
            return;
        }

        const uint32_t current = PORT_SYSTICK_VAL;

        /* 刚写过 VAL 或两次采样相隔太近时，读数可能为零或保持不变。 */
        if ((current != 0U) && (current < previous)) {
            previous = current;
            stalled = 0U;
        } else {
            ++stalled;
        }
    } while (stalled < PORT_SYSTICK_POLL_LIMIT);
}

/** @brief 只在浅睡眠使用内核时钟。首段剩余周期装入 VAL 后恢复正常重载。 */
static void idle_reload(uint32_t first, uint32_t period)
{
    /* 避免首段短到在更换重载值之前重复下溢。 */
    const uint32_t cycles = (first < PORT_MIN_RELOAD_CYCLES) ? PORT_MIN_RELOAD_CYCLES : first;

    PORT_SYSTICK_LOAD = cycles - 1U;
    PORT_SYSTICK_VAL = 0U;
    PORT_SYSTICK_CTRL = PORT_TICK_CTRL | PORT_SYSTICK_ENABLE;
    __asm__ __volatile__("dsb\n isb" ::: "memory");
    /* VAL 写零后须等首段生效，限制读回次数以免在 PRIMASK 下死等。 */
    for (uint32_t attempt = 0U; attempt < PORT_SYSTICK_POLL_LIMIT; ++attempt) {
        if (PORT_SYSTICK_VAL != 0U) {
            break;
        }
    }

    PORT_SYSTICK_LOAD = period - 1U;
}

/**
 * @brief 在空闲任务中合并可安全跳过的节拍。
 * @note 只允许浅睡眠，唤醒后先补偿已过去的整拍，再恢复中断。
 */
void rtos_internal_port_idle_sleep(void)
{
    uint32_t masked;
    uint32_t threshold = 0U;

    __asm volatile("mrs %0, primask" : "=r"(masked) :: "memory");
    if ((masked != 0U) || (threshold != 0U)) {
        return;
    }

    __asm volatile("cpsid i\n isb" ::: "memory");
    const uint32_t period = PORT_SYSTICK_LOAD + 1U;
    const uint32_t ticks = idle_sleep_ticks(period);

    if ((ticks == 0U) ||
        ((PORT_SYSTICK_CTRL & 7U) != (PORT_TICK_CTRL | PORT_SYSTICK_ENABLE))) {
        __asm volatile("cpsie i" ::: "memory");
        return;
    }

    /* 临近下溢或尚未装载时保留当前计数，避免反复停表推迟即将到来的节拍。 */
    if ((ticks == 1U) || (period < 4096U) || (PORT_SYSTICK_VAL < PORT_MIN_RELOAD_CYCLES)) {
        __asm__ __volatile__("dsb\n wfi\n isb\n cpsie i" ::: "memory");
        return;
    }

    PORT_SYSTICK_CTRL = PORT_TICK_CTRL;
    const uint32_t left = PORT_SYSTICK_VAL;

    if ((left < PORT_MIN_RELOAD_CYCLES) || (left >= period) ||
        ((PORT_ICSR & PORT_TICK_PENDING) != 0U)) {
        PORT_SYSTICK_CTRL = PORT_TICK_CTRL | PORT_SYSTICK_ENABLE;
        __asm volatile("cpsie i" ::: "memory");
        return;
    }

    /* PRIMASK 保证最终检查到 WFI 之间到达的 IRQ 唤醒 CPU，先补时再进入 ISR。 */
    const uint32_t interval = left + (ticks - 1U) * period;
    PORT_SYSTICK_LOAD = interval - 1U;
    PORT_SYSTICK_VAL = 0U;
    PORT_SYSTICK_CTRL = PORT_TICK_CTRL | PORT_SYSTICK_ENABLE;
    idle_wait_for_wake(interval);
    PORT_SYSTICK_CTRL = PORT_TICK_CTRL;
    const uint32_t remaining = PORT_SYSTICK_VAL;
    uint32_t elapsed;
    uint32_t first;

    if ((PORT_ICSR & PORT_TICK_PENDING) != 0U) {
        /* 最后一拍留给真实 SysTick，走原有到期处理路径。 */
        const uint32_t late = (remaining == 0U) ? 0U : (interval - remaining);

        elapsed = ticks - 1U;
        first = (late < period) ? period - late : PORT_MIN_RELOAD_CYCLES;
    } else {
        /* 外设先唤醒。VAL=0 且无 pending 表示尚未装入扩展周期。 */
        const uint32_t rest = (remaining == 0U) ? interval : remaining;
        const uint32_t passed = period - left + interval - rest;

        elapsed = passed / period;
        first = period - (passed % period);
    }

    idle_reload(first, period);
    rtos_kernel.tick_count += elapsed;
    rtos_port_compensate_ticks(elapsed);
    __asm volatile("cpsie i\n isb" ::: "memory");
}
#endif

/**
 * @brief 报告临界区计数的上溢或下溢。
 * @param nesting 本次操作前的嵌套深度，不在此处修改。
 */
void rtos_port_critical_nesting_error(uint32_t nesting)
{
    RTOS_ASSERT((nesting > 0U) && (nesting < UINT32_MAX));
    (void)nesting;
}

/**
 * @brief 设置 PRIMASK，屏蔽可配置优先级异常。
 */
void rtos_port_disable_interrupts(void)
{
    __asm volatile(" cpsid i \n" ::: "memory");
}

/**
 * @brief 清除 PRIMASK，不修改调用方的其他屏蔽状态。
 */
void rtos_port_enable_interrupts(void)
{
    __asm volatile(" cpsie i \n" ::: "memory");
}

/**
 * @brief 读取当前临界区策略使用的屏蔽寄存器。
 * @return 寄存器原始值。
 */
uint32_t rtos_port_get_interrupt_mask(void)
{
    uint32_t mask;

    __asm volatile(" mrs %0, primask \n" : "=r"(mask) :: "memory");

    return mask;
}

/**
 * @brief 写入临界区策略使用的屏蔽寄存器。
 * @param mask 由同一配置下的读取函数保存的原始值。
 */
void rtos_port_set_interrupt_mask(uint32_t mask)
{
    __asm volatile(" msr primask, %0 \n" :: "r"(mask) : "memory");
    __asm volatile(" isb \n" ::: "memory");
}

/**
 * @brief 查询内核临界区嵌套深度。
 * @return 当前嵌套层数。
 */
uint32_t rtos_port_get_critical_nesting(void)
{
    return rtos_port_crit_nest;
}

/**
 * @brief 判断当前 API 退出最外层临界区后能否执行 PendSV。
 * @return 只有 API 独占临界区且无外部屏蔽阻止切换时才返回 RTOS_TRUE。
 */
rtos_bool_t rtos_internal_port_can_block(void)
{
    if ((rtos_port_crit_nest != 1U) || (rtos_port_saved_mask != 0U)) {
        return RTOS_FALSE;
    }

    /* 仅 PRIMASK 能阻止 PendSV，入口保留值已经核对。 */
    return RTOS_TRUE;
}

/**
 * @brief 在发布首个任务前锁住调度异常。
 * @return 启动失败时需要恢复的原始屏蔽值。
 */
uint32_t rtos_internal_port_lock_startup(void)
{
    uint32_t previous;

    /* 没有 BASEPRI，保持全局屏蔽直至线程有效 PSP 已安装。 */
    __asm volatile("mrs %0, primask\n" /* 保留来时状态以便失败回滚。 */
                   "cpsid i\n"         /* 阻止 SysTick 和 PendSV。 */
                   "isb\n"             /* 同步后才读就绪状态。 */
                   : "=r"(previous) :: "memory");

    return previous;
}

/**
 * @brief 在启动失败时回滚异常屏蔽状态。
 * @param previous 启动加锁时保存的屏蔽值。
 */
void rtos_internal_port_unlock_startup(uint32_t previous)
{
    __asm volatile("msr primask, %0\n" /* 启动失败，恢复原全局屏蔽。 */
                   "isb\n" :: "r"(previous) : "memory");
}

/**
 * @brief 从 IPSR 定位当前异常的优先级字段。
 * @return 左对齐的硬件优先级值，无适用字段时返回 0。
 */
uint32_t rtos_port_isr_priority(void)
{
    uint32_t exception;

    /* IPSR 由硬件提供，不会返回超出当前 NVIC 实现范围的外设编号。 */
    __asm volatile("mrs %0, ipsr" : "=r"(exception) :: "memory");
    if (exception < 4U) {
        return 0U;
    }

    const uintptr_t address = exception >= 16U
                                  ? UINT32_C(0xE000E400) + (exception - 16U)
                                  : UINT32_C(0xE000ED18) + (exception - 4U);
    /* 基线核通过对齐字访问 SHPR2、SHPR3 与 IPR，避开保留的 SHPR1。 */
    if (exception < 8U) {
        return 0U;
    }

    const uint32_t word = PORT_REG32(address & ~(uintptr_t)3U);

    return (word >> ((exception & 3U) * 8U)) & 0xFFU;
}

/**
 * @brief 请求 PendSV，在异常优先级和中断屏蔽状态允许时执行切换。
 */
void rtos_port_context_switch(void)
{
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    /* 在写 PENDSVSET 之前记录请求时间，用于派发延迟统计。 */
    rtos_perf_on_pend_switch();
#endif

    /* PendSV 在优先级和屏蔽条件允许后执行。 */
    PORT_ICSR = PORT_PENDSV_SET;
    __asm volatile(" dsb \n" ::: "memory");
    __asm volatile(" isb \n" ::: "memory");
}

/* ============================== 任务栈初始化 ============================== */

/**
 * @brief 从高地址向低地址构造首个任务上下文。
 * @param stack_top 调用者提供的栈顶。
 * @param stack_size 栈容量，单位为字，调用前须确保可容纳初始帧。
 * @param entry 任务入口。
 * @param arg 传给任务的首个参数。
 * @return 指向软件帧起点的栈指针，供 TCB 保存。
 */
rtos_stack_t *rtos_port_init_stack(rtos_stack_t *stack_top, uint32_t stack_size,
                                   rtos_task_func_t entry, void *arg)
{
    extern void rtos_task_exit_handler(void);

    const uint32_t aligned = (uint32_t)stack_top & ~((uint32_t)RTOS_PORT_STACK_ALIGN_MASK);
    rtos_stack_t *sp = (rtos_stack_t *)aligned;

    (void)stack_size;

    /* ---- 构造硬件帧(基本帧 8 字，xPSR 在高地址，R0 在低地址) ---- */
    sp--;
    *sp = 0x01000000UL; /* xPSR: Thumb 位(bit24)=1 */
    sp--;
    *sp = (rtos_stack_t)entry & ~UINT32_C(1); /* 硬件帧 PC 半字对齐，xPSR.T 标记 Thumb。 */
    sp--;
    *sp = (rtos_stack_t)rtos_task_exit_handler; /* LR: 任务返回时调用 */
    sp--;
    *sp = 0x12121212UL; /* R12 */
    sp--;
    *sp = 0x03030303UL; /* R3 */
    sp--;
    *sp = 0x02020202UL; /* R2 */
    sp--;
    *sp = 0x01010101UL; /* R1 */
    sp--;
    *sp = (rtos_stack_t)arg; /* R0: 任务参数 */
    /* 初始任务从基本帧进入。高寄存器排列与两种 PendSV 路径一致。 */
    sp--;
    *sp = 0x11111111UL; /* R11 */
    sp--;
    *sp = 0x10101010UL; /* R10 */
    sp--;
    *sp = 0x09090909UL; /* R9 */
    sp--;
    *sp = 0x08080808UL; /* R8 */
    sp--;
    *sp = 0x07070707UL; /* R7 */
    sp--;
    *sp = 0x06060606UL; /* R6 */
    sp--;
    *sp = 0x05050505UL; /* R5 */
    sp--;
    *sp = 0x04040404UL; /* R4 */

    sp--;
    *sp = RTOS_PORT_EXC_RETURN_NO_FPU;
    sp--;
    *sp = 0xDEDEDEDEUL; /* 对齐填充。 */

    return sp;
}

/* rtos_kernel.current_tcb 的字节偏移(PendSV 汇编直接寻址用)。
 * 编译期断言防止结构体布局变化后汇编悄悄寻址错误字段。 */
#define PORT_CUR_TCB_OFF ((int)__builtin_offsetof(rtos_kernel_t, current_tcb))
#define PORT_TOP_STACK_OFF ((int)__builtin_offsetof(rtos_tcb_t, top_of_stack))
_Static_assert(PORT_TOP_STACK_OFF == 0, "top_of_stack must be first field of TCB");

/**
 * @brief 获取首个任务的栈顶指针(C 辅助，避免汇编访问结构体偏移)。
 * @return current_tcb->top_of_stack。
 */
__attribute__((used)) static rtos_stack_t *rtos_port_get_first_sp(void)
{
    RTOS_ASSERT(rtos_kernel.current_tcb != NULL);

    return rtos_kernel.current_tcb->top_of_stack;
}

/* ======================== 上下文切换与首任务启动 ======================== */

/* 基础汇编不能接收 C 操作数，结构偏移和字宽变化时必须在构建阶段拒绝。 */
_Static_assert(PORT_CUR_TCB_OFF == 16, "Check baseline current_tcb offset");
_Static_assert(PORT_TOP_STACK_OFF == 0, "Check baseline top_of_stack offset");
_Static_assert(sizeof(rtos_stack_t) == 4U, "The baseline stack requires 32-bit words");

/**
 * @brief 保存被抢占线程的 PSP，提交调度选择，再从实际选中线程的 PSP 异常返回。
 * @details PendSV 必须为最低优先级。Thumb-1 的多寄存器访存只能使用低寄存器。
 *          R4 原值入栈后可暂存 PRIMASK 跨越 C 调用，AAPCS 要求被调方保留 R4。
 *          入口 MSP 须 8 字节对齐，汇编不额外压入 MSP。
 */
__attribute__((naked)) void rtos_port_pend_sv_handler(void)
{
    __asm__ __volatile__(
        ".syntax unified                       \n"
        "mrs r0, psp                           \n" /* R0 指向旧线程的硬件帧。 */
        "subs r0, #40                          \n" /* 预留 10 字软件帧。 */
        "mov r3, lr                            \n" /* BL 前取出 EXC_RETURN。 */
        "stmia r0!, {r2-r7}                    \n" /* R2 填充、R3 返回码、R4..R7。 */
        "mov r4, r8                            \n" /* 借 R4 传出 R8。 */
        "mov r5, r9                            \n" /* 借 R5 传出 R9。 */
        "mov r6, r10                           \n" /* 借 R6 传出 R10。 */
        "mov r7, r11                           \n" /* 借 R7 传出 R11。 */
        "stmia r0!, {r4-r7}                    \n" /* 保存高寄存器，R0 回到硬件帧。 */
        "subs r0, #40                          \n" /* R0 回指完整软件帧。 */

        "mrs r4, primask                       \n" /* R4 保留入口屏蔽状态。 */
        "cpsid i                               \n" /* 保护 TCB 发布及换栈。 */
        "ldr r1, =rtos_kernel                  \n" /* R1 取内核基址。 */
        "ldr r1, [r1, #16]                     \n" /* R1 取 current_tcb。 */
        "str r0, [r1]                          \n" /* 写回旧任务的栈顶。 */
        "bl rtos_sched_commit_context_switch   \n" /* R0 返回实际换入的 TCB。 */
        "mov r2, r4                            \n" /* 在恢复 R4 前转存 PRIMASK。 */

        "ldr r0, [r0]                          \n" /* R0 取新任务的软件帧。 */
        "mov r1, r0                            \n" /* R1 独立遍历高寄存器区。 */
        "adds r1, #24                          \n" /* 跳过填充、返回码和 R4..R7。 */
        "ldmia r1!, {r4-r7}                    \n" /* R1 前进到基本硬件帧。 */
        "mov r8, r4                            \n" /* 恢复 R8。 */
        "mov r9, r5                            \n" /* 恢复 R9。 */
        "mov r10, r6                           \n" /* 恢复 R10。 */
        "mov r11, r7                           \n" /* 恢复 R11。 */
        "adds r0, #4                           \n" /* 略过填充，保留 R2。 */
        "ldmia r0!, {r3-r7}                    \n" /* 取 EXC_RETURN 及 R4..R7。 */
        "mov lr, r3                            \n" /* LR 恢复该任务的返回码。 */
        "msr psp, r1                           \n" /* 异常退出时硬件从此地址弹栈。 */
        "msr primask, r2                       \n" /* 仅在上下文完整后恢复屏蔽。 */
        "bx lr                                 \n" /* 完成异常返回。 */
        ".ltorg                                \n");
}

/**
 * @brief 保留 SVC 向量接口，误调用时通过未定义指令触发故障。
 * @details 基线端口不用 SVC 启动。禁止在运行中意外重装首任务的上下文。
 */
__attribute__((naked)) void rtos_port_svc_handler(void)
{
    __asm__ __volatile__(
        "udf #0                                \n" /* 交给故障处理器记录现场。 */
        "b .                                   \n"); /* 不允许落入其他函数。 */
}

/**
 * @brief 在特权 Thread 模式从 MSP 切入第一个任务，成功后不返回。
 * @details 调度器已设置 PRIMASK。基线内核没有 BASEPRI，必须在开中断之前
 *          安装有效 PSP。入口依照 AAPCS 接收 R0 参数及 LR 退出钩子。
 *          若开中断后立即进入 PendSV，硬件会在 PSP 上保留待执行的 BX 和参数。
 */
__attribute__((naked)) void rtos_port_start_first_task(void)
{
    __asm__ __volatile__(
        ".syntax unified                       \n"
        "cpsid i                               \n" /* 保持启动阶段的 IRQ 屏蔽。 */
        "bl rtos_port_get_first_sp             \n" /* 在 MSP 上调用，原 LR 不再使用。 */
        "mov r1, r0                            \n" /* R0 为栈底软件帧，R1 作游标。 */
        "adds r1, #24                          \n" /* 定位 R8..R11。 */
        "ldmia r1!, {r4-r7}                    \n" /* 取高寄存器，R1 进入硬件帧。 */
        "mov r8, r4                            \n" /* 初始化 R8。 */
        "mov r9, r5                            \n" /* 初始化 R9。 */
        "mov r10, r6                           \n" /* 初始化 R10。 */
        "mov r11, r7                           \n" /* 初始化 R11。 */
        "adds r0, #8                           \n" /* 跳过填充和异常返回码。 */
        "ldmia r0!, {r4-r7}                    \n" /* 恢复低寄存器。 */
        "ldr r0, [r1]                          \n" /* R0 为任务入口参数。 */
        "ldr r2, [r1, #20]                     \n" /* 取退出钩子地址。 */
        "mov lr, r2                            \n" /* 任务返回时进入退出钩子。 */
        "ldr r3, [r1, #24]                     \n" /* R3 取初始 PC。 */
        "movs r2, #1                           \n" /* BX 通过地址最低位判别 Thumb。 */
        "orrs r3, r2                           \n" /* 兼容硬件帧里最低位为零的 PC。 */
        "adds r1, #32                          \n" /* 跳过 8 字硬件帧，指向对齐栈顶。 */
        "msr psp, r1                           \n" /* 先准备线程栈。 */
        "movs r2, #2                           \n" /* CONTROL.SPSEL=1，保留特权模式。 */
        "msr control, r2                       \n" /* 此后 Thread 使用 PSP。 */
        "isb                                   \n" /* 同步 SP 选择。 */
        "cpsie i                               \n" /* 当前任务现在可安全被抢占。 */
        "bx r3                                 \n"); /* 保留 LR，进入任务。 */
}

/**
 * @brief 检查端口启动时依赖的系统状态。无效配置不能进入首任务。
 * @return RTOS_OK、RTOS_ERR_PARAM 或 RTOS_ERR_BUSY。
 */
static rtos_status_t check_startup_state(void)
{
    const uint32_t lowest = 0xFFU & (0xFFU << (8U - RTOS_CONFIG_NVIC_PRIO_BITS));
    uint32_t control;

    /* 需在特权 Thread + MSP 启动，不能借用调用者的临界区计数。 */
    __asm volatile("mrs %0, control" : "=r"(control) :: "memory");
    if (((control & 3U) != 0U) || (rtos_port_crit_nest != 0U)) {
        return RTOS_ERR_BUSY;
    }

    const uint32_t priorities = PORT_SHPR3;

    if (((priorities >> 24U) != lowest) || (((priorities >> 16U) & 0xFFU) != lowest)) {
        return RTOS_ERR_PARAM;
    }

    return RTOS_OK;
}

/**
 * @brief 校验异常入口的前提条件并配置内核时基。
 * @return 成功返回 RTOS_OK，配置不兼容或状态不允许时返回错误。
 */
rtos_status_t rtos_internal_port_prepare_scheduler(void)
{
    const uint32_t cycles_per_tick = SystemCoreClock / RTOS_CONFIG_TICK_RATE_HZ;

    /* LOAD=0 无法形成周期中断。配置失败时不改写定时器。 */
    if ((cycles_per_tick < 2U) || (cycles_per_tick > SYSTICK_RELOAD_MAX + 1U)) {
        return RTOS_ERR_PARAM;
    }

    const rtos_status_t status = check_startup_state();

    if (status != RTOS_OK) {
        return status;
    }

    /* 初始化临界区嵌套计数(启动后第一次进临界区会自增) */
    rtos_port_crit_nest = 0U;
    rtos_port_saved_mask = 0U;

    PORT_SYSTICK_LOAD = cycles_per_tick - 1U;
    PORT_SYSTICK_VAL = 0UL; /* 清当前值 */
    PORT_SYSTICK_CTRL = PORT_SYSTICK_CLOCK | /* 选内核时钟(AHB/HCLK) */
                    PORT_SYSTICK_IRQ | /* 使能中断 */
                    PORT_SYSTICK_ENABLE; /* 使能 SysTick */

    return RTOS_OK;
}

/**
 * @brief 准备调度器时基，启用断言时检查配置结果。
 */
void rtos_port_start_scheduler(void)
{
    const rtos_status_t status = rtos_internal_port_prepare_scheduler();

    RTOS_ASSERT(status == RTOS_OK);
    (void)status;
}

/* ============================== SysTick 中断处理 ============================== */

/**
 * @brief 仅在调度器运行时推进一个内核节拍。
 */
void rtos_port_sys_tick_handler(void)
{
    /* 必须在调度器运行后才处理 Tick */
    if (rtos_kernel.sched_state != RTOS_SCHED_RUNNING) {
        return;
    }

    /* 进入临界区后调用调度器 Tick 处理(推进计数、唤醒延时任务、时间片轮转) */
    RTOS_PORT_ENTER_CRITICAL();
    rtos_sched_tick();
    RTOS_PORT_EXIT_CRITICAL();
}
