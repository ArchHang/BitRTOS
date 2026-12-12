/**
 * @file timer.c
 * @brief Persistent timer storage and asynchronous command completion semantics.
 */
#include "ai_examples.h"

static rtos_timer_t sample_timer;
static volatile uint32_t callback_count;

static void timer_callback(void *argument)
{
    volatile uint32_t *count = (volatile uint32_t *)argument;
    if (count != NULL) {
        /* The service task is the sole writer; no blocking work is done here. */
        (*count)++;
    }
}

rtos_status_t ai_example_prepare_timer(void)
{
    /* rtos_init auto-initializes timers only when USE_TIMERS is enabled.
     * Otherwise the caller must explicitly initialize the timer subsystem. */
    return rtos_timer_create(&sample_timer, "ai-timer", timer_callback,
        (void *)&callback_count, 100U, RTOS_TIMER_PERIODIC);
}

rtos_status_t ai_example_start_timer(void)
{
    return rtos_timer_start(&sample_timer);
}

rtos_status_t ai_example_timer_first_frame(rtos_tick_t deadline)
{
    return rtos_timer_start_at(&sample_timer, deadline);
}

rtos_status_t ai_example_timer_retire(bool *delete_sent, uint32_t *ticket)
{
    /* The owner already stopped and joined every command producer. */
    if ((delete_sent == NULL) || (ticket == NULL)) {
        return RTOS_ERR_PARAM;
    }

    if (!*delete_sent) {
        const rtos_status_t status = rtos_timer_delete(&sample_timer);

        if (status != RTOS_OK) {
            return status;
        }

        *delete_sent = true;
    }

    /* If only submission failed, retry the fence, never release on this path. */
    return rtos_timer_fence_submit(ticket);
}

rtos_status_t ai_example_timer_poll(uint32_t ticket)
{
    return rtos_timer_fence_poll(ticket);
}

rtos_status_t ai_example_stop_timer(void)
{
    return rtos_timer_stop(&sample_timer);
}

rtos_status_t ai_example_request_timer_delete(void)
{
    /* Both callback argument and timer object remain alive after this returns. */
    return rtos_timer_delete(&sample_timer);
}

rtos_status_t ai_example_watchdog_sample(rtos_watchdog_t *watchdog, uint32_t now,
                                         uint32_t completed, bool initialize)
{
    if (initialize) {
        return rtos_watchdog_init(watchdog, now, 50U, completed);
    }

    /* The worker increments completed after the full transaction commits. */
    const rtos_status_t status = rtos_watchdog_progress(watchdog, now, completed);

    if (status == RTOS_ERR_ALREADY) {
        /* A duplicate sample is acceptable until the deadline. */
        return rtos_watchdog_check(watchdog, now);
    }

    return status;
}
