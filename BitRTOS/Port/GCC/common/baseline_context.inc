/**
 * @file    baseline_context.inc
 * @brief   GCC Cortex-M0/M0+/M23 单核、特权线程的上下文切换与启动。
 *
 * @details 由端口实现包含。软件帧从低地址起为填充、EXC_RETURN、R4..R11，
 *          共 40 字节，紧接 32 字节硬件基本帧。C 无法切换 PSP 或执行异常返回，
 *          裸函数只用基础汇编，避免编译器在 MSP 上生成未配对的出入栈代码。
 */
#if !defined(__ARM_ARCH_6M__) && !defined(__ARM_ARCH_8M_BASE__)
#error "The baseline context requires Armv6-M or Armv8-M Baseline"
#endif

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
