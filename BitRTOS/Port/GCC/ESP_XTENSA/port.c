/**
 * @file port.c
 * @brief ESP32、ESP32-S2、ESP32-S3 单核 Xtensa LX6/LX7 窗口 ABI 端口。
 * @details 独占 VECBASE、EXCSAVE1、CCOMPARE0 及一级中断分派。
 *          运行时 CPU 频率固定。ESP32-S3 任务不可使用 PIE 向量扩展。
 */
#if !defined(__XTENSA__) || (__XCHAL_NUM_AREGS != 64) || !defined(__XTENSA_EL__)
#error "Use the little-endian ESP Xtensa compiler with 64 address registers"
#endif
#if (defined(CONFIG_IDF_TARGET_ESP32) + defined(CONFIG_IDF_TARGET_ESP32S2) + \
     defined(CONFIG_IDF_TARGET_ESP32S3)) != 1
#error "Choose one ESP32, ESP32-S2 or ESP32-S3 target"
#endif
#if (defined(CONFIG_IDF_TARGET_ESP32S2) && __XCHAL_HAVE_FP) || \
    (!defined(CONFIG_IDF_TARGET_ESP32S2) && !__XCHAL_HAVE_FP) || \
    (defined(CONFIG_IDF_TARGET_ESP32) && (__XTENSA_MARCH_EARLIEST >= 270000)) || \
    (defined(CONFIG_IDF_TARGET_ESP32S3) && (__XTENSA_MARCH_EARLIEST < 270000))
#error "Xtensa compiler does not match the selected ESP chip"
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

/* 槽 0..63 为从当前 WINDOWBASE 开始的全部物理寄存器。
 * 槽 64..81 为特殊寄存器，82..99 为浮点状态。栈顶预留 ABI 溢出区。 */
enum {
    PORT_WORDS = 112,
    PORT_WINDOW_START = 65,
    PORT_PS = 66,
    PORT_PC = 67,
    PORT_THREAD = 69,
    PORT_LEVEL_MASK = 15,
    PORT_TICK_LINE = 6,
    PORT_TICK_BIT = 1 << PORT_TICK_LINE,
    PORT_LEVEL_ONE = 0x000637FF,
};

extern void rtos_esp_vectors(void);
extern void rtos_esp_yield_site(void);
static uint32_t s_interval;
static uint32_t s_deadline;

/** @brief 只暴露 PS 的 INTLEVEL 域，不携带调用窗口状态。 */
uint32_t rtos_port_get_interrupt_mask(void)
{
    uint32_t ps;

    __asm volatile("rsr.ps %0" : "=a"(ps) :: "memory");
    return ps & PORT_LEVEL_MASK;
}

/** @brief 屏蔽可屏蔽中断，窗口溢出仍由专用向量处理。 */
void rtos_port_disable_interrupts(void)
{
    (void)rtos_port_enter_local_critical();
}

/** @brief 开中断前处理待切换任务。恢复时保留本次函数调用的 PS 其他位。 */
__attribute__((noipa)) void rtos_port_set_interrupt_mask(uint32_t mask)
{
    uint32_t ps;

    __asm volatile("rsil %0, 15" : "=a"(ps) :: "memory");
    if ((s_in_irq != 0U) || (rtos_port_crit_nest != 0U)) {
        return;
    }
    mask &= PORT_LEVEL_MASK;
    if ((mask == 0U) && (s_pending != 0U)) {
        __asm volatile(".global rtos_esp_yield_site\n"
                       "rtos_esp_yield_site:\n"
                       "syscall" ::: "memory");
    } else {
        ps = (ps & ~(uint32_t)PORT_LEVEL_MASK) | mask;
        __asm volatile("wsr.ps %0\nrsync" :: "a"(ps) : "memory");
    }
}

/** @brief 在线程中重新开放一级中断。 */
void rtos_port_enable_interrupts(void)
{
    rtos_port_set_interrupt_mask(0U);
}

/** @brief 首次进入模拟 call4，正常返回时由内核删除任务。 */
static void port_task_start(rtos_task_func_t entry, void *arg)
{
    entry(arg);
    rtos_task_exit_handler();
}

