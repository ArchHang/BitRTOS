/**
 * @file review_fence.c
 * @brief 屏障完成应单调，回调内同步消费的屏障须推迟至收尾后才可见。
 */
#include <stdint.h>
#include <stdio.h>

#include "rtos.h"

void review_fence(void *arg);

static rtos_timer_t s_timer;
static uint32_t s_ticket;
static uint32_t s_inner;
static volatile rtos_status_t s_prior = RTOS_ERR_PARAM;
static volatile rtos_status_t s_submit = RTOS_ERR_PARAM;
static volatile rtos_status_t s_stop = RTOS_ERR_PARAM;
static volatile rtos_status_t s_during = RTOS_ERR_PARAM;

#if !RTOS_CONFIG_USE_TIMERS
static uint32_t s_fail_once = 1U;

rtos_status_t __real_rtos_task_create_static(rtos_tcb_t *task, rtos_stack_t *stack,
                                             uint32_t words, rtos_task_func_t entry,
                                             void *arg, rtos_prio_t priority, const char *name);
rtos_status_t __wrap_rtos_task_create_static(rtos_tcb_t *task, rtos_stack_t *stack,
                                             uint32_t words, rtos_task_func_t entry,
                                             void *arg, rtos_prio_t priority, const char *name);

rtos_status_t __wrap_rtos_task_create_static(rtos_tcb_t *task, rtos_stack_t *stack,
                                             uint32_t words, rtos_task_func_t entry,
                                             void *arg, rtos_prio_t priority, const char *name)
{
    if ((entry == rtos_timer_service_task) && (s_fail_once != 0U)) {
        s_fail_once = 0U;
        return RTOS_ERR_NO_MEM;
    }

    return __real_rtos_task_create_static(task, stack, words, entry, arg, priority, name);
}
#endif

static void fence_callback(void *arg)
{
    (void)arg;
    s_prior = rtos_timer_fence_poll(s_ticket);
    s_submit = rtos_timer_fence_submit(&s_inner);
    /* 同步 stop 消费已入队屏障，回调此时仍然借用栈与对象。 */
    s_stop = rtos_timer_stop(&s_timer);
    s_during = rtos_timer_fence_poll(s_inner);
}

void review_fence(void *arg)
{
    (void)arg;
    const rtos_status_t create = rtos_timer_create(&s_timer, "retire", fence_callback, NULL,
                                                   3U, RTOS_TIMER_PERIODIC);
#if !RTOS_CONFIG_USE_TIMERS
    const rtos_status_t failed = rtos_timer_init();
    const rtos_status_t rejected = rtos_timer_start(&s_timer);
    const rtos_status_t retry = rtos_timer_init();
    const int recovered = (failed == RTOS_ERR_NO_MEM) && (rejected == RTOS_ERR_SCHED) &&
                          (retry == RTOS_OK);

    (void)printf("INIT|%s|create=%d|command=%d|retry=%d\r\n", recovered ? "PASS" : "FAIL",
                 (int)failed, (int)rejected, (int)retry);
#endif
    const rtos_status_t post = rtos_timer_fence_submit(&s_ticket);

    rtos_task_delay(2U);
    const rtos_status_t before = rtos_timer_fence_poll(s_ticket);
    const rtos_status_t start = rtos_timer_start(&s_timer);

    rtos_task_delay(8U);
    const rtos_status_t after = rtos_timer_fence_poll(s_inner);
    const int ok = (create == RTOS_OK) && (post == RTOS_OK) && (before == RTOS_OK) &&
                   (start == RTOS_OK) && (s_prior == RTOS_OK) && (s_submit == RTOS_OK) &&
                   (s_stop == RTOS_OK) && (s_during == RTOS_ERR_BUSY) && (after == RTOS_OK);

    (void)printf("FENCE|%s|before=%d|prior=%d|during=%d|after=%d\r\n", ok ? "PASS" : "FAIL",
                 (int)before, (int)s_prior, (int)s_during, (int)after);
    (void)printf("FENCE|DONE\r\n");
}
