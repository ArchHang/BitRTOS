/**
 * @file port.c
 * @brief ESP32-C2/C3/C6/H2 单核 RV32 M 模式端口。
 * @details 任务在最外层开中断前用指定 ECALL 交出执行权。外设中断在
 *          返回时检查同一请求。所有任务使用相同地址空间及整数 ABI。
 */
#if !defined(__riscv) || !defined(__riscv_mul) || !defined(__riscv_compressed)
#error "Use the ESP RV32IMC or RV32IMAC compiler settings"
#endif

#include "rtos_internal.h"
#include "rtos_perf.h"
#include "rtos_task.h"

#include <stdint.h>

volatile uint32_t rtos_port_crit_nest;
volatile uint32_t rtos_port_saved_mask;

/* 异常入口先在当前任务栈保存寄存器，再换到独立栈调用 C。禁止嵌套 IRQ。 */
_Alignas(16) static rtos_stack_t s_irq_stack[RTOS_CONFIG_ESP_ISR_STACK_WORDS];
static rtos_stack_t *const s_irq_top __attribute__((used)) =
    &s_irq_stack[RTOS_CONFIG_ESP_ISR_STACK_WORDS];
static volatile uint32_t s_in_irq;
static volatile uint32_t s_pending;
static volatile uint32_t s_fault_cause;
static volatile uint32_t s_fault_pc;

extern void rtos_task_exit_handler(void);
extern void rtos_esp_restore(rtos_stack_t *frame) __attribute__((noreturn));

/** @brief 在异常栈上停机，保留故障号和指令地址供调试器读取。 */
static __attribute__((noreturn)) void port_fault(uint32_t cause, uint32_t pc)
{
    s_fault_cause = cause;
    s_fault_pc = pc;
    rtos_assert_fail("ESP trap", __FILE__, __LINE__);
    for (;;) {
    }
}

/** @brief 未注册的 CPU 中断无法安全确认，交给应用覆盖并清除外设中断源。 */
__attribute__((weak)) void rtos_esp_irq_handler(uint32_t line)
{
    port_fault(UINT32_C(0x80000000) | line, 0U);
}

/** @brief 临界区计数异常不改变原屏蔽状态。 */
void rtos_port_critical_nesting_error(uint32_t nesting)
{
    RTOS_ASSERT((nesting > 0U) && (nesting < UINT32_MAX));
    (void)nesting;
}

/** @brief 返回当前全局临界区深度。 */
uint32_t rtos_port_get_critical_nesting(void)
{
    return rtos_port_crit_nest;
}

/** @brief 返回串行 IRQ 分派状态。ESP 无 NVIC 优先级编码。 */
uint32_t rtos_port_isr_priority(void)
{
    return s_in_irq;
}

/** @brief 仅允许可恢复中断且独占最外层临界区的线程阻塞。 */
rtos_bool_t rtos_internal_port_can_block(void)
{
    return ((s_in_irq == 0U) && (rtos_port_crit_nest == 1U) &&
            (rtos_port_saved_mask == 0U)) ? RTOS_TRUE : RTOS_FALSE;
}

/** @brief 启动前屏蔽本核中断，返回启动失败时使用的旧屏蔽值。 */
uint32_t rtos_internal_port_lock_startup(void)
{
    return rtos_port_enter_local_critical();
}

/** @brief 调度器启动失败时恢复原有屏蔽状态。 */
void rtos_internal_port_unlock_startup(uint32_t previous)
{
    rtos_port_set_interrupt_mask(previous);
}

/** @brief 异常入口和退出临界区共享一个切换请求，允许调度器撤销候选。 */
void rtos_port_context_switch(void)
{
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    rtos_perf_on_pend_switch();
#endif
    if (rtos_kernel.sched_state != RTOS_SCHED_RUNNING) {
        return;
    }
    s_pending = 1U;
    if ((s_in_irq == 0U) && (rtos_port_get_interrupt_mask() == 0U)) {
        rtos_port_set_interrupt_mask(0U);
    }
}