/** @brief 构造包含单个活动窗口、初始线程指针和入口参数的异常帧。 */
rtos_stack_t *rtos_port_init_stack(rtos_stack_t *stack_top, uint32_t stack_size,
                                   rtos_task_func_t entry, void *arg)
{
    const uintptr_t top = (uintptr_t)stack_top & ~(uintptr_t)RTOS_PORT_STACK_ALIGN_MASK;
    rtos_stack_t *const frame = (rtos_stack_t *)top - PORT_WORDS;

    (void)stack_size;
    for (uint32_t i = 0U; i < PORT_WORDS; i++) {
        frame[i] = 0U;
    }
    frame[1] = (uint32_t)top;
    frame[6] = (uint32_t)entry;
    frame[7] = (uint32_t)arg;
    frame[PORT_WINDOW_START] = 1U;
    frame[PORT_PS] = 0x50030U; /* WOE、CALLINC=1、UM、EXCM。rfe 清除 EXCM。 */
    frame[PORT_PC] = (uint32_t)port_task_start;
    __asm volatile("rur.threadptr %0" : "=a"(frame[PORT_THREAD]));
    return frame;
}

/** @brief 按上一个目标时刻重装比较寄存器，超过周期时避免等到计数回绕。 */
static void port_arm_tick(void)
{
    uint32_t now;

    __asm volatile("rsr.ccount %0" : "=a"(now));
    s_deadline += s_interval;
    if ((int32_t)(s_deadline - now) < 256) {
        s_deadline = now + s_interval;
    }
    __asm volatile("wsr.ccompare0 %0\nrsync" :: "a"(s_deadline) : "memory");
    /* 跨越比较点后再写 CCOMPARE 会丢中断。二次读数覆盖取指停顿。 */
    __asm volatile("rsr.ccount %0" : "=a"(now));
    if ((int32_t)(s_deadline - now) <= 0) {
        s_deadline = now + s_interval;
        __asm volatile("wsr.ccompare0 %0\nrsync" :: "a"(s_deadline) : "memory");
    }
}

/** @brief 接管向量和本核比较器。拒绝需要二级及以上中断的 BSP。 */
rtos_status_t rtos_internal_port_prepare_scheduler(void)
{
    const uint32_t clock = SystemCoreClock;
    const uint32_t rate = RTOS_CONFIG_TICK_RATE_HZ;
    uint32_t enabled;

    if ((rtos_port_crit_nest != 0U) || (s_in_irq != 0U)) {
        return RTOS_ERR_SCHED;
    }
    if (((clock % rate) != 0U) || ((clock / rate) < 1024U) ||
        ((clock / rate) > INT32_MAX)) {
        return RTOS_ERR_PARAM;
    }
    __asm volatile("rsr.intenable %0" : "=a"(enabled));
    if ((enabled & ~(uint32_t)PORT_LEVEL_ONE) != 0U) {
        return RTOS_ERR_PARAM;
    }
    __asm volatile("wsr.vecbase %0\nrsync" :: "a"(rtos_esp_vectors) : "memory");
#if __XCHAL_HAVE_FP
    __asm volatile("wsr.cpenable %0\nrsync" :: "a"(1U) : "memory");
#endif
    s_interval = clock / rate;
    __asm volatile("rsr.ccount %0" : "=a"(s_deadline));
    port_arm_tick();
    __asm volatile("wsr.intenable %0\nrsync" :: "a"(enabled | PORT_TICK_BIT) : "memory");
    return RTOS_OK;
}

/** @brief 每次入口仅处理可见的一级中断，未撤销的外设信号将再次触发。 */
static __attribute__((used)) rtos_stack_t *port_dispatch(rtos_stack_t *frame, uint32_t cause)
{
    if ((cause == 1U) && (frame[PORT_PC] == (uint32_t)rtos_esp_yield_site) &&
        (s_pending != 0U)) {
        frame[PORT_PC] += 3U;
        frame[PORT_PS] &= ~(uint32_t)PORT_LEVEL_MASK;
    } else if (cause == 4U) {
        uint32_t pending;
        uint32_t enabled;

        s_in_irq = 1U;
        __asm volatile("rsr.interrupt %0" : "=a"(pending));
        __asm volatile("rsr.intenable %0" : "=a"(enabled));
        pending &= enabled & PORT_LEVEL_ONE;
        if ((pending & PORT_TICK_BIT) != 0U) {
            port_arm_tick();
            rtos_port_sys_tick_handler();
            pending &= ~(uint32_t)PORT_TICK_BIT;
        }
        while (pending != 0U) {
            const uint32_t line = (uint32_t)__builtin_ctz(pending);

            rtos_esp_irq_handler(line);
            pending &= pending - 1U;
        }
        s_in_irq = 0U;
    } else {
        port_fault(cause, frame[PORT_PC]);
    }
    return port_select_frame(frame);
}

/* XEA2 的六个窗口向量依次为 call4/8/12 的溢出和下溢槽，各占 64 字节。
 * 其他异常只开放一级入口。每次 rotw 3 后 a3 接收上一窗口的 a15，
 * 可在不使用额外寄存器的情况下依次保存剩余四组各 12 个物理寄存器。 */
