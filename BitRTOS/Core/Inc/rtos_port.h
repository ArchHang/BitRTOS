/**
 * @file    rtos_port.h
 * @brief   处理器移植层接口
 *
 * @details 从 Port/GCC 选择一份与处理器和 ABI 匹配的 port.c。
 *          Cortex-M 使用 SysTick 和 PendSV。ESP 使用单核异常入口与独立中断栈。
 *          时钟树、启动代码和链接布局由板级工程负责。
 */
#ifndef RTOS_PORT_H_
#define RTOS_PORT_H_

#include <stdint.h>
#include "rtos_config.h"
#include "rtos_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================== 系统时钟(由用户工程提供) ============================== */

/**
 * @brief 系统主频(Hz)。
 * @details  由用户工程(如 STM32CubeMX 生成的 system_stm32xx.c)定义并初始化。
 *           Cortex-M 使用该值配置 SysTick，Xtensa 用于 CCOMPARE0。
 *           ESP RV32 使用独立时基，性能统计仍需正确的 CPU 频率。
 *           用户必须在启动调度器前完成时钟配置并设置此变量。
 */
extern uint32_t SystemCoreClock;

/* ============================== 临界区宏 ============================== */

/* 全局临界区嵌套计数与最外层进入前的屏蔽状态，由 port.c 定义。 */
extern volatile uint32_t rtos_port_crit_nest;
extern volatile uint32_t rtos_port_saved_mask;

/** @brief Report an unpaired exit or an overflowing critical nesting count.
 *  @param nesting Invalid count; assertions disabled means leave state unchanged. */
void rtos_port_critical_nesting_error(uint32_t nesting);

/**
 * @brief [guard G-3] 返回当前激活中断的 NVIC 优先级(高位对齐的寄存器值)。
 * @details ESP 分派器中返回 1。线程模式返回 0。用于 ISR-API 入口断言: 优先级数值高于
 *          MAX_SYSCALL(即数值 < 0x50)的中断违规调用内核 API 时,
 *          BASEPRI 屏蔽失效, 会静默破坏内核数据结构(FreeRTOS 的
 *          vPortValidateInterruptPriority 等价物)。
 */
uint32_t rtos_port_isr_priority(void);

/**
 * @brief 读取端口屏蔽值。RV32 返回 MIE 的反值，Xtensa 返回 INTLEVEL。
 */
uint32_t rtos_port_get_interrupt_mask(void);

/**
 * @brief 设置中断屏蔽级别。
 */
void rtos_port_set_interrupt_mask(uint32_t mask);

/* For synchronous leaf operations that never call the scheduler or a callback.
 * The saved state belongs to this invocation and does not use shared nesting. */
static inline uint32_t rtos_port_enter_local_critical(void)
{
    uint32_t mask;
#if defined(__riscv)
    __asm volatile("csrrci %0, mstatus, 8" : "=r"(mask) :: "memory");
    mask = ((mask & 8U) == 0U) ? 1U : 0U;
#elif defined(__XTENSA__)
    __asm volatile("rsil %0, 15" : "=a"(mask) :: "memory");
    mask &= 15U;
#elif RTOS_CONFIG_USE_BASEPRI
    uint32_t primask;
    __asm volatile("mrs %0, primask\n"
                   "cpsid i\n"
                   "mrs %1, basepri\n"
                   "msr basepri_max, %2\n"
                   "isb\n"
                   "msr primask, %0\n"
                   : "=&r"(primask), "=&r"(mask)
                   : "r"(RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)
                   : "memory");
#else
    __asm volatile("mrs %0, primask\n"
                   "cpsid i\n" : "=r"(mask) :: "memory");
#endif
    return mask;
}

static inline void rtos_port_exit_local_critical(uint32_t mask)
{
#if RTOS_PORT_ESP
    rtos_port_set_interrupt_mask(mask);
#elif RTOS_CONFIG_USE_BASEPRI
    uint32_t primask;
    __asm volatile("mrs %0, primask\n"
                   "cpsid i\n"
                   "msr basepri, %1\n"
                   "msr primask, %0\n"
                   "isb\n"
                   : "=&r"(primask) : "r"(mask) : "memory");
#else
    __asm volatile("msr primask, %0\n"
                   "isb\n" :: "r"(mask) : "memory");
#endif
}