/** @brief 从端口时基中断推进内核时钟，回到分派器后统一提交切换。 */
void rtos_port_sys_tick_handler(void)
{
    if (rtos_kernel.sched_state != RTOS_SCHED_RUNNING) {
        return;
    }
    RTOS_PORT_ENTER_CRITICAL();
    rtos_sched_tick();
    RTOS_PORT_EXIT_CRITICAL();
}

/** @brief 先提交当前栈指针，任务被删除时延迟回收逻辑才能安全工作。 */
static rtos_stack_t *port_select_frame(rtos_stack_t *frame)
{
    if (s_pending != 0U) {
        s_pending = 0U;
        rtos_kernel.current_tcb->top_of_stack = frame;
        frame = rtos_sched_commit_context_switch()->top_of_stack;
    }
    return frame;
}

/** @brief 仅从启动路径调用。首任务从预构造的异常帧开始。 */
void rtos_port_start_first_task(void)
{
    rtos_esp_restore(rtos_kernel.current_tcb->top_of_stack);
}

/** @brief 保留兼容入口。应用应通过 rtos_start 取得错误码。 */
void rtos_port_start_scheduler(void)
{
    const rtos_status_t status = rtos_internal_port_prepare_scheduler();

    RTOS_ASSERT(status == RTOS_OK);
    (void)status;
}

/* 槽 0..29 为 x1、x3..x31，依寄存器编号排列。SP 由帧尾还原。 */
enum {
    PORT_RA = 0,
    PORT_GP = 1,
    PORT_TP = 2,
    PORT_A0 = 8,
    PORT_PC = 30,
    PORT_STATUS = 31,
    PORT_WORDS = 32,
    PORT_MIE = 8,
    PORT_MPIE = 128,
    PORT_MPP_MACHINE = 3 << 11,
};

extern void rtos_esp_vectors(void);
extern void rtos_esp_yield_site(void);

/** @brief MIE 清零时返回 1，允许外层屏蔽值原样嵌套。 */
uint32_t rtos_port_get_interrupt_mask(void)
{
    uint32_t status;

    __asm volatile("csrr %0, mstatus" : "=r"(status) :: "memory");
    return ((status & PORT_MIE) == 0U) ? 1U : 0U;
}

/** @brief 清除当前核的全局中断许可位。 */
void rtos_port_disable_interrupts(void)
{
    __asm volatile("csrci mstatus, 8" ::: "memory");
}

/** @brief 开中断前同步处理阻塞。系统调用入口必须唯一，防止编译器复制标签。 */
__attribute__((noipa)) void rtos_port_set_interrupt_mask(uint32_t mask)
{
    rtos_port_disable_interrupts();
    if ((mask != 0U) || (s_in_irq != 0U) || (rtos_port_crit_nest != 0U)) {
        return;
    }
    if (s_pending != 0U) {
        __asm volatile(".global rtos_esp_yield_site\n"
                       "rtos_esp_yield_site:\n"
                       "ecall" ::: "memory");
    }
    /* ECALL 在 MIE=0 时发生。返回原线程后仍由这里开放中断，避免改写
     * 同步陷入帧的 MPIE。异步 IRQ 始终由 mret 恢复原中断许可。 */
    __asm volatile("csrsi mstatus, 8" ::: "memory");
}

/** @brief 仅在线程中且不处于临界区时重新开放中断。 */
void rtos_port_enable_interrupts(void)
{
    rtos_port_set_interrupt_mask(0U);
}

/** @brief 构造可由 mret 恢复的首帧，入口返回时走任务删除路径。 */
rtos_stack_t *rtos_port_init_stack(rtos_stack_t *stack_top, uint32_t stack_size,
                                   rtos_task_func_t entry, void *arg)
{
    const uintptr_t top = (uintptr_t)stack_top & ~(uintptr_t)RTOS_PORT_STACK_ALIGN_MASK;
    rtos_stack_t *const frame = (rtos_stack_t *)top - PORT_WORDS;

    (void)stack_size;
    for (uint32_t i = 0U; i < PORT_WORDS; i++) {
        frame[i] = 0U;
    }
    frame[PORT_RA] = (uint32_t)rtos_task_exit_handler;
    __asm volatile("mv %0, gp" : "=r"(frame[PORT_GP]));
    __asm volatile("mv %0, tp" : "=r"(frame[PORT_TP]));
    frame[PORT_A0] = (uint32_t)arg;
    frame[PORT_PC] = (uint32_t)entry;
    frame[PORT_STATUS] = PORT_MPP_MACHINE | PORT_MPIE;
    return frame;
}

