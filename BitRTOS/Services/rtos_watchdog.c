/**
 * @file    rtos_watchdog.c
 * @brief   无后台任务的业务进度监测与超时锁存。
 */
#include "rtos_watchdog.h"

#include "rtos_port.h"
#include "rtos_task.h"
#include "rtos_tick_internal.h"

#define WATCHDOG_EXPIRED_MASK UINT32_C(0x80000000)

/**
 * @brief 在本地临界区内接收采样，优先处理已锁存或本次到期的故障。
 * @param [in,out] watchdog 非空的监测对象。
 * @param [in]     now      本次单调时刻。
 * @return RTOS_OK、RTOS_ERR_TIMEOUT 或 RTOS_ERR_PARAM。
 */
static rtos_status_t watchdog_observe_locked(rtos_watchdog_t *watchdog, uint32_t now)
{
    const uint32_t timeout = watchdog->timeout_and_latch;

    if ((timeout & WATCHDOG_EXPIRED_MASK) != 0U) {
        return RTOS_ERR_TIMEOUT;
    }

    if ((timeout == 0U) ||
        (RTOS_INTERNAL_TICK_DISTANCE(now, watchdog->last_observation) >
         RTOS_INTERNAL_TICK_MAX_FINITE)) {
        return RTOS_ERR_PARAM;
    }

    /* 前次未超时，加上至多半圈减一的采样间隔，实际经过时间仍小于一整圈。 */
    watchdog->last_observation = now;
    if (RTOS_INTERNAL_TICK_DISTANCE(now, watchdog->last_progress) >= timeout) {
        watchdog->timeout_and_latch = timeout | WATCHDOG_EXPIRED_MASK;
        return RTOS_ERR_TIMEOUT;
    }

    return RTOS_OK;
}

rtos_status_t rtos_watchdog_init(rtos_watchdog_t *watchdog, uint32_t now,
                                 uint32_t timeout, uint32_t sequence)
{
    RTOS_ASSERT_ISR_OK();

    if (watchdog == NULL) {
        return RTOS_ERR_NULL;
    }

    if ((timeout == 0U) || (timeout > RTOS_INTERNAL_TICK_MAX_FINITE)) {
        return RTOS_ERR_PARAM;
    }

    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();

    watchdog->last_progress = now;
    watchdog->last_observation = now;
    watchdog->last_sequence = sequence;
    watchdog->timeout_and_latch = timeout;
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);

    return RTOS_OK;
}

rtos_status_t rtos_watchdog_progress(rtos_watchdog_t *watchdog, uint32_t now,
                                     uint32_t sequence)
{
    RTOS_ASSERT_ISR_OK();

    if (watchdog == NULL) {
        return RTOS_ERR_NULL;
    }

    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    rtos_status_t status = watchdog_observe_locked(watchdog, now);

    if (status == RTOS_OK) {
        /* 业务序号与时间使用相同的 32 位模减法，允许 UINT32_MAX 到 0 的连续推进。 */
        const uint32_t delta = RTOS_INTERNAL_TICK_DISTANCE(sequence, watchdog->last_sequence);

        if (delta == 0U) {
            status = RTOS_ERR_ALREADY;
        } else if (delta > RTOS_INTERNAL_TICK_MAX_FINITE) {
            status = RTOS_ERR_PARAM;
        } else {
            watchdog->last_progress = now;
            watchdog->last_sequence = sequence;
        }
    }

    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);

    return status;
}

rtos_status_t rtos_watchdog_check(rtos_watchdog_t *watchdog, uint32_t now)
{
    RTOS_ASSERT_ISR_OK();

    if (watchdog == NULL) {
        return RTOS_ERR_NULL;
    }

    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    const rtos_status_t status = watchdog_observe_locked(watchdog, now);

    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);

    return status;
}