/**
 * @brief 进入临界区: 屏蔽 RTOS 系统调用级中断(内联, 支持嵌套)。
 * @details ESP 屏蔽本核可屏蔽中断，最外层恢复原值并处理切换请求。
 *          Cortex-M 主线使用 BASEPRI_MAX 屏蔽优先级数值 >= MAX_SYSCALL_INTERRUPT_PRIORITY
 *          的中断。这样高优先级中断(如硬实时控制环)仍可抢占内核临界区，
 *          保证实时性。
 *          保留调用方更严格的屏蔽状态；最外层退出时恢复原值。
 *          PRIMASK 配置同样保存并恢复进入前的全局中断状态。
 *          计数/保存槽位的更新由短暂 PRIMASK 事务保护，随后恢复调用方
 *          PRIMASK；BASEPRI 模式的临界区主体仍可被高优先级中断抢占。
 * @note   高优先级中断仍不得访问内核对象。NMI/HardFault 不得调用本原语。
 */
static inline void rtos_port_enter_critical(void)
{
#if RTOS_PORT_ESP
    const uint32_t mask = rtos_port_enter_local_critical();
    const uint32_t nesting = rtos_port_crit_nest;

    if (nesting == UINT32_MAX) {
        rtos_port_set_interrupt_mask(mask);
        rtos_port_critical_nesting_error(nesting);
        return;
    }
    if (nesting == 0U) {
        rtos_port_saved_mask = mask;
    }
    rtos_port_crit_nest = nesting + 1U;
#else
    uint32_t previous_mask;
    uint32_t previous_primask;

    /* C cannot read/write CPU mask registers. Save PRIMASK before CPSID so
     * even a caller that already disabled IRQs retains its exact state. */
    __asm__ __volatile__(" mrs %0, primask \n"
                         " cpsid i        \n" : "=r"(previous_primask) :: "memory");
#if RTOS_CONFIG_USE_BASEPRI
    /* BASEPRI_MAX can only strengthen masking. Preserve the caller's mask
     * at the outermost entry, including masks stricter than the RTOS limit. */
    __asm volatile(" mrs %0, basepri     \n"
                   " msr basepri_max, %1 \n"
                   " isb                 \n" : "=&r"(previous_mask)
                   : "r"(RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)
                   : "memory");
#else
    previous_mask = previous_primask;
#endif
    /* BASEPRI alone cannot protect this shared transaction from priorities
     * above the syscall threshold. PRIMASK covers the entire publication. */
    uint32_t nesting = rtos_port_crit_nest;
    if (nesting == UINT32_MAX) {
#if RTOS_CONFIG_USE_BASEPRI
        __asm__ __volatile__(" msr basepri, %0 \n" :: "r"(previous_mask) : "memory");
#endif
        __asm__ __volatile__(" msr primask, %0 \n" :: "r"(previous_primask) : "memory");
        rtos_port_critical_nesting_error(nesting);
        return;
    }
    if (nesting == 0U) {
        rtos_port_saved_mask = previous_mask;
    }
    rtos_port_crit_nest = nesting + 1U;
#if RTOS_CONFIG_USE_BASEPRI
    __asm__ __volatile__(" msr primask, %0 \n" :: "r"(previous_primask) : "memory");
#endif
#endif
}

/**
 * @brief 退出临界区: 当嵌套计数归零时恢复进入前的 BASEPRI 或 PRIMASK。
 */
static inline void rtos_port_exit_critical(void)
{
#if RTOS_PORT_ESP
    const uint32_t nesting = rtos_port_crit_nest;

    if (nesting == 0U) {
        rtos_port_critical_nesting_error(nesting);
        return;
    }
    rtos_port_crit_nest = nesting - 1U;
    if (nesting == 1U) {
        /* 阻塞调用在此同步交出 CPU，恢复后才能读取等待结果。 */
        rtos_port_set_interrupt_mask(rtos_port_saved_mask);
    }
#else
    uint32_t previous_primask;

    /* Keep zero publication and saved-mask restoration indivisible even to
     * high-priority IRQs. The critical body itself is never covered here. */
    __asm__ __volatile__(" mrs %0, primask \n"
                         " cpsid i        \n" : "=r"(previous_primask) :: "memory");
    uint32_t nesting = rtos_port_crit_nest;
    if (nesting == 0U) {
        __asm__ __volatile__(" msr primask, %0 \n" :: "r"(previous_primask) : "memory");
        rtos_port_critical_nesting_error(nesting);
        return;
    }
    nesting--;
    rtos_port_crit_nest = nesting;
    if (nesting == 0U) {
#if RTOS_CONFIG_USE_BASEPRI
        __asm volatile(" msr basepri, %0 \n" :: "r"(rtos_port_saved_mask) : "memory");
#else
        __asm volatile(" msr primask, %0 \n" :: "r"(rtos_port_saved_mask) : "memory");
#endif
    }
#if RTOS_CONFIG_USE_BASEPRI
    __asm__ __volatile__(" msr primask, %0 \n" :: "r"(previous_primask) : "memory");
#endif
    /* A blocking API must not read its initial wait_result before pending
     * PendSV runs. Cortex-M4 may retire two instructions after unmasking;
     * ISB makes recognition precede the caller's next load (Arm AN321 4.7).
     * This is also required by the PRIMASK-only configuration. */
    __asm__ __volatile__(" isb \n" ::: "memory");
#endif
}

