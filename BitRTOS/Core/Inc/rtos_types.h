/**
 * @file    rtos_types.h
 * @brief   RTOS 公共类型定义
 *
 * @details 集中定义内核各模块共用的基础类型、状态码与等待节点结构。
 *          完整任务控制块(TCB)由 rtos_task.h 定义，此处仅提供前向声明。
 *          这些类型是任务管理、调度器、通信机制的共同语言，单独抽出以避免
 *          头文件间的循环依赖。
 */
#ifndef RTOS_TYPES_H_
#define RTOS_TYPES_H_

#include <stdint.h>
#include <stddef.h>
#include "rtos_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================== 基础类型别名 ============================== */

/** @brief 布尔类型。 */
typedef uint8_t rtos_bool_t;

/** @brief 任务优先级类型。0 为最高优先级。 */
typedef uint32_t rtos_prio_t;

/** @brief Tick 计数类型，32 位可支持约 49 天(1kHz)。 */
typedef uint32_t rtos_tick_t;


/**
 * @brief 同一次操作共享的 Tick 预算，按值传递。只通过 rtos_deadline_after/at 构造。
 * @note 起点与时长分开存储，绝对 Tick 为 UINT32_MAX 时仍可表示有限截止时间。
 */
typedef struct rtos_deadline {
    rtos_tick_t start;
    rtos_tick_t budget;
} rtos_deadline_t;
/** @brief 任务入口函数指针类型。 */
typedef void (*rtos_task_func_t)(void *arg);

/** @brief 软件定时器回调函数类型。 */
typedef void (*rtos_timer_cb_t)(void *arg);

/** @brief 通用回调钩子类型。 */
typedef void (*rtos_hook_t)(void);

#ifndef RTOS_TRUE
#define RTOS_TRUE ((rtos_bool_t)1)
#endif
#ifndef RTOS_FALSE
#define RTOS_FALSE ((rtos_bool_t)0)
#endif

/* ============================== 错误状态码 ============================== */

/**
 * @brief 内核 API 返回状态码。
 * @note  遵循 0 表示成功、负值表示错误的惯例。
 */
typedef enum {
    RTOS_OK = 0, /**< 操作成功。 */
    RTOS_ERR_PARAM = -1, /**< 参数非法。 */
    RTOS_ERR_NO_MEM = -2, /**< 内存不足(任务池/队列池已满)。 */
    RTOS_ERR_TIMEOUT = -3, /**< 等待超时。 */
    RTOS_ERR_ISR = -4, /**< 在中断中调用了不允许的 API。 */
    RTOS_ERR_ALREADY = -5, /**< 已处于目标状态(如调度器已启动)。 */
    RTOS_ERR_NULL = -6, /**< 空指针。 */
    RTOS_ERR_OVERFLOW = -7, /**< 溢出(队列满/信号量计数超限)。 */
    RTOS_ERR_DELETED = -8, /**< 对象已被删除。 */
    RTOS_ERR_SCHED = -9, /**< 调度器状态错误。 */
    RTOS_ERR_BUSY = -10, /**< 操作尚未结束，资源暂不可回收。 */
} rtos_status_t;

/** @brief 等待方式: 是否阻塞及超时长度。 */
#define RTOS_NO_WAIT ((rtos_tick_t)0U) /**< 不阻塞，立即返回。 */
#define RTOS_WAIT_FOREVER ((rtos_tick_t)0xFFFFFFFFU) /**< 永久等待。 */

/* ============================== 任务状态 ============================== */

/**
 * @brief 任务运行状态。
 * @details 状态机:
 *            创建 -> READY -> RUNNING -> (BLOCKED/TIMEOUT) -> READY
 *            任何状态 -> DELETED
 */