__asm__(
    ".pushsection .text.rtos_esp,\"ax\",@progbits\n"
    ".begin no-transform\n"
    ".balign 1024\n"
    ".global rtos_esp_vectors\n"
    "rtos_esp_vectors:\n"
    ".org rtos_esp_vectors + 0\n"
    "s32e a0, a5, -16\n"
    "s32e a1, a5, -12\n"
    "s32e a2, a5, -8\n"
    "s32e a3, a5, -4\n"
    "rfwo\n"
    ".org rtos_esp_vectors + 64\n"
    "l32e a0, a5, -16\n"
    "l32e a1, a5, -12\n"
    "l32e a2, a5, -8\n"
    "l32e a3, a5, -4\n"
    "rfwu\n"
    ".org rtos_esp_vectors + 128\n"
    "s32e a0, a9, -16\n"
    "l32e a0, a1, -12\n"
    "s32e a1, a9, -12\n"
    "s32e a2, a9, -8\n"
    "s32e a3, a9, -4\n"
    "s32e a4, a0, -32\n"
    "s32e a5, a0, -28\n"
    "s32e a6, a0, -24\n"
    "s32e a7, a0, -20\n"
    "rfwo\n"
    ".org rtos_esp_vectors + 192\n"
    "l32e a0, a9, -16\n"
    "l32e a1, a9, -12\n"
    "l32e a7, a1, -12\n"
    "l32e a2, a9, -8\n"
    "l32e a3, a9, -4\n"
    "l32e a4, a7, -32\n"
    "l32e a5, a7, -28\n"
    "l32e a6, a7, -24\n"
    "l32e a7, a7, -20\n"
    "rfwu\n"
    ".org rtos_esp_vectors + 256\n"
    "s32e a0, a13, -16\n"
    "l32e a0, a1, -12\n"
    "s32e a1, a13, -12\n"
    "s32e a2, a13, -8\n"
    "s32e a3, a13, -4\n"
    "s32e a4, a0, -48\n"
    "s32e a5, a0, -44\n"
    "s32e a6, a0, -40\n"
    "s32e a7, a0, -36\n"
    "s32e a8, a0, -32\n"
    "s32e a9, a0, -28\n"
    "s32e a10, a0, -24\n"
    "s32e a11, a0, -20\n"
    "rfwo\n"
    ".org rtos_esp_vectors + 320\n"
    "l32e a0, a13, -16\n"
    "l32e a1, a13, -12\n"
    "l32e a11, a1, -12\n"
    "l32e a2, a13, -8\n"
    "l32e a3, a13, -4\n"
    "l32e a4, a11, -48\n"
    "l32e a5, a11, -44\n"
    "l32e a6, a11, -40\n"
    "l32e a7, a11, -36\n"
    "l32e a8, a11, -32\n"
    "l32e a9, a11, -28\n"
    "l32e a10, a11, -24\n"
    "l32e a11, a11, -20\n"
    "rfwu\n"
    ".org rtos_esp_vectors + 384\n"
    "j .Lhalt\n"
    ".org rtos_esp_vectors + 448\n"
    "j .Lhalt\n"
    ".org rtos_esp_vectors + 512\n"
    "j .Lhalt\n"
    ".org rtos_esp_vectors + 576\n"
    "j .Lhalt\n"
    ".org rtos_esp_vectors + 640\n"
    "j .Lhalt\n"
    ".org rtos_esp_vectors + 704\n"
    "j .Lhalt\n"
    ".org rtos_esp_vectors + 768\n"
    "j .Ltrap\n"
    ".org rtos_esp_vectors + 832\n"
    "j .Ltrap\n"
    ".org rtos_esp_vectors + 896\n"
    "j .Lhalt\n"
    ".org rtos_esp_vectors + 960\n"
    "j .Lhalt\n"
    ".Lhalt:\n"
    "j .Lhalt\n"
    ".balign 4\n"
    ".Lirq:\n"
    ".word s_irq_top\n"
    ".Lirq_ps:\n"
    ".word 0x4002f\n"
    ".Ltrap:\n"
    "addmi a1, a1, -512\n"
    "addi a1, a1, 64\n"
    "s32i a0, a1, 0\n"
    "addmi a0, a1, 512\n"
    "addi a0, a0, -64\n"
    "s32i a0, a1, 4\n"
    "s32i a2, a1, 8\n"
    "s32i a3, a1, 12\n"
    "s32i a4, a1, 16\n"
    "s32i a5, a1, 20\n"
    "s32i a6, a1, 24\n"
    "s32i a7, a1, 28\n"
    "s32i a8, a1, 32\n"
    "s32i a9, a1, 36\n"
    "s32i a10, a1, 40\n"
    "s32i a11, a1, 44\n"
    "s32i a12, a1, 48\n"
    "s32i a13, a1, 52\n"
    "s32i a14, a1, 56\n"
    "s32i a15, a1, 60\n"
    ".macro bank delta\n"
    "s32i a4, a3, \\delta + 0\n"
    "s32i a5, a3, \\delta + 4\n"
    "s32i a6, a3, \\delta + 8\n"
    "s32i a7, a3, \\delta + 12\n"
    "s32i a8, a3, \\delta + 16\n"
    "s32i a9, a3, \\delta + 20\n"
    "s32i a10, a3, \\delta + 24\n"
    "s32i a11, a3, \\delta + 28\n"
    "s32i a12, a3, \\delta + 32\n"
    "s32i a13, a3, \\delta + 36\n"
    "s32i a14, a3, \\delta + 40\n"
    "s32i a15, a3, \\delta + 44\n"
    ".endm\n"
    "mov a15, a1\n"
    "rotw 3\n"
    "bank 64\n"
    "mov a15, a3\n"
    "rotw 3\n"
    "bank 112\n"
    "mov a15, a3\n"
    "rotw 3\n"
    "bank 160\n"
    "mov a15, a3\n"
    "rotw 3\n"
    "bank 208\n"
    "rotw 4\n"
    ".purgem bank\n"
    "rsr.windowbase a0\n"
    "s32i a0, a1, 256\n"
    "rsr.windowstart a0\n"
    "s32i a0, a1, 260\n"
    "rsr.ps a0\n"
    "s32i a0, a1, 264\n"
    "rsr.epc1 a0\n"
    "s32i a0, a1, 268\n"
    "rsr.sar a0\n"
    "s32i a0, a1, 272\n"
    "rur.threadptr a0\n"
    "s32i a0, a1, 276\n"
);

