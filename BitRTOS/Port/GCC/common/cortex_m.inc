/**
 * @file    cortex_m.inc
 * @brief   单核 Cortex-M 公共端口实现。仅由一个 GCC 端口的 port.c 包含。
 *
 * @details 入口选择 ISA 和浮点现场。任务栈从低地址到高地址依次为填充、
 *          EXC_RETURN、R4..R11、可选 S16..S31 和硬件帧。两条汇编路径
 *          共用相同的 18 字初始帧。时钟、向量、IRQ 和外设由 BSP 配置。
 */
#include "rtos_port.h"
#include "rtos_internal.h"
#include "rtos_sched.h"
#include "rtos_task.h"
#include "rtos_perf.h"

#if !defined(__GNUC__) || !defined(__thumb__) || defined(__ARMEB__)
#error "Use little-endian Arm GNU Thumb code"
#endif
#if PORT_HAS_FPU
#if !defined(__ARM_FP) || ((__ARM_FP & 4) == 0)
#error "The FPU port requires a hardware floating-point instruction set"
#endif
#elif defined(__ARM_FP) && (__ARM_FP != 0)
#error "Use -mfloat-abi=soft or select the matching FPU port"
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

/** @brief 仅在首任务启动或 PendSV 真正换入时更新。只读允许水位扫描。 */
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
#define PORT_TICK_PENDING (1UL << 26U)
#define PORT_TICK_CTRL (PORT_SYSTICK_CLOCK | PORT_SYSTICK_IRQ)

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

/** @brief 只在浅睡眠使用内核时钟。首段剩余周期装入 VAL 后恢复正常重载。 */
static void idle_reload(uint32_t first, uint32_t period)
{
    /* 避免首段短到在更换重载值之前重复下溢。 */
    PORT_SYSTICK_LOAD = (first < 128U ? 128U : first) - 1U;
    PORT_SYSTICK_VAL = 0U;
    PORT_SYSTICK_CTRL = PORT_TICK_CTRL | PORT_SYSTICK_ENABLE;
    __asm volatile("dsb\n isb" ::: "memory");
    PORT_SYSTICK_LOAD = period - 1U;
}

