/**
 * @file    review_serial.h
 * @brief   F446 review 夹具专用的独立串口发送记录。
 */
#ifndef HIL_FW_INC_REVIEW_SERIAL_H_
#define HIL_FW_INC_REVIEW_SERIAL_H_

#if defined(RTOS_HIL_REVIEW_WITNESS)

#include <stdint.h>

/** @brief 调试探针可读取的阶段值。 */
typedef enum review_serial_phase {
    REVIEW_SERIAL_BOOT = 1,
    REVIEW_SERIAL_CONTROLLER = 2,
    REVIEW_SERIAL_OBSERVERS = 3,
    REVIEW_SERIAL_EXPIRY = 4,
    REVIEW_SERIAL_POOL = 5,
    REVIEW_SERIAL_USB = 6,
    REVIEW_SERIAL_TASKS = 7,
    REVIEW_SERIAL_FINISHING = 8,
    REVIEW_SERIAL_DONE = 9,
} review_serial_phase_t;

/** @brief 在 main 入口记录复位原因和前一轮摘要，初始化本轮记录。 */
void review_serial_boot(void);

/**
 * @brief 在控制线程发布当前阶段。阶段 9 表示完成行的打印调用已经返回。
 * @param [in] phase 当前业务阶段。
 */
void review_serial_stage(review_serial_phase_t phase);

/**
 * @brief 在打印每项结果之前镜像控制线程已完成的检查数量。
 * @param [in] checks 本轮检查总数。
 * @param [in] failures 本轮检查失败数。
 */
void review_serial_checks(uint32_t checks, uint32_t failures);

#endif /* RTOS_HIL_REVIEW_WITNESS */
#endif /* HIL_FW_INC_REVIEW_SERIAL_H_ */
