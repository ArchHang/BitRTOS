/**
 * @file    mainline_context.inc
 * @brief   GCC Armv7-M、Armv7E-M 和 Armv8-M Mainline 的异常切换。
 *
 * @details 仅有硬件浮点的端口检查 EXC_RETURN.bit4 并保存 S16..S31。
 *          SVC 永不返回到调用者。C 无法表达 PSP 切换和异常返回语义。
 */
/* ===== PendSV 汇编入口参数 =====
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
#if PORT_HAS_FPU
        " tst  lr, #0x10                      \n" /* 检查 EXC_RETURN.bit4 */
        " it   eq                             \n" /* 若 bit4=0(扩展帧) */
        " vstmdbeq r0!, {s16-s31}             \n" /*   保存 S16-S31 */
#endif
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
#if PORT_HAS_FPU
        " tst  lr, #0x10                      \n" /* 检查新任务帧类型 */
        " it   eq                             \n" /* 扩展帧才恢复浮点寄存器 */
        " vldmiaeq r0!, {s16-s31}             \n" /* 恢复 S16-S31(若扩展帧) */
#endif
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
void rtos_port_svc_handler(void)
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
#if PORT_HAS_FPU
                   " tst lr, #0x10                \n"
                   " it eq                        \n"
                   " vldmiaeq r0!, {s16-s31}      \n" /* 恢复 S16-S31(若扩展帧) */
#endif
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
 *          竞态防护: 先设 BASEPRI 屏蔽 SysTick/PendSV(优先级 >= 5)，再
 *          cpsie i 开中断。SVC 的优先级高于阈值，不受 BASEPRI 影响，能
 *          立即响应。这样 cpsie→svc 之间即使 SysTick 到期也不会抢占 SVC，
 *          避免 PSP 未初始化时 PendSV 触发 HardFault。
 */
void rtos_port_start_first_task(void)
{
    __asm volatile(
#if PORT_HAS_FPU
        /* BSP 可能在启动前使用了浮点。此路径永不返回，丢弃其 FPCA，
         * 避免 SVC 入口在 MSP 上保留未完成的惰性扩展帧。 */
        " mrs r1, control              \n" /* 保留特权和栈选择。 */
        " bic r1, r1, #4              \n" /* 清除 CONTROL.FPCA。 */
        " msr control, r1              \n" /* 以基本帧进入 SVC。 */
        " isb                          \n" /* 同步 CONTROL。 */
#endif
        " msr basepri, %0              \n" /* 屏蔽 SysTick/PendSV, 不屏蔽 SVC */
        " cpsie i                      \n" /* 开中断, SVC(优先级0)立即响应 */
        " isb                          \n" /* [perf S-9] PRIMASK 写入仅需 isb 刷新
                                              * 取指流, dsb 徒增 ~10 周期(一次性
                                              * 路径, 纯卫生修正) */
        " svc 0                        \n" /* 触发 SVC,进入 Handler 模式 */
        " .ltorg                       \n" ::"r"(RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)
        : "r1", "memory");
    __builtin_unreachable(); /* SVC 触发后通过异常返回进入任务, 永不返回调用者 */
}
