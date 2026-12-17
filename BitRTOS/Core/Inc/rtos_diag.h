/**
 * @file rtos_diag.h
 * @brief 可裁剪的临界区和分段业务延迟诊断。所有时间字段均为无符号原始计数。
 */
#ifndef RTOS_DIAG_H_
#define RTOS_DIAG_H_

#include <stdint.h>

#include "rtos_config.h"
#include "rtos_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#if RTOS_CONFIG_USE_DIAG

/** @brief 业务标记，按同一 flow 和 sequence 关联。起点和 IRQ 阶段可选。 */
typedef enum rtos_diag_stage {
    RTOS_DIAG_BEGIN = 1, /**< 发起请求，并非硬件中断断言时刻。 */
    RTOS_DIAG_IRQ,       /**< 进入允许调用内核的 ISR。 */
    RTOS_DIAG_PUBLISH,   /**< 投递完成，记录真实返回值。 */
    RTOS_DIAG_TAKE,      /**< 消费者取走本条消息。 */
    RTOS_DIAG_DONE       /**< 业务已提交或失败。 */
} rtos_diag_stage_t;

/** @brief 两个读数的区间一致性检查，不能代替外部校准。 */
typedef enum rtos_diag_clock_state {
    RTOS_DIAG_SHORT = 0,  /**< 不足较慢时基的 8 个单位，无法判定。 */
    RTOS_DIAG_COARSE,     /**< 只有 Tick，不能度量屏蔽期间的时间。 */
    RTOS_DIAG_MATCH,      /**< 本窗口的计数增量与 Tick 相符。 */
    RTOS_DIAG_STALLED,    /**< 观察到另一时基前进，本时基没有进展。 */
    RTOS_DIAG_DRIFT,      /**< 差值超出容差，可能受停钟、丢 Tick 或配置影响。 */
    RTOS_DIAG_RANGE,      /**< 超出可解释窗口。 */
    RTOS_DIAG_CHANGED     /**< 频率声明或计数器使能状态变化。 */
} rtos_diag_clock_state_t;

/** @brief saved_mask 的解释方式。MIE 使用反值，1 表示已屏蔽。 */
typedef enum rtos_diag_mask {
    RTOS_DIAG_PRIMASK = 0,
    RTOS_DIAG_BASEPRI,
    RTOS_DIAG_MIE,
    RTOS_DIAG_INTLEVEL
} rtos_diag_mask_t;

/** @brief IRQ 非零时 task_id 为被打断的任务，ESP 仅区分线程和 ISR。 */
typedef struct rtos_diag_actor {
    uint32_t task_id;
    uint16_t epoch;
    uint16_t irq;
} rtos_diag_actor_t;

/** @brief 固定大小的业务记录。不保存业务指针。 */
typedef struct rtos_diag_event {
    uint32_t stamp;
    rtos_tick_t tick;
    uint32_t sequence;
    rtos_diag_actor_t actor;
    uint16_t flow;
    uint8_t stage;
    int8_t status;
} rtos_diag_event_t;

/** @brief 最长一次外层区间及本类累计统计。Tick 模式只有 count 和 pre_masked。 */
typedef struct rtos_diag_critical {
    uint32_t count;
    uint32_t over_limit;
    uint32_t pre_masked;
    uint32_t maximum;
    uint32_t start;
    const char *file;
    uint32_t line;
    uint32_t saved_mask;
    uint32_t primask; /**< 仅 BASEPRI 模式单独记录进入时的 PRIMASK。 */
    uint32_t depth;
    rtos_diag_actor_t actor;
} rtos_diag_critical_t;

/** @brief 业务环中仍可读取的编号为 overwritten + 1 至 total，编号从 1 开始。 */
typedef struct rtos_diag_report {
    uint32_t session;
    uint32_t source;
    rtos_diag_mask_t mask_kind;
    uint32_t frequency_hz;
    uint32_t tick_hz;
    uint32_t start;
    uint32_t end;
    rtos_tick_t start_tick;
    rtos_tick_t end_tick;
    uint32_t limit;
    uint32_t total;
    uint32_t overwritten;
    uint32_t rejected; /**< 记录编号耗尽后的丢弃数，饱和计数。 */
    rtos_bool_t running;
    rtos_diag_clock_state_t clock_state;
    rtos_diag_critical_t global;
    rtos_diag_critical_t local;
} rtos_diag_report_t;

/**
 * @brief 开启新窗口，成功后上一窗口失效。须在调度启动后的任务中调用。
 * @param limit 单次临界区原始计数上限，零关闭超限计数。Tick 模式只允许零。
 * @return RTOS_OK，或 ISR、上下文、参数、已运行、编号耗尽等错误。
 */
rtos_status_t rtos_diag_start(uint32_t limit);

/** @brief 任务冻结当前窗口，停止接收业务记录。未启动时返回 RTOS_ERR_SCHED。 */
rtos_status_t rtos_diag_stop(void);

/**
 * @brief 在任务或合法 ISR 记一个业务边界，同一窗口内每次请求使用唯一的二元组。
 * @param flow 非零业务编号。
 * @param sequence 请求编号，允许零。
 * @param stage 记录阶段，IRQ 阶段仅用于中断。
 * @param status 该阶段的 BitRTOS 返回码。
 * @return RTOS_OK，或参数非法、窗口关闭、记录编号耗尽。
 */
rtos_status_t rtos_diag_mark(uint16_t flow, uint32_t sequence, rtos_diag_stage_t stage,
                             rtos_status_t status);

/** @brief 任务复制运行或冻结中的报告，不消耗数据。失败保持输出不变。 */
rtos_status_t rtos_diag_snapshot(rtos_diag_report_t *report);

/** @brief 任务按窗口和编号复制一条记录。换窗返回 DELETED，覆盖返回 OVERFLOW。 */
rtos_status_t rtos_diag_read(uint32_t session, uint32_t index, rtos_diag_event_t *event);

#if RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_BSP
/** @brief 板级实现。独立递增的 32 位计数，必须无锁、无副作用且在屏蔽中断时可读。 */
uint32_t rtos_diag_counter(void);
#endif

#endif /* RTOS_CONFIG_USE_DIAG */

#ifdef __cplusplus
}
#endif

#endif /* RTOS_DIAG_H_ */