void rtos_internal_port_idle_sleep(void)
{
    uint32_t masked;
    uint32_t threshold = 0U;

    __asm volatile("mrs %0, primask" : "=r"(masked) :: "memory");
#if !RTOS_PORT_BASELINE
    __asm volatile("mrs %0, basepri" : "=r"(threshold) :: "memory");
#endif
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

    if ((ticks == 1U) || (period < 4096U)) {
        __asm volatile("dsb\n wfi\n isb\n cpsie i" ::: "memory");
        return;
    }

    PORT_SYSTICK_CTRL = PORT_TICK_CTRL;
    const uint32_t left = PORT_SYSTICK_VAL;
    if ((left == 0U) || (left >= period) || ((PORT_ICSR & PORT_TICK_PENDING) != 0U)) {
        PORT_SYSTICK_CTRL = PORT_TICK_CTRL | PORT_SYSTICK_ENABLE;
        __asm volatile("cpsie i" ::: "memory");
        return;
    }

    /* PRIMASK 保证最终检查到 WFI 之间到达的 IRQ 唤醒 CPU，先补时再进入 ISR。 */
    const uint32_t interval = left + (ticks - 1U) * period;
    PORT_SYSTICK_LOAD = interval - 1U;
    PORT_SYSTICK_VAL = 0U;
    PORT_SYSTICK_CTRL = PORT_TICK_CTRL | PORT_SYSTICK_ENABLE;
    __asm volatile("dsb\n wfi\n isb" ::: "memory");
    PORT_SYSTICK_CTRL = PORT_TICK_CTRL;
    const uint32_t remaining = PORT_SYSTICK_VAL;
    uint32_t elapsed;
    uint32_t first;

    if ((PORT_ICSR & PORT_TICK_PENDING) != 0U) {
        /* 最后一拍留给真实 SysTick，走原有到期处理路径。 */
        const uint32_t late = (remaining == 0U) ? 0U : (interval - remaining);

        elapsed = ticks - 1U;
        first = (late < period) ? period - late : 128U;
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

void rtos_port_critical_nesting_error(uint32_t nesting)
{
    RTOS_ASSERT((nesting > 0U) && (nesting < UINT32_MAX));
    (void)nesting;
}

void rtos_port_disable_interrupts(void)
{
    __asm volatile(" cpsid i \n" ::: "memory");
}

void rtos_port_enable_interrupts(void)
{
    __asm volatile(" cpsie i \n" ::: "memory");
}

uint32_t rtos_port_get_interrupt_mask(void)
{
    uint32_t mask;
#if RTOS_CONFIG_USE_BASEPRI
    __asm volatile(" mrs %0, basepri \n" : "=r"(mask)::"memory");
#else
    __asm volatile(" mrs %0, primask \n" : "=r"(mask)::"memory");
#endif
    return mask;
}

void rtos_port_set_interrupt_mask(uint32_t mask)
{
#if RTOS_CONFIG_USE_BASEPRI
    __asm volatile(" msr basepri, %0 \n" ::"r"(mask) : "memory");
#else
    __asm volatile(" msr primask, %0 \n" ::"r"(mask) : "memory");
#endif
    __asm volatile(" isb \n" ::: "memory");
}

uint32_t rtos_port_get_critical_nesting(void)
{
    return rtos_port_crit_nest;
}

rtos_bool_t rtos_internal_port_can_block(void)
{
    if ((rtos_port_crit_nest != 1U) || (rtos_port_saved_mask != 0U)) {
        return RTOS_FALSE;
    }

#if RTOS_PORT_BASELINE
    /* 仅 PRIMASK 能阻止 PendSV，入口保留值已经核对。 */
    return RTOS_TRUE;
#else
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
#endif
}

uint32_t rtos_internal_port_lock_startup(void)
{
    uint32_t previous;

#if RTOS_PORT_BASELINE
    /* 没有 BASEPRI，保持全局屏蔽直至线程有效 PSP 已安装。 */
    __asm volatile("mrs %0, primask\n" /* 保留来时状态以便失败回滚。 */
                   "cpsid i\n"         /* 阻止 SysTick 和 PendSV。 */
                   "isb\n"             /* 同步后才读就绪状态。 */
                   : "=r"(previous) :: "memory");
#else
    /* 即使普通临界区选用 PRIMASK，主线启动仍须允许最高优先级 SVC。 */
    __asm volatile("mrs %0, basepri\n"    /* 读取原阈值。 */
                   "msr basepri_max, %1\n" /* 屏蔽内核异常且不削弱已有阈值。 */
                   "isb\n"                 /* 同步后才读就绪状态。 */
                   : "=&r"(previous)
                   : "r"(RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)
                   : "memory");
#endif

    return previous;
}

void rtos_internal_port_unlock_startup(uint32_t previous)
{
#if RTOS_PORT_BASELINE
    __asm volatile("msr primask, %0\n" /* 启动失败，恢复原全局屏蔽。 */
                   "isb\n" :: "r"(previous) : "memory");
#else
    __asm volatile("msr basepri, %0\n" /* 启动失败，恢复原优先级阈值。 */
                   "isb\n" :: "r"(previous) : "memory");
#endif
}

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
#if RTOS_PORT_BASELINE
    /* 基线核通过对齐字访问 SHPR2、SHPR3 与 IPR，避开保留的 SHPR1。 */
    if (exception < 8U) {
        return 0U;
    }

    const uint32_t word = PORT_REG32(address & ~(uintptr_t)3U);

    return (word >> ((exception & 3U) * 8U)) & 0xFFU;
#else
    return *(const volatile uint8_t *)address;
#endif
}

void rtos_port_context_switch(void)
{
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    /* 性能监视器: 记录 PendSV 挂起时刻, 供调度延迟统计。
     * 必须在置 PENDSVSET 之前调用, 以精确测量"请求切换→实际切换"的派发延迟。
     * 开销: 1 次 DWT_CYCCNT 读取 + 1 次内存写, 约 3 周期。 */
    rtos_perf_on_pend_switch();
#endif

    /* 设置 PendSV 挂起位; PendSV 优先级最低，会在退出所有中断后执行 */
    PORT_ICSR = PORT_PENDSV_SET;
    __asm volatile(" dsb \n" ::: "memory");
    __asm volatile(" isb \n" ::: "memory");
}

/* ============================== 任务栈初始化 ============================== */

rtos_stack_t *rtos_port_init_stack(rtos_stack_t *stack_top, uint32_t stack_size,
                                   rtos_task_func_t entry, void *arg)
{
    rtos_stack_t *sp;

    /* stack_size 是本移植层 ABI 的一部分(见 rtos_port.h): 本实现按压栈顺序写入
     * 固定 18 字初始帧, 不需要它来裁剪栈; 其它架构若要预留对齐填充或校验帧是否
     * 放得下, 才会用到该参数。此处显式声明未用, 避免 -Wunused-parameter。 */
    (void)stack_size;
    uint32_t aligned;

    /* 任务退出处理函数声明(定义于 rtos_task.c) */
    extern void rtos_task_exit_handler(void);

    /* 8 字节对齐栈顶 */
    aligned = ((uint32_t)stack_top) & ~((uint32_t)RTOS_PORT_STACK_ALIGN_MASK);
    sp = (rtos_stack_t *)aligned;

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

/* [perf P-2] rtos_kernel.current_tcb 的字节偏移(PendSV 汇编直接寻址用)。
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

#if RTOS_PORT_BASELINE
#include "baseline_context.inc"
#else
#include "mainline_context.inc"
#endif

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

#if !RTOS_PORT_BASELINE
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
#if RTOS_PORT_ARMV8M
    uint32_t limit;

    /* 不覆盖 BSP 的 PSP 下限。当前端口不切换每任务 PSPLIM。 */
    __asm volatile("mrs %0, psplim" : "=r"(limit) :: "memory");
    if (limit != 0U) {
        return RTOS_ERR_BUSY;
    }
#endif
#endif

#if PORT_HAS_FPU
    /* 仅浮点端口读取 CPACR。BSP 应在执行任何浮点指令前开放 CP10、CP11。 */
    if ((PORT_CPACR & (0xFUL << 20U)) != (0xFUL << 20U)) {
        return RTOS_ERR_PARAM;
    }
#endif

    return RTOS_OK;
}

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

#if PORT_HAS_FPU
    /* ASPEN 与 LSPEN 仅作用于带浮点现场的任务。 */
    PORT_FPCCR |= (1UL << 31U) | (1UL << 30U);
#endif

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

void rtos_port_start_scheduler(void)
{
    const rtos_status_t status = rtos_internal_port_prepare_scheduler();
    RTOS_ASSERT(status == RTOS_OK);
    (void)status;
}

/* ============================== SysTick 中断处理 ============================== */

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