#if __XCHAL_HAVE_FP
__asm__(
    "rsr.lbeg a0\n"
    "s32i a0, a1, 280\n"
    "rsr.lend a0\n"
    "s32i a0, a1, 284\n"
    "rsr.lcount a0\n"
    "s32i a0, a1, 288\n"
    "rsr.scompare1 a0\n"
    "s32i a0, a1, 292\n"
    "rsr.br a0\n"
    "s32i a0, a1, 296\n"
    "rsr.acclo a0\n"
    "s32i a0, a1, 300\n"
    "rsr.acchi a0\n"
    "s32i a0, a1, 304\n"
    "rsr.m0 a0\n"
    "s32i a0, a1, 308\n"
    "rsr.m1 a0\n"
    "s32i a0, a1, 312\n"
    "rsr.m2 a0\n"
    "s32i a0, a1, 316\n"
    "rsr.m3 a0\n"
    "s32i a0, a1, 320\n"
    "rur.fcr a0\n"
    "s32i a0, a1, 324\n"
    "rur.fsr a0\n"
    "s32i a0, a1, 328\n"
    "ssi f0, a1, 336\n"
    "ssi f1, a1, 340\n"
    "ssi f2, a1, 344\n"
    "ssi f3, a1, 348\n"
    "ssi f4, a1, 352\n"
    "ssi f5, a1, 356\n"
    "ssi f6, a1, 360\n"
    "ssi f7, a1, 364\n"
    "ssi f8, a1, 368\n"
    "ssi f9, a1, 372\n"
    "ssi f10, a1, 376\n"
    "ssi f11, a1, 380\n"
    "ssi f12, a1, 384\n"
    "ssi f13, a1, 388\n"
    "ssi f14, a1, 392\n"
    "ssi f15, a1, 396\n"
);
#endif

/* 中断栈从一个干净的寄存器窗口开始，C 分派器在屏蔽 IRQ 时仍可发生窗口溢出。 */
__asm__(
    "wsr.excsave1 a1\n"
    "movi a0, 0\n"
    "wsr.windowbase a0\n"
    "movi a0, 1\n"
    "wsr.windowstart a0\n"
    "rsync\n"
    "rsr.excsave1 a6\n"
    "rsr.exccause a7\n"
    "l32r a1, .Lirq\n"
    "l32i a1, a1, 0\n"
    "l32r a0, .Lirq_ps\n"
    "wsr.ps a0\n"
    "rsync\n"
    "movi a0, 0\n"
    "call4 port_dispatch\n"
    "mov a2, a6\n"
    "j .Lrestore\n"
    ".balign 4\n"
    ".global rtos_esp_restore\n"
    "rtos_esp_restore:\n"
    "entry a1, 16\n"
    ".Lrestore:\n"
    "mov a1, a2\n"
    "movi a0, 31\n"
    "wsr.ps a0\n"
    "rsync\n"
    "wsr.excsave1 a1\n"
);

