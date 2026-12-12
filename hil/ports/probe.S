/* F446 smoke image. Keep the original exception return value in LR by routing
 * SVC/PendSV directly through vectors. No IRQ source except SysTick is enabled. */
.syntax unified
.thumb
.section .vectors, "a", %progbits
.word probe_msp, port_probe_reset
.rept 9
.word port_probe_fault
.endr
.word rtos_port_svc_handler
.word port_probe_fault, port_probe_fault
.word rtos_port_pend_sv_handler, rtos_port_sys_tick_handler

.text
.thumb_func
.global port_probe_reset
port_probe_reset:
    ldr r0, =probe_load       /* Copy initialized data before calling C. */
    ldr r1, =probe_data
    ldr r2, =probe_data_end
1:
    cmp r1, r2
    bhs 2f
    ldmia r0!, {r3}
    stmia r1!, {r3}
    b 1b
2:
    movs r3, #0               /* Clear BSS, excluding the probe result. */
    ldr r1, =probe_bss
    ldr r2, =probe_bss_end
3:
    cmp r1, r2
    bhs 4f
    stmia r1!, {r3}
    b 3b
4:
#if defined(__ARM_FP) && (__ARM_FP != 0)
    ldr r1, =0xe000ed88       /* Allow CP10/CP11 before entering hard-float C. */
    ldr r2, [r1]
    ldr r3, =0x00f00000
    orrs r2, r3
    str r2, [r1]
    dsb
    isb
#endif
    bl port_probe_run
    b .                       /* Never fall through on unexpected return. */

.thumb_func
.global port_probe_registers
/* r0 = operation, r1 = task-specific pattern. Return 0 only if all preserved
 * registers survive the blocking call. Both independent task stacks keep the
 * expected word in memory so a damaged callee-saved register cannot hide it. */
port_probe_registers:
    push {r4-r7, lr}
    mov r4, r8                /* Thumb-1 PUSH only encodes low registers. */
    mov r5, r9
    mov r6, r10
    mov r7, r11
    push {r3-r7}              /* r3 is padding for 8-byte alignment. */
#if defined(__ARM_FP) && (__ARM_FP != 0)
    vpush {s16-s31}
    vmov s16, r1
    vmov s31, r1
#endif
    push {r0, r1}
    mov r4, r1
    mov r5, r1
    mov r6, r1
    mov r7, r1
    mov r8, r1
    mov r9, r1
    mov r10, r1
    mov r11, r1
    blx r0                    /* The peer runs with a different pattern. */
    pop {r1, r2}              /* r2 = expected word. */
    movs r0, #1
    .irp reg, r4,r5,r6,r7,r8,r9,r10,r11
    cmp \reg, r2
    bne 5f
    .endr
#if defined(__ARM_FP) && (__ARM_FP != 0)
    vmov r1, s16
    cmp r1, r2
    bne 5f
    vmov r1, s31
    cmp r1, r2
    bne 5f
#endif
    movs r0, #0
5:
#if defined(__ARM_FP) && (__ARM_FP != 0)
    vpop {s16-s31}
#endif
    pop {r3-r7}
    mov r8, r4
    mov r9, r5
    mov r10, r6
    mov r11, r7
    pop {r4-r7, pc}

.section .note.GNU-stack,"",%progbits