/* 内置时基独占 SYSTIMER 的 UNIT0、TARGET0 和 CPU 中断 5。
 * 自定义板级时基取值为中断号，由 BSP 实现初始化和确认。 */
#if (defined(CONFIG_IDF_TARGET_ESP32C2) + defined(CONFIG_IDF_TARGET_ESP32C3) + \
     defined(CONFIG_IDF_TARGET_ESP32C6) + defined(CONFIG_IDF_TARGET_ESP32H2) + \
     defined(RTOS_ESP_BSP_TICK_IRQ)) != 1
#error "Select exactly one ESP32-C2/C3/C6/H2 target or a BSP timer"
#endif

#if defined(RTOS_ESP_BSP_TICK_IRQ)
#if (RTOS_ESP_BSP_TICK_IRQ < 1) || (RTOS_ESP_BSP_TICK_IRQ > 31)
#error "BSP timer must use CPU interrupt 1..31"
#endif
#define PORT_TICK_LINE RTOS_ESP_BSP_TICK_IRQ
extern rtos_status_t rtos_esp_tick_init(uint32_t rate_hz);
extern void rtos_esp_tick_ack(void);
#else
#define PORT_TICK_LINE 5U
#define PORT_REG(address) (*(volatile uint32_t *)(uintptr_t)(address))
#if defined(CONFIG_IDF_TARGET_ESP32C2) || defined(CONFIG_IDF_TARGET_ESP32C3)
#define PORT_TIMER_BASE 0x60023000U
#define PORT_CLOCK_ENABLE 0x600C0010U
#define PORT_RESET 0x600C0018U
#if defined(CONFIG_IDF_TARGET_ESP32C2)
#define PORT_TIMER_MAP 0x600C2068U
#define PORT_INT_ENABLE 0x600C20B8U
#else
#define PORT_TIMER_MAP 0x600C2094U
#define PORT_INT_ENABLE 0x600C2104U
#endif
#define PORT_PRIORITY_ZERO (PORT_INT_ENABLE + 0x10U)
#else
#if defined(CONFIG_IDF_TARGET_ESP32C6)
#define PORT_TIMER_BASE 0x6000A000U
#define PORT_TIMER_MAP 0x600100E4U
#define PORT_CLOCK_CONTROL 0x60096054U
#else
#define PORT_TIMER_BASE 0x6000B000U
#define PORT_TIMER_MAP 0x600100B4U
#define PORT_CLOCK_CONTROL 0x6009605CU
#endif
#define PORT_INT_ENABLE 0x20001000U
#define PORT_PRIORITY_ZERO (PORT_INT_ENABLE + 0x10U)
#endif

#if defined(CONFIG_IDF_TARGET_ESP32C2) && \
    (defined(CONFIG_XTAL_FREQ_26) + defined(CONFIG_XTAL_FREQ_40) != 1)
#error "Specify CONFIG_XTAL_FREQ_26 or CONFIG_XTAL_FREQ_40 for ESP32-C2"
#endif
#if defined(CONFIG_IDF_TARGET_ESP32C2) && defined(CONFIG_XTAL_FREQ_26)
#define PORT_TIMER_HZ 10400000U
#else
#define PORT_TIMER_HZ 16000000U
#endif
#define PORT_TIMER_CONF PORT_REG(PORT_TIMER_BASE)
#define PORT_TARGET_ENABLE (1U << 24)
#define PORT_COUNTER_ENABLE (1U << 30)
#define PORT_PERIOD_MODE (1U << 30)
#define PORT_TICK_MASK (1U << PORT_TICK_LINE)

/** @brief 清除闹钟 0 的中断状态，写一清零不影响其他通道。 */
static void rtos_esp_tick_ack(void)
{
    PORT_REG(PORT_TIMER_BASE + 0x6CU) = 1U;
    __asm volatile("fence iorw, iorw" ::: "memory");
}