/**
 * @brief 在中断处理函数中是否处于中断上下文([perf P-4] 内联, 消除函数调用)。
 */
static inline rtos_bool_t rtos_port_in_isr(void)
{
#if RTOS_PORT_ESP
    return (rtos_port_isr_priority() != 0U) ? RTOS_TRUE : RTOS_FALSE;
#else
    uint32_t ipsr;
    __asm volatile(" mrs %0, ipsr \n" : "=r"(ipsr) :: "memory");
    return (ipsr != 0U) ? RTOS_TRUE : RTOS_FALSE;
#endif
}

#if RTOS_CONFIG_USE_DIAG
/** @brief 仅由配对临界区宏调用，原始屏蔽原语保持独立。 */
uint32_t rtos_diag_lock(const char *file, uint32_t line, rtos_bool_t local);

/** @brief 先结束计时，再恢复屏蔽。恢复后可能已发生任务切换。 */
void rtos_diag_unlock(uint32_t saved, rtos_bool_t local);

#if defined(__FILE_NAME__)
#define RTOS_DIAG_FILE __FILE_NAME__
#else
#define RTOS_DIAG_FILE __FILE__
#endif
#define RTOS_PORT_ENTER_LOCAL_CRITICAL() rtos_diag_lock(RTOS_DIAG_FILE, __LINE__, RTOS_TRUE)
#define RTOS_PORT_EXIT_LOCAL_CRITICAL(mask) rtos_diag_unlock((mask), RTOS_TRUE)
#define RTOS_PORT_ENTER_CRITICAL() ((void)rtos_diag_lock(RTOS_DIAG_FILE, __LINE__, RTOS_FALSE))
#define RTOS_PORT_EXIT_CRITICAL() rtos_diag_unlock(0U, RTOS_FALSE)
#else
#define RTOS_PORT_ENTER_LOCAL_CRITICAL() rtos_port_enter_local_critical()
#define RTOS_PORT_EXIT_LOCAL_CRITICAL(mask) rtos_port_exit_local_critical(mask)
#define RTOS_PORT_ENTER_CRITICAL() rtos_port_enter_critical()
#define RTOS_PORT_EXIT_CRITICAL() rtos_port_exit_critical()
#endif

/** @brief 中断上下文判断(宏形式, 兼容既有调用)。 */
#define RTOS_PORT_IN_ISR() rtos_port_in_isr()

/** @brief 禁用全局中断(最高级别保护，尽量少用)。 */
#define RTOS_PORT_DISABLE_INTERRUPTS() rtos_port_disable_interrupts()

/** @brief 恢复全局中断(与 DISABLE 配对)。 */
#define RTOS_PORT_ENABLE_INTERRUPTS() rtos_port_enable_interrupts()

/* ============================== 栈与对齐 ============================== */

/** @brief 栈数据单元类型(Cortex-M 为 32 位)。 */
typedef uint32_t rtos_stack_t;

/** @brief 栈对齐掩码，Cortex-M 为 8 字节，ESP 为 16 字节。 */
#define RTOS_PORT_STACK_ALIGN_MASK ((rtos_stack_t)(RTOS_CONFIG_STACK_ALIGNMENT - 1U))

#if !RTOS_PORT_ESP
/** @brief EXC_RETURN: bit2=1 使用 PSP，bit3=1 返回线程模式。
 *         bit4=1 / 0xFFFFFFFD: 基本硬件帧，8 字(R0-R3/R12/LR/PC/xPSR)。
 *         bit4=0 / 0xFFFFFFED: 扩展硬件帧，26 字(18 字 FP + 8 字核心寄存器)。
 *         S16-S31 不在硬件帧内，由 PendSV 另行软件保存和恢复。
 *         硬件可能另加一个字以维持异常栈的 8 字节对齐。 */