typedef enum {
    RTOS_TASK_READY = 0, /**< 就绪: 等待调度器选中运行。 */
    RTOS_TASK_RUNNING = 1, /**< 运行: 当前占用 CPU(仅一个任务)。 */
    RTOS_TASK_BLOCKED = 2, /**< 阻塞: 等待信号量/队列/事件。 */
    RTOS_TASK_SUSPENDED = 3, /**< 挂起: 被显式挂起，不参与调度。 */
    RTOS_TASK_DELAYED = 4, /**< 延时: 等待指定 Tick 数。 */
    RTOS_TASK_DELETED = 5, /**< 已删除: TCB 可回收。 */
    RTOS_TASK_INITIALIZING = 6, /**< 内部构造保留态: 尚不可由公开 API 操作。 */
} rtos_task_state_t;

/** @brief 任务通知类型，用于轻量级任务间同步。 */
typedef enum {
    RTOS_NOTIFY_NONE = 0,
    RTOS_NOTIFY_VALUE = 1, /**< 通知一个 32 位值。 */
    RTOS_NOTIFY_BIT = 2, /**< 通知一组位(事件)。 */
    RTOS_NOTIFY_INCREMENT = 3, /**< 计数加一。 */
} rtos_notify_type_t;

/* ============================== 前向声明 ============================== */

/** @brief 任务控制块(TCB)。完整定义见 rtos_task.h。 */
typedef struct rtos_tcb rtos_tcb_t;

/** @brief 信号量。完整定义见 rtos_sem.h。 */
typedef struct rtos_sem rtos_sem_t;

/** @brief 互斥锁。完整定义见 rtos_mutex.h。 */
typedef struct rtos_mutex rtos_mutex_t;

/** @brief 消息队列。完整定义见 rtos_queue.h。 */
typedef struct rtos_queue rtos_queue_t;

/** @brief 事件标志组。完整定义见 rtos_event.h。 */
typedef struct rtos_event rtos_event_t;

/** @brief 软件定时器。完整定义见 rtos_timer.h。 */
typedef struct rtos_timer rtos_timer_t;

/* ============================== 阻塞节点 ============================== */

/** @brief 对象等待类别。NONE 表示没有活动等待。 */
enum {
    RTOS_WAIT_NONE = 0U,
    RTOS_WAIT_SEM,
    RTOS_WAIT_MUTEX,
    RTOS_WAIT_QUEUE_SEND,
    RTOS_WAIT_QUEUE_RECV,
    RTOS_WAIT_EVENT,
    RTOS_WAIT_NOTIFY,
};

/** @brief 同一任务同时只能发起一种等待，队列借用和事件快照共享存储。 */
typedef union rtos_wait_payload {
    struct {
        void *buffer; /**< 阻塞期间借用的发送或接收缓冲。 */
        uint32_t size; /**< 登记时的消息长度，直传前复核。 */
    } queue;
    struct {
        uint32_t mask; /**< 等待位集合。 */
        uint32_t snapshot; /**< 清位前或超时摘链前的完整事件值。 */
    } event;
} rtos_wait_payload_t;

/**
 * @brief TCB 内嵌的侵入式等待节点。真实截止时刻始终存放在 TCB 中。
 * @note 仅在对应等待路径中访问 payload。事件快照保留到等待调用返回。
 *       优先级范围为 0 至 31，重排时用旧快照维护同级 FIFO 与信号量位图。
 */
typedef struct rtos_wait_node {
    rtos_tcb_t *tcb; /**< 等待的任务。 */
    void *wait_obj; /**< 等待对象。 */
    struct rtos_wait_node *next; /**< 同一对象上的后继。 */
    struct rtos_wait_node *prev; /**< 同一对象上的前驱。 */
    struct rtos_wait_node **list_head; /**< 所属等待链，通知等待不入链。 */
    rtos_wait_payload_t payload; /**< 按类别解释的等待参数。 */
    uint8_t queued_priority; /**< 入链或最近重排时的优先级。 */
    uint8_t kind; /**< RTOS_WAIT_* 类别。 */
    uint8_t flags; /**< 队首插入标志或压缩的事件等待模式。 */
    rtos_bool_t timed_out; /**< 本轮是否因超时退出。 */
} rtos_wait_node_t;

#ifdef __cplusplus
}
#endif

#endif /* RTOS_TYPES_H_ */
