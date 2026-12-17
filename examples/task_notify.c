/**
 * @file task_notify.c
 * @brief Persistent static worker and legal-IRQ notification example.
 */
#include "ai_examples.h"

static rtos_tcb_t worker;
static rtos_task_handle_t worker_handle;
static _Alignas(8) rtos_stack_t worker_stack[256];
static volatile uint32_t latest_value;

static void worker_entry(void *argument)
{
    (void)argument;
    for (;;) {
        uint32_t value = 0U;
        rtos_status_t status = rtos_task_notify_wait(RTOS_WAIT_FOREVER, &value);
        if (status == RTOS_OK) {
            latest_value = value;
        } else {
            /* Do not consume a possibly changed error-path output as new work. */
            rtos_task_delay(1U);
        }
    }
}

rtos_status_t ai_example_prepare_worker(void)
{
    /* Once only. Keep TCB and stack alive while the task can execute.
     * The name is copied by create and only needs to be valid during that call. */
    return rtos_task_handle_create_static(&worker_handle, &worker, worker_stack, 256U,
                                          worker_entry, NULL, 10U, "ai-worker");
}

rtos_status_t ai_example_notify_from_irq(uint32_t value)
{
    /* Enable the source after creation and keep this copy immutable while the IRQ is active. */
    return rtos_task_handle_notify(worker_handle, value, RTOS_NOTIFY_VALUE);
}

rtos_status_t ai_example_forward_until(rtos_queue_t *input, rtos_queue_t *output,
                                       uint32_t *pending, rtos_bool_t *has_pending,
                                       rtos_deadline_t deadline)
{
    if (input == NULL || output == NULL || pending == NULL || has_pending == NULL) {
        return RTOS_ERR_NULL;
    }

    if (*has_pending == RTOS_FALSE) {
        const rtos_status_t status = rtos_queue_recv_until(input, pending, deadline);

        if (status != RTOS_OK) {
            return status;
        }

        *has_pending = RTOS_TRUE;
    }

    /* A timeout in the second stage must leave the received value available for retry. */
    const rtos_status_t status = rtos_queue_send_until(output, pending, deadline, RTOS_FALSE);

    if (status == RTOS_OK) {
        *has_pending = RTOS_FALSE;
    }

    return status;
}

rtos_status_t ai_example_request_exit(rtos_tcb_t *task)
{
    /* Independent protocol. The target dedicates notification bit 0 to shutdown.
     * Its owner serializes recreation and keeps the static storage throughout. */
    uint32_t task_id;
    rtos_status_t status = rtos_task_get_id(task, &task_id);

    if (status != RTOS_OK) {
        return status;
    }

    status = rtos_task_notify(task, 1U, RTOS_NOTIFY_BIT);
    if (status != RTOS_OK) {
        return status;
    }

    /* Bound the number of retries. Each delay gives the target time to exit. */
    for (uint32_t attempt = 0U; attempt < 10U; ++attempt) {
        status = rtos_task_check_exit(task, task_id);
        if (status != RTOS_ERR_BUSY) {
            return status;
        }

        rtos_task_delay(1U);
    }

    status = rtos_task_check_exit(task, task_id);

    return (status == RTOS_ERR_BUSY) ? RTOS_ERR_TIMEOUT : status;
}