/** @brief 校验周期后按芯片寄存器布局配置电平中断及周期比较器。 */
static rtos_status_t rtos_esp_tick_init(uint32_t rate_hz)
{
    if ((rate_hz == 0U) || ((PORT_TIMER_HZ % rate_hz) != 0U) ||
        ((PORT_TIMER_HZ / rate_hz) < 1024U)) {
        return RTOS_ERR_PARAM;
    }
#if defined(PORT_CLOCK_CONTROL)
    PORT_REG(PORT_CLOCK_CONTROL) = (PORT_REG(PORT_CLOCK_CONTROL) | 1U) & ~2U;
#else
    PORT_REG(PORT_CLOCK_ENABLE) |= 1U << 29;
    PORT_REG(PORT_RESET) &= ~(1U << 29);
#endif
    PORT_TIMER_CONF &= ~PORT_TARGET_ENABLE;
    PORT_REG(PORT_TIMER_BASE + 0x34U) = PORT_PERIOD_MODE | (PORT_TIMER_HZ / rate_hz);
    PORT_REG(PORT_TIMER_BASE + 0x50U) = 1U;
    rtos_esp_tick_ack();
    PORT_REG(PORT_TIMER_MAP) = PORT_TICK_LINE;
    PORT_REG(PORT_INT_ENABLE + 4U) &= ~PORT_TICK_MASK;
    PORT_REG(PORT_PRIORITY_ZERO + 4U * PORT_TICK_LINE) = 1U;
    PORT_REG(PORT_INT_ENABLE + 0x90U) = 1U;
    PORT_REG(PORT_INT_ENABLE) |= PORT_TICK_MASK;
    PORT_REG(PORT_TIMER_BASE + 0x64U) |= 1U;
    PORT_TIMER_CONF |= PORT_COUNTER_ENABLE | PORT_TARGET_ENABLE;
    __asm volatile("fence iorw, iorw" ::: "memory");
    return RTOS_OK;
}
#endif

/** @brief 安装 32 槽向量表，时基拒绝配置时恢复旧入口。 */
rtos_status_t rtos_internal_port_prepare_scheduler(void)
{
    const uint32_t vector = (uint32_t)rtos_esp_vectors | 1U;
    uint32_t previous;
    uint32_t installed;

    if ((rtos_port_crit_nest != 0U) || (s_in_irq != 0U)) {
        return RTOS_ERR_SCHED;
    }
    __asm volatile("csrrw %0, mtvec, %2\n"
                   "csrr %1, mtvec"
                   : "=&r"(previous), "=r"(installed) : "r"(vector) : "memory");
    rtos_status_t status = RTOS_ERR_SCHED;

    if (installed == vector) {
        status = rtos_esp_tick_init(RTOS_CONFIG_TICK_RATE_HZ);
    }
    if (status != RTOS_OK) {
        __asm volatile("csrw mtvec, %0" :: "r"(previous) : "memory");
    }
    return status;
}

/** @brief 区分本端口的同步陷入和 CPU 中断。异常绝不按 Tick 或让出处理。 */
static __attribute__((used)) rtos_stack_t *port_dispatch(rtos_stack_t *frame, uint32_t cause)
{
    if ((cause == 11U) && (frame[PORT_PC] == (uint32_t)rtos_esp_yield_site) &&
        (s_pending != 0U)) {
        frame[PORT_PC] += 4U;
    } else if ((cause & UINT32_C(0xFFFFFFE0)) == UINT32_C(0x80000000)) {
        const uint32_t line = cause & 31U;

        s_in_irq = 1U;
        if (line == PORT_TICK_LINE) {
            rtos_esp_tick_ack();
            rtos_port_sys_tick_handler();
        } else {
            rtos_esp_irq_handler(line);
        }
        s_in_irq = 0U;
    } else {
        port_fault(cause, frame[PORT_PC]);
    }
    return port_select_frame(frame);
}