#if RTOS_PORT_ARMV8M
/* Armv8-M 仅单一非安全上下文。S 和 ES 均为零，DCRS 为一。 */
#define RTOS_PORT_EXC_RETURN_NO_FPU (0xFFFFFFBCUL)
#define RTOS_PORT_EXC_RETURN_WITH_FPU (0xFFFFFFACUL)
#else
#define RTOS_PORT_EXC_RETURN_NO_FPU (0xFFFFFFFDUL)
#define RTOS_PORT_EXC_RETURN_WITH_FPU (0xFFFFFFEDUL)
#endif

#endif

/* ============================== 移植层函数声明 ============================== */

/**
 * @brief 初始化任务栈，使其看起来像被中断打断的任务。
 * @param stack_top    栈顶指针(已对齐)。
 * @param stack_size   栈大小(字数)。
 * @param entry        任务入口函数。
 * @param arg          传递给任务的参数。
 * @return 初始化后的栈指针(指向应保存的最低地址)。
 *
 * @details ESP 使用各自的异常返回帧。Cortex-M 在栈中按以下布局(低地址 -> 高地址)构造伪现场:
 *            [R3 填充][EXC_RETURN][R4..R11][(S16..S31)][R0..R3|R12|LR|PC|xPSR]
 *            ^返回 sp                                          ^栈顶
 *          压栈顺序(高地址 -> 低地址，使用 *--sp):
 *            xPSR, PC(=entry), LR(=exit), R12, R3, R2, R1, R0(=arg),
 *            (S31..S16 若启用 FPU), R11..R4, EXC_RETURN, R3 填充。
 *          顺序必须与 PendSV 的 STMDB 保存顺序一致，保证首次切换
 *          出栈即从 entry 开始执行，并接收 arg 作为参数。
 */
rtos_stack_t *rtos_port_init_stack(rtos_stack_t *stack_top, uint32_t stack_size,
                                   rtos_task_func_t entry, void *arg);

/**
 * @brief 请求上下文切换。
 * @details Cortex-M 设置 ICSR.PENDSVSET。ESP 在线程恢复中断或 IRQ 结束时提交。
 */
void rtos_port_context_switch(void);

/**
 * @brief 从首个任务启动(不再返回)。
 * @details Cortex-M 主线触发 SVC，基线直接跳入任务。ESP 通过异常返回安装初始帧。
 */
void rtos_port_start_first_task(void) __attribute__((noreturn));

/**
 * @brief 端口内部准备时基和异常处理，调用者须已阻止中断进入。
 * @details 中断优先级由用户工程配置(见移植文档), 本函数不设置 PendSV/SysTick 优先级。
 * @note 保留的端口内部入口。非法 Tick 周期触发调试断言，且端口配置保持原值。
 *       应用使用 rtos_start() 取得配置错误码。
 */
void rtos_port_start_scheduler(void);

/**
 * @brief 推进一次内核时钟。由 Cortex-M 的 SysTick 或 ESP 的端口时基调用。
 */
void rtos_port_sys_tick_handler(void);

#if RTOS_PORT_ESP
/**
 * @brief 分派端口时基之外的一个 CPU 中断，应用可覆盖弱实现。
 * @param line CPU 中断号，板级回调必须清除中断源且不能开启中断嵌套。
 */
void rtos_esp_irq_handler(uint32_t line);
#else
/**
 * @brief PendSV 中断处理函数(由移植层汇编实现上下文切换)。
 */
void rtos_port_pend_sv_handler(void) __attribute__((naked));

/**
 * @brief SVC 中断处理函数(由移植层汇编实现首个任务启动)。
 * @details 主线端口加载首任务。基线端口不使用 SVC 启动，保留异常处理入口。
 *          由 rtos_port_start_first_task() 触发 SVC 进入。
 *
 *          必须在 Handler 模式下执行 BX LR 才能触发异常返回,
 *          Thread 模式下 BX 到 EXC_RETURN 魔数值会触发 HardFault。
 */
void rtos_port_svc_handler(void) __attribute__((naked));
#endif

/** @brief 关闭全局中断。 */
void rtos_port_disable_interrupts(void);

/** @brief 开启全局中断。 */
void rtos_port_enable_interrupts(void);

/**
 * @brief 原子化的临界区计数读取(用于断言 ISR 中不可调用阻塞 API)。
 */
uint32_t rtos_port_get_critical_nesting(void);

#ifdef __cplusplus
}
#endif

#endif /* RTOS_PORT_H_ */
