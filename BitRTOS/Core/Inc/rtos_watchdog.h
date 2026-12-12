/**
 * @file    rtos_watchdog.h
 * @brief   由业务完成序号驱动的进度看门狗。
 *
 * @details 每个对象监测一条独立业务链。应用提供同一时基的 32 位单调读数，
 *          相邻有效采样间隔不得超过 INT32_MAX。调用可以来自任务或合法系统调用
 *          中断。服务不依赖软件定时器，不创建任务，也不会自动复位或喂硬件看门狗。
 */
#ifndef RTOS_WATCHDOG_H_
#define RTOS_WATCHDOG_H_

#include "rtos_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 调用方持有的持久存储。初始化后只能经 API 访问。 */
typedef struct rtos_watchdog {
    uint32_t last_progress;     /**< 最近一次接受进度的时刻。 */
    uint32_t last_observation;  /**< 最近一次有效采样时刻，防止倒序写入。 */
    uint32_t last_sequence;     /**< 已完成业务的序号。 */
    uint32_t timeout_and_latch; /**< 低 31 位为时限，最高位为超时锁存。 */
} rtos_watchdog_t;

/**
 * @brief   初始化监测或在业务恢复后显式重新设定基线，清除锁存。
 * @param [out] watchdog 调用方存储，须持续有效至最后一次访问结束。
 * @param [in]  now      当前单调时刻。
 * @param [in]  timeout  允许的无进度时间，单位与 now 相同，范围 1 到 INT32_MAX。
 * @param [in]  sequence 当前已完成的业务序号。
 * @return RTOS_OK、RTOS_ERR_NULL 或 RTOS_ERR_PARAM。非法时限不改变原对象。
 * @note 重新设定基线前须停止旧生产者和观察者，防止旧报告进入新周期。
 */
rtos_status_t rtos_watchdog_init(rtos_watchdog_t *watchdog, uint32_t now,
                                 uint32_t timeout, uint32_t sequence);

/**
 * @brief   检查是否已到期，仅在未到期且业务序号前进时刷新时限。
 * @param [in,out] watchdog 已初始化的监测对象。
 * @param [in]     now      当前单调时刻。
 * @param [in]     sequence 本次已完成的业务序号，模 2^32 增量为 1 到 INT32_MAX。
 * @return RTOS_OK 表示接受。RTOS_ERR_ALREADY 表示重复，RTOS_ERR_PARAM 表示倒序、
 *         半圈歧义或零时限，RTOS_ERR_NULL 表示空指针，RTOS_ERR_TIMEOUT 表示已锁存。
 * @note 迟到的进度无法清除超时。重复或过旧的序号不会推迟截止时间。
 */
rtos_status_t rtos_watchdog_progress(rtos_watchdog_t *watchdog, uint32_t now,
                                     uint32_t sequence);

/**
 * @brief   采样业务状态，达到时限时锁存超时，不刷新业务进度。
 * @param [in,out] watchdog 已初始化的监测对象。
 * @param [in]     now      当前单调时刻。
 * @return RTOS_OK 表示未到期，RTOS_ERR_TIMEOUT 表示已锁存，RTOS_ERR_NULL 表示空指针，
 *         RTOS_ERR_PARAM 表示时刻倒序、半圈歧义或零时限。
 */
rtos_status_t rtos_watchdog_check(rtos_watchdog_t *watchdog, uint32_t now);

#ifdef __cplusplus
}
#endif

#endif /* RTOS_WATCHDOG_H_ */