#if defined(__riscv_atomic)
/* 允许 SC 失败或向专用字写零，避免把 LR 的保留集交给另一任务。 */
static uint32_t s_reservation __attribute__((used));
#endif

/* 每个向量占 4 B。禁止压缩和链接器松弛，保证中断号与跳转槽一一对应。 */
__asm__(
    ".pushsection .text.rtos_esp,\"ax\",@progbits\n"
    ".option push\n"
    ".option norvc\n"
    ".option norelax\n"
    ".balign 256\n"
    ".global rtos_esp_vectors\n"
    "rtos_esp_vectors:\n"
    ".rept 32\n"
    "j .Ltrap\n"
    ".endr\n"
    ".Ltrap:\n"
    "addi sp, sp, -128\n"
    "sw ra, 0(sp)\n"
    "sw gp, 4(sp)\n"
    "sw tp, 8(sp)\n"
    "sw t0, 12(sp)\n"
    "sw t1, 16(sp)\n"
    "sw t2, 20(sp)\n"
    "sw s0, 24(sp)\n"
    "sw s1, 28(sp)\n"
    "sw a0, 32(sp)\n"
    "sw a1, 36(sp)\n"
    "sw a2, 40(sp)\n"
    "sw a3, 44(sp)\n"
    "sw a4, 48(sp)\n"
    "sw a5, 52(sp)\n"
    "sw a6, 56(sp)\n"
    "sw a7, 60(sp)\n"
    "sw s2, 64(sp)\n"
    "sw s3, 68(sp)\n"
    "sw s4, 72(sp)\n"
    "sw s5, 76(sp)\n"
    "sw s6, 80(sp)\n"
    "sw s7, 84(sp)\n"
    "sw s8, 88(sp)\n"
    "sw s9, 92(sp)\n"
    "sw s10, 96(sp)\n"
    "sw s11, 100(sp)\n"
    "sw t3, 104(sp)\n"
    "sw t4, 108(sp)\n"
    "sw t5, 112(sp)\n"
    "sw t6, 116(sp)\n"
    "csrr t0, mepc\n"
    "sw t0, 120(sp)\n"
    "csrr t0, mstatus\n"
    "sw t0, 124(sp)\n"
    "mv a0, sp\n"
    "csrr a1, mcause\n"
    "la t0, s_irq_top\n"
    "lw sp, 0(t0)\n"
    "call port_dispatch\n"
    ".global rtos_esp_restore\n"
    "rtos_esp_restore:\n"
#if defined(__riscv_atomic)
    "la t0, s_reservation\n"
    "sc.w zero, zero, (t0)\n"
#endif
    "mv sp, a0\n"
    "lw t0, 120(sp)\n"
    "csrw mepc, t0\n"
    "lw t0, 124(sp)\n"
    "csrw mstatus, t0\n"
    "lw ra, 0(sp)\n"
    "lw gp, 4(sp)\n"
    "lw tp, 8(sp)\n"
    "lw t0, 12(sp)\n"
    "lw t1, 16(sp)\n"
    "lw t2, 20(sp)\n"
    "lw s0, 24(sp)\n"
    "lw s1, 28(sp)\n"
    "lw a0, 32(sp)\n"
    "lw a1, 36(sp)\n"
    "lw a2, 40(sp)\n"
    "lw a3, 44(sp)\n"
    "lw a4, 48(sp)\n"
    "lw a5, 52(sp)\n"
    "lw a6, 56(sp)\n"
    "lw a7, 60(sp)\n"
    "lw s2, 64(sp)\n"
    "lw s3, 68(sp)\n"
    "lw s4, 72(sp)\n"
    "lw s5, 76(sp)\n"
    "lw s6, 80(sp)\n"
    "lw s7, 84(sp)\n"
    "lw s8, 88(sp)\n"
    "lw s9, 92(sp)\n"
    "lw s10, 96(sp)\n"
    "lw s11, 100(sp)\n"
    "lw t3, 104(sp)\n"
    "lw t4, 108(sp)\n"
    "lw t5, 112(sp)\n"
    "lw t6, 116(sp)\n"
    "addi sp, sp, 128\n"
    "mret\n"
    ".option pop\n"
    ".popsection\n"
);