#if __XCHAL_HAVE_FP
__asm__(
    "l32i a0, a1, 280\n"
    "wsr.lbeg a0\n"
    "l32i a0, a1, 284\n"
    "wsr.lend a0\n"
    "l32i a0, a1, 288\n"
    "wsr.lcount a0\n"
    "l32i a0, a1, 292\n"
    "wsr.scompare1 a0\n"
    "l32i a0, a1, 296\n"
    "wsr.br a0\n"
    "l32i a0, a1, 300\n"
    "wsr.acclo a0\n"
    "l32i a0, a1, 304\n"
    "wsr.acchi a0\n"
    "l32i a0, a1, 308\n"
    "wsr.m0 a0\n"
    "l32i a0, a1, 312\n"
    "wsr.m1 a0\n"
    "l32i a0, a1, 316\n"
    "wsr.m2 a0\n"
    "l32i a0, a1, 320\n"
    "wsr.m3 a0\n"
    "l32i a0, a1, 324\n"
    "wur.fcr a0\n"
    "l32i a0, a1, 328\n"
    "wur.fsr a0\n"
    "lsi f0, a1, 336\n"
    "lsi f1, a1, 340\n"
    "lsi f2, a1, 344\n"
    "lsi f3, a1, 348\n"
    "lsi f4, a1, 352\n"
    "lsi f5, a1, 356\n"
    "lsi f6, a1, 360\n"
    "lsi f7, a1, 364\n"
    "lsi f8, a1, 368\n"
    "lsi f9, a1, 372\n"
    "lsi f10, a1, 376\n"
    "lsi f11, a1, 380\n"
    "lsi f12, a1, 384\n"
    "lsi f13, a1, 388\n"
    "lsi f14, a1, 392\n"
    "lsi f15, a1, 396\n"
);
#endif

/* 恢复时逆序旋转，直到 a15 再次指向原始帧。最后恢复 SP。 */
__asm__(
    "l32i a0, a1, 276\n"
    "wur.threadptr a0\n"
    "l32i a0, a1, 272\n"
    "wsr.sar a0\n"
    "l32i a0, a1, 268\n"
    "wsr.epc1 a0\n"
    "l32i a0, a1, 264\n"
    "wsr.ps a0\n"
    "l32i a0, a1, 260\n"
    "l32i a2, a1, 256\n"
    "wsr.windowstart a0\n"
    "wsr.windowbase a2\n"
    "rsync\n"
    ".macro bank delta\n"
    "l32i a4, a3, \\delta + 0\n"
    "l32i a5, a3, \\delta + 4\n"
    "l32i a6, a3, \\delta + 8\n"
    "l32i a7, a3, \\delta + 12\n"
    "l32i a8, a3, \\delta + 16\n"
    "l32i a9, a3, \\delta + 20\n"
    "l32i a10, a3, \\delta + 24\n"
    "l32i a11, a3, \\delta + 28\n"
    "l32i a12, a3, \\delta + 32\n"
    "l32i a13, a3, \\delta + 36\n"
    "l32i a14, a3, \\delta + 40\n"
    "l32i a15, a3, \\delta + 44\n"
    ".endm\n"
    "rotw -4\n"
    "rsr.excsave1 a3\n"
    "bank 208\n"
    "rotw -3\n"
    "mov a3, a15\n"
    "bank 160\n"
    "rotw -3\n"
    "mov a3, a15\n"
    "bank 112\n"
    "rotw -3\n"
    "mov a3, a15\n"
    "bank 64\n"
    "rotw -3\n"
    ".purgem bank\n"
    "mov a1, a15\n"
    "l32i a0, a1, 0\n"
    "l32i a2, a1, 8\n"
    "l32i a3, a1, 12\n"
    "l32i a4, a1, 16\n"
    "l32i a5, a1, 20\n"
    "l32i a6, a1, 24\n"
    "l32i a7, a1, 28\n"
    "l32i a8, a1, 32\n"
    "l32i a9, a1, 36\n"
    "l32i a10, a1, 40\n"
    "l32i a11, a1, 44\n"
    "l32i a12, a1, 48\n"
    "l32i a13, a1, 52\n"
    "l32i a14, a1, 56\n"
    "l32i a15, a1, 60\n"
    "l32i a1, a1, 4\n"
    "rfe\n"
    ".end no-transform\n"
    ".popsection\n"
);
