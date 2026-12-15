/**
 * @file    port.c
 * @brief   Arm GNU Cortex-M4F / M7F 硬件浮点端口，单核、特权线程。
 *
 * @details 与同版本的 Core/Inc 和 Core/Private 头文件一起使用，每个工程仅编译一个端口。
 *          初始栈为 10 字软件帧和 8 字硬件基本帧，BSP 提供时钟和异常向量。
 *          C 无法直接切换 PSP 或执行异常返回，裸异常入口必须保留 LR 和 MSP。
 */
#if !defined(__ARM_ARCH_7EM__)
#error "The selected Cortex-M4F / M7F port does not match the target architecture"
#endif

#include "rtos_port.h"
#include "rtos_internal.h"
#include "rtos_sched.h"
#include "rtos_task.h"
#include "rtos_perf.h"

#if !defined(__GNUC__) || !defined(__thumb__) || defined(__ARMEB__)
#error "Use little-endian Arm GNU Thumb code"
#endif

#if !defined(__ARM_FP) || ((__ARM_FP & 4) == 0)
#error "The FPU port requires a hardware floating-point instruction set"
#endif

/* 只访问所需的系统寄存器，不依赖某个厂商的 CMSIS 设备头。 */
#define PORT_REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))
#define PORT_ICSR PORT_REG32(0xE000ED04UL)
#define PORT_AIRCR PORT_REG32(0xE000ED0CUL)
#define PORT_SCR PORT_REG32(0xE000ED10UL)
#define PORT_SHPR2 PORT_REG32(0xE000ED1CUL)
#define PORT_SHPR3 PORT_REG32(0xE000ED20UL)
#define PORT_SHCSR PORT_REG32(0xE000ED24UL)
#define PORT_CPACR PORT_REG32(0xE000ED88UL)
#define PORT_FPCCR PORT_REG32(0xE000EF34UL)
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

#if RTOS_CONFIG_MPU_STACK_GUARD
/* ARMv7-M MPU，独占使用。保护区按片内普通 SRAM 属性映射。 */
typedef struct stack_mpu {
    volatile uint32_t type;
    volatile uint32_t ctrl;
    volatile uint32_t rnr;
    volatile uint32_t rbar;
    volatile uint32_t rasr;
} stack_mpu_t;

#define STACK_MPU ((stack_mpu_t *)UINT32_C(0xE000ED90))

/** @brief 禁止覆盖 BSP 已启用或已经配置待启用的 MPU 区域。 */
static rtos_status_t check_stack_mpu(void)
{
    const uint32_t regions = (STACK_MPU->type >> 8U) & 0xFFU;

    if (regions == 0U) {
        return RTOS_ERR_PARAM;
    }

    if (STACK_MPU->ctrl != 0U) {
        return RTOS_ERR_BUSY;
    }

    const uint32_t original = STACK_MPU->rnr;

    for (uint32_t index = 0U; index < regions; ++index) {
        STACK_MPU->rnr = index;
        if ((STACK_MPU->rasr & 1U) != 0U) {
            STACK_MPU->rnr = original;
            return RTOS_ERR_BUSY;
        }
    }

    STACK_MPU->rnr = original;

    return RTOS_OK;
}

/**
 * @brief 装入首任务或切换任务时更新栈底保护区域。
 * @param task 即将运行的任务，栈底保护区只读，以便统计栈水位。
 */
void rtos_internal_port_select_stack(const rtos_tcb_t *task)
{
    const uintptr_t base = ((uintptr_t)task->stack_base + 31U) & ~(uintptr_t)31U;
    const uint32_t attributes = (1UL << 28U) | (6UL << 24U) | (3UL << 16U);

    __asm volatile("dmb" ::: "memory");
    STACK_MPU->rnr = 0U;
    STACK_MPU->rasr = 0U;
    STACK_MPU->rbar = (uint32_t)base;
    STACK_MPU->rasr = attributes | (4UL << 1U) | 1UL;
    PORT_SHCSR |= (1UL << 16U);
    STACK_MPU->ctrl = 5U; /* PRIVDEFENA | ENABLE */
    __asm volatile("dsb\n isb" ::: "memory");
}
#endif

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
    __asm volatile("mrs %0, basepri" : "=r"(threshold) :: "memory");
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

