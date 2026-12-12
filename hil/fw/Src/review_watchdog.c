/**
 * @file    review_watchdog.c
 * @brief   同一条业务链的进度、时基回绕、超时锁存及恢复回归。
 */
#include "rtos_watchdog.h"

extern void feature_check(const char *name, int passed);

/** @brief 以人工注入的单调时刻逐项核对边界。 */
void review_watchdog(void)
{
    rtos_watchdog_t worker = {0};
    rtos_watchdog_t monitor = {0};

    feature_check("wd_null",
                  (rtos_watchdog_init(NULL, 0U, 10U, 0U) == RTOS_ERR_NULL) &&
                  (rtos_watchdog_check(NULL, 0U) == RTOS_ERR_NULL) &&
                  (rtos_watchdog_progress(NULL, 1U, 1U) == RTOS_ERR_NULL));
    feature_check("wd_invalid",
                  (rtos_watchdog_check(&worker, 0U) == RTOS_ERR_PARAM) &&
                  (rtos_watchdog_init(&worker, 0U, 0U, 0U) == RTOS_ERR_PARAM) &&
                  (rtos_watchdog_init(&worker, 0U, UINT32_MAX, 0U) == RTOS_ERR_PARAM));
    feature_check("wd_init",
                  (rtos_watchdog_init(&worker, 100U, 10U, 5U) == RTOS_OK) &&
                  (rtos_watchdog_init(&monitor, 100U, 20U, 5U) == RTOS_OK));
    feature_check("wd_forward",
                  (rtos_watchdog_progress(&worker, 109U, 7U) == RTOS_OK) &&
                  (rtos_watchdog_check(&worker, 110U) == RTOS_OK));
    feature_check("wd_replay",
                  (rtos_watchdog_progress(&worker, 115U, 7U) == RTOS_ERR_ALREADY) &&
                  (rtos_watchdog_progress(&worker, 116U, 6U) == RTOS_ERR_PARAM) &&
                  (rtos_watchdog_progress(&worker, 114U, 8U) == RTOS_ERR_PARAM));
    feature_check("wd_exact",
                  (rtos_watchdog_check(&worker, 118U) == RTOS_OK) &&
                  (rtos_watchdog_progress(&worker, 119U, 8U) == RTOS_ERR_TIMEOUT));
    feature_check("wd_latched",
                  (rtos_watchdog_init(&worker, 119U, 0U, 8U) == RTOS_ERR_PARAM) &&
                  (rtos_watchdog_check(&worker, 119U) == RTOS_ERR_TIMEOUT) &&
                  (rtos_watchdog_progress(&worker, 120U, 9U) == RTOS_ERR_TIMEOUT));
    feature_check("wd_isolated",
                  (rtos_watchdog_check(&monitor, 119U) == RTOS_OK) &&
                  (rtos_watchdog_check(&monitor, 120U) == RTOS_ERR_TIMEOUT));
    feature_check("wd_recover",
                  (rtos_watchdog_init(&worker, UINT32_MAX - 2U, 5U, UINT32_MAX) == RTOS_OK) &&
                  (rtos_watchdog_progress(&worker, 0U, 0U) == RTOS_OK) &&
                  (rtos_watchdog_check(&worker, 4U) == RTOS_OK) &&
                  (rtos_watchdog_check(&worker, 5U) == RTOS_ERR_TIMEOUT));

    const uint32_t half_range = UINT32_C(0x80000000);

    feature_check("wd_half",
                  (rtos_watchdog_init(&worker, 0U, half_range, 0U) == RTOS_ERR_PARAM) &&
                  (rtos_watchdog_init(&worker, 0U, INT32_MAX, 0U) == RTOS_OK) &&
                  (rtos_watchdog_check(&worker, half_range) == RTOS_ERR_PARAM) &&
                  (rtos_watchdog_progress(&worker, 0U, half_range) == RTOS_ERR_PARAM) &&
                  (rtos_watchdog_progress(&worker, 0U, INT32_MAX) == RTOS_OK));
    feature_check("wd_long_gap",
                  (rtos_watchdog_check(&worker, INT32_MAX - 1U) == RTOS_OK) &&
                  (rtos_watchdog_check(&worker, UINT32_MAX - 2U) == RTOS_ERR_TIMEOUT));
}
