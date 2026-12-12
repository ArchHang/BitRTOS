/**
 * @file review_main.c
 * @brief 依次重放可抢占窗口，末尾才做可能遗留资源的旧版探针。
 */
#include "audit_regressions.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "rtos.h"
#if defined(RTOS_HIL_REVIEW_WITNESS)
#include "review_serial.h"
#endif

void review_tasks(void);
void review_ipc_prestart(void);
void review_ipc(void);
void review_usb(void);
void review_check(const char *name, bool passed);

static uint32_t s_checks;
static uint32_t s_failures;

/** @brief 控制线程串行记录判据，保留负对照中的每次失败。 */
void review_check(const char *name, bool passed)
{
    ++s_checks;
    if (!passed) {
        ++s_failures;
    }

#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_checks(s_checks, s_failures);
#endif
    (void)printf("REVIEW|%s|%s\r\n", passed ? "PASS" : "FAIL", name);
}

void audit_pre_start(void)
{
    review_ipc_prestart();
}

void audit_regressions_task(void *arg)
{
    (void)arg;
#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_stage(REVIEW_SERIAL_CONTROLLER);
#endif
    (void)printf("REVIEW|START|tcb=%u|node=%u|kernel=%u\r\n", (unsigned int)sizeof(rtos_tcb_t),
                 (unsigned int)sizeof(rtos_wait_node_t), (unsigned int)sizeof(rtos_kernel_t));
    review_ipc();
#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_stage(REVIEW_SERIAL_USB);
#endif
    review_usb();
#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_stage(REVIEW_SERIAL_TASKS);
#endif
    review_tasks();
#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_stage(REVIEW_SERIAL_FINISHING);
#endif
    (void)printf("REVIEW|DONE|checks=%lu|failures=%lu\r\n", (unsigned long)s_checks,
                 (unsigned long)s_failures);
#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_stage(REVIEW_SERIAL_DONE);
#endif

    for (;;) {
        rtos_task_delay(RTOS_WAIT_FOREVER);
    }
}