#if RTOS_CONFIG_USE_BASEPRI
    __asm volatile(" mrs %0, basepri \n" : "=r"(mask) :: "memory");
#else
    __asm volatile(" mrs %0, primask \n" : "=r"(mask) :: "memory");
#endif

    return mask;
}

/**
 * @brief 写入临界区策略使用的屏蔽寄存器。
 * @param mask 由同一配置下的读取函数保存的原始值。
 */
void rtos_port_set_interrupt_mask(uint32_t mask)
{
#if RTOS_CONFIG_USE_BASEPRI
    __asm volatile(" msr basepri, %0 \n" :: "r"(mask) : "memory");
#else
    __asm volatile(" msr primask, %0 \n" :: "r"(mask) : "memory");
#endif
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

    /* 另一种屏蔽寄存器及 FAULTMASK 也会使 PendSV 无法执行。 */
    uint32_t other_mask;
    uint32_t fault_mask;

#if RTOS_CONFIG_USE_BASEPRI
    __asm volatile("mrs %[mask], primask" : [mask] "=r"(other_mask) :: "memory");
#else
    __asm volatile("mrs %[mask], basepri" : [mask] "=r"(other_mask) :: "memory");
#endif
    __asm volatile("mrs %[mask], faultmask" : [mask] "=r"(fault_mask) :: "memory");

    return ((other_mask | fault_mask) == 0U) ? RTOS_TRUE : RTOS_FALSE;
}

/**
 * @brief 在发布首个任务前锁住调度异常。
 * @return 启动失败时需要恢复的原始屏蔽值。
 */
uint32_t rtos_internal_port_lock_startup(void)
{
    uint32_t previous;

    /* 即使普通临界区选用 PRIMASK，主线启动仍须允许最高优先级 SVC。 */
    __asm volatile("mrs %0, basepri\n"    /* 读取原阈值。 */
                   "msr basepri_max, %1\n" /* 屏蔽内核异常且不削弱已有阈值。 */
                   "isb\n"                 /* 同步后才读就绪状态。 */
                   : "=&r"(previous)
                   : "r"(RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)
                   : "memory");

    return previous;
}

/**
 * @brief 在启动失败时回滚异常屏蔽状态。
 * @param previous 启动加锁时保存的屏蔽值。
 */
void rtos_internal_port_unlock_startup(uint32_t previous)
{
    __asm volatile("msr basepri, %0\n" /* 启动失败，恢复原优先级阈值。 */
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
    return *(const volatile uint8_t *)address;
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

/* PendSV 汇编入口参数
 * 偏移量经命名操作数("i" 约束)传给汇编, 因此可用编译期断言保护结构体布局:
 * 布局一旦变化, 构建即失败, 而不是让汇编悄悄寻址错字段。 */
#define PORT_PEND_SV_ASM_INPUTS                                                                \
    [cur] "i"(PORT_CUR_TCB_OFF), [top] "i"(PORT_TOP_STACK_OFF),                                    \
    [mask] "i"(RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)

/**
 * @brief PendSV 中断处理: 执行上下文切换(naked, 返回即异常返回)。
 * @details 无 prologue/epilogue, 纯汇编; 末尾 `bx lr` 就是异常返回本身。
 *
 * 流程:
 *   1. 读 PSP(当前任务栈)。
 *   2. 检查 LR(EXC_RETURN).bit4: 0=扩展帧(含 FPU), 保存 S16-S31。
 *   3. 保存 R4-R11 + EXC_RETURN。
 *   4. 保存栈顶到 current_tcb->top_of_stack(汇编经偏移直存)。
 *   5. C 提交函数更新 current_tcb，以 AAPCS 的 r0 返回实际运行的 TCB。
 *   6. 从返回 TCB 的 top_of_stack 读回 PSP，恢复上下文并异常返回。
 *
 * @note  bl 覆盖 LR: EXC_RETURN 已保存到旧任务栈, 恢复时从新任务栈 ldmia 取回。
 * @note  PendSV 优先级最低，会被 syscall 级中断抢占。更新 current/next 以及
 *        恢复 PSP 期间必须屏蔽这些 ISR，直到新任务的上下文已安装。
 * @note  为什么必须是 naked 单层: 若在体外再包一层 C 函数去记录耗时, 包装函数会把
 *        live 值分配进 r4-r11, 而本体的 stmdb/ldmia {r4-r11} 会把它替换成新任务的
 *        值, 导致包装函数尾部用脏寄存器访存(可能触发 BusFault IMPRECISERR)。需要切换
 *        耗时应在 C 提交函数内部测量，不要包在这个 naked 入口之外。
 */
__attribute__((naked)) void rtos_port_pend_sv_handler(void)
{
    __asm__ __volatile__(
        " mrs  r0, psp                        \n" /* r0 = 当前 PSP */
        "                                     \n"
        " tst  lr, #0x10                      \n" /* 检查 EXC_RETURN.bit4 */
        " it   eq                             \n" /* 若 bit4=0(扩展帧) */
        " vstmdbeq r0!, {s16-s31}             \n" /*   保存 S16-S31 */
        "                                     \n"
        " stmdb r0!, {r4-r11}                 \n" /* 保存 R4-R11 */
        " stmdb r0!, {r3, lr}                 \n" /* 保存 R3(对齐) + LR(EXC_RETURN) */
        "                                     \n"
#if RTOS_CONFIG_USE_BASEPRI
        /* Correctly configured lowest-priority PendSV cannot activate with
         * a nonzero implemented BASEPRI (or PRIMASK=1). The MSP slot below
         * saves PendSV's temporary mask, not per-task critical state. */
        " mrs  r2, basepri                    \n" /* r2 = 进入前的屏蔽值 */
        " movs r3, %[mask]                    \n" /* r3 = 内核中断阈值 */
        " msr  basepri_max, r3                \n" /* 保留已有的更强屏蔽 */
        " isb                                 \n" /* 同步屏蔽后的取指状态 */
#else
        " mrs  r2, primask                    \n" /* r2 = 进入前的全局屏蔽 */
        " cpsid i                             \n" /* 屏蔽可配置优先级异常 */
#endif
        " push {r2, r3}                       \n" /* 保存旧屏蔽，保持 MSP 8 字节对齐 */
        " ldr  r1, =rtos_kernel               \n" /* r1 = 内核结构地址 */
        " ldr  r1, [r1, %[cur]]               \n" /* r1 = current_tcb */
        " str  r0, [r1, %[top]]               \n" /* 保存栈顶到 TCB */
        "                                     \n"
        " bl   rtos_sched_commit_context_switch \n" /* r0 = 实际运行 TCB */
        "                                     \n"
        " ldr  r0, [r0, %[top]]               \n" /* r0 = 返回任务的栈顶 */
        "                                     \n"
        " ldmia r0!, {r3, lr}                 \n" /* 恢复 R3 + 新任务 EXC_RETURN */
        " ldmia r0!, {r4-r11}                 \n" /* 恢复 R4-R11 */
        " tst  lr, #0x10                      \n" /* 检查新任务帧类型 */
        " it   eq                             \n" /* 扩展帧才恢复浮点寄存器 */
        " vldmiaeq r0!, {s16-s31}             \n" /* 恢复 S16-S31(若扩展帧) */
        "                                     \n"
        " msr  psp, r0                        \n" /* 设置新 PSP */
        " pop  {r2, r3}                       \n" /* r2 = MSP 上保存的旧屏蔽 */
#if RTOS_CONFIG_USE_BASEPRI
        " msr  basepri, r2                    \n" /* 恢复调用者 BASEPRI */
#else
        " msr  primask, r2                    \n" /* 恢复调用者 PRIMASK */
#endif
        " bx   lr                             \n" /* 异常返回: bx 自身即上下文同步点 */
        " .ltorg                              \n"
        : : PORT_PEND_SV_ASM_INPUTS
        : "r0", "r1", "r2", "r3", "r12", "cc", "memory");
}

/**
 * @brief 通过 SVC 装入首个任务。保留 MSP 对齐，BL 后从任务帧取 EXC_RETURN。
 * @note 进入时的硬件帧保留在 MSP，BSP 必须为其预留空间。
 */
__attribute__((naked)) void rtos_port_svc_handler(void)
{
    __asm volatile(" push {r1, lr}                \n" /* 保护 EXC_RETURN(8字节,保持MSP对齐) */
                   " bl rtos_port_get_first_sp    \n" /* r0 = 首任务栈顶 */
                   " pop {r1, lr}                 \n"
                   "                              \n"
                   " msr psp, r0                  \n" /* 设置 PSP */
                   " isb                          \n"
                   "                              \n"
                   " ldmia r0!, {r3, lr}          \n" /* 恢复 R3 + 任务 EXC_RETURN */
                   " ldmia r0!, {r4-r11}          \n" /* 恢复 R4-R11 */
                   " tst lr, #0x10                \n"
                   " it eq                        \n"
                   " vldmiaeq r0!, {s16-s31}      \n" /* 恢复 S16-S31(若扩展帧) */
                   " msr psp, r0                  \n"
                   " mov r1, #0                   \n" /* 清除 BASEPRI(start_first_task 中设置) */
                   " msr basepri, r1              \n" /* 允许所有中断, 首任务以全中断开启运行 */
                   "                              \n"
                   " bx lr                        \n" /* Handler 模式下: 异常返回进入首个任务 */
                   " .ltorg                       \n");
}

/**
 * @brief 触发 SVC 启动首个任务。
 * @details noreturn 函数。仅负责开中断并触发 SVC，所有上下文加载工作
 *          由 rtos_port_svc_handler() 在 Handler 模式下完成。
 *
 *          竞态防护: 先设 BASEPRI 按配置屏蔽 SysTick 和 PendSV，再
 *          cpsie i 开中断。SVC 的优先级高于阈值，不受 BASEPRI 影响，能
 *          立即响应。这样 cpsie→svc 之间即使 SysTick 到期也不会抢占 SVC，
 *          避免 PSP 未初始化时 PendSV 触发 HardFault。
 */
void rtos_port_start_first_task(void)
{
    __asm volatile(
        /* BSP 可能在启动前使用了浮点。此路径永不返回，丢弃其 FPCA，
         * 避免 SVC 入口在 MSP 上保留未完成的惰性扩展帧。 */
        " mrs r1, control              \n" /* 保留特权和栈选择。 */
        " bic r1, r1, #4              \n" /* 清除 CONTROL.FPCA。 */
        " msr control, r1              \n" /* 以基本帧进入 SVC。 */
        " isb                          \n" /* 同步 CONTROL。 */
        " msr basepri, %0              \n" /* 屏蔽 SysTick/PendSV, 不屏蔽 SVC */
        " cpsie i                      \n" /* 开中断, SVC(优先级0)立即响应 */
        " isb                          \n" /* 在触发 SVC 前同步屏蔽状态。 */
        " svc 0                        \n" /* 触发 SVC,进入 Handler 模式 */
        " .ltorg                       \n" ::"r"(RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)
        : "r1", "memory");
    __builtin_unreachable(); /* SVC 触发后通过异常返回进入任务, 永不返回调用者 */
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

    uint32_t fault_mask;

    /* FAULTMASK 会阻止 SVC 进入，单靠 BASEPRI 无法解除。 */
    __asm volatile("mrs %0, faultmask" : "=r"(fault_mask) :: "memory");
    if (fault_mask != 0U) {
        return RTOS_ERR_BUSY;
    }

    const uint32_t group = (PORT_AIRCR >> 8U) & 7U;
    const uint32_t threshold = RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY;
    const uint32_t group_mask = (1U << (group + 1U)) - 1U;

    /* 阈值不能包含子优先级位，SVC 必须能穿过启动时的 BASEPRI。 */
    if (((threshold & group_mask) != 0U) || ((PORT_SHPR2 >> 24U) >= threshold)) {
        return RTOS_ERR_PARAM;
    }

    /* 仅浮点端口读取 CPACR。BSP 应在执行任何浮点指令前开放 CP10、CP11。 */
    if ((PORT_CPACR & (0xFUL << 20U)) != (0xFUL << 20U)) {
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

#if RTOS_CONFIG_MPU_STACK_GUARD
    const rtos_status_t guard_status = check_stack_mpu();

    if (guard_status != RTOS_OK) {
        return guard_status;
    }
#endif

    /* ASPEN 与 LSPEN 仅作用于带浮点现场的任务。 */
    PORT_FPCCR |= (1UL << 31U) | (1UL << 30U);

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
