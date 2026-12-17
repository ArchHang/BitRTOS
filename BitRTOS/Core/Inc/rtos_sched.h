/**
 * @file    rtos_sched.h
 * @brief   调度器与内核全局状态接口
 *
 * @details 实现基于优先级位图的抢占式调度器。内核维护:
 *            - 就绪位图: 每个优先级对应一位, 置位表示该优先级有就绪任务。
 *            - 就绪链表数组: 每个优先级一条双向链表, 同优先级任务 FIFO。
 *            - 延时链表: 按唤醒时刻排序, 每个 Tick 处理一次。
 *          优先级约定为"数值越小优先级越高", 恰好对应位图的低位, 因此
 *          "取最高优先级就绪任务"即取位图的最低置位位: `__builtin_ctz`
 *          (Cortex-M3/M4/M7 编译为 RBIT+CLZ 两条指令, O(1))。
 *
 *          切勿改用 `31 - __builtin_clz`: 那取的是最高置位位(=最低优先级)。
 */
#ifndef RTOS_SCHED_H_
#define RTOS_SCHED_H_

#include <stdint.h>
#include "rtos_config.h"
#include "rtos_types.h"
#include "rtos_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================== 调度器全局状态 ============================== */

/** @brief 调度器状态。 */
typedef enum {
    RTOS_SCHED_NOT_STARTED = 0, /**< 调度器未启动(内核初始化前)。 */
    RTOS_SCHED_RUNNING = 1, /**< 调度器运行中。 */
    RTOS_SCHED_SUSPENDED = 2, /**< 调度器被挂起(临界区内)。 */
    RTOS_SCHED_STOPPED = 3, /**< 调度器已停止。 */
} rtos_sched_state_t;

/**
 * @struct rtos_kernel_t
 * @brief  内核全局状态。整个内核只有一份实例(rtos_kernel)。
 */
typedef struct rtos_kernel {
    /* Frequently used together by SysTick, ready selection, and PendSV. */
    volatile rtos_sched_state_t sched_state; /**< 调度器状态。 */
    volatile rtos_tick_t tick_count; /**< 全局 Tick 计数。 */
    volatile uint32_t ready_bitmap; /**< 就绪位图(32 位)。 */
    rtos_tcb_t *delay_head; /**< 延时链表头。 */
    rtos_tcb_t *current_tcb; /**< 正在运行的任务。 */
    rtos_tcb_t *next_tcb; /**< 调度选出的下一任务。 */
    volatile uint32_t switch_count; /**< 上下文切换请求计数。 */
    rtos_tcb_t *idle_tcb; /**< 空闲任务(优先级最低)。 */

    rtos_tcb_t *ready_heads[RTOS_CONFIG_MAX_PRIORITIES]; /**< 各优先级就绪链表头。 */

    /* 统计 */
#if RTOS_CONFIG_GENERATE_RUN_TIME_STATS
    volatile uint32_t idle_run_count; /**< 空闲累计运行计数。 */
#endif

    uint32_t suspend_depth; /**< Balanced scheduler suspension nesting. */

#if RTOS_CONFIG_PERF_HOTPATH_STATS
    /* ---- 性能监视器字段(条件编译, 关闭时零开销) ---- */
    volatile uint32_t perf_last_switch_cycle; /**< 上次切换的周期计数。 */
    volatile uint32_t perf_pend_cycle; /**< PendSV 挂起时刻周期数。 */
    volatile uint32_t perf_switch_total; /**< 累计切换次数(独立于 switch_count)。 */
    volatile uint32_t perf_latency_max; /**< 最大调度延迟(周期数)。 */
    volatile uint32_t perf_latency_sum; /**< 调度延迟累计(周期数, 求平均用)。 */
    volatile uint32_t perf_latency_count; /**< 调度延迟采样数。 */
    volatile uint32_t perf_idle_cycles; /**< 空闲任务累计运行周期数。 */
    volatile uint32_t perf_total_cycles; /**< 全部任务累计运行周期数。 */
    /* 窗口基准(每次 get_system 查询时更新) */
    volatile uint32_t perf_window_switch_base; /**< 窗口起始切换计数。 */
    volatile uint32_t perf_window_cycle_base; /**< 窗口起始周期计数。 */
    volatile uint32_t perf_window_idle_base; /**< 窗口起始空闲周期数。 */
    volatile uint32_t perf_window_tick_base; /**< 窗口起始 tick 计数。 */
    volatile uint32_t perf_window_latency_sum; /**< 窗口起始延迟累计。 */
    volatile uint32_t perf_window_latency_cnt; /**< 窗口起始延迟采样数。 */
    /* 快照(供 ISR 安全的快速查询) */
    volatile uint32_t perf_cpu_usage_x100; /**< 上次窗口 CPU 使用率快照。 */
    volatile uint32_t perf_switch_rate; /**< 上次窗口切换频率快照。 */
    volatile uint32_t perf_latency_avg_us; /**< 上次窗口平均延迟(us)。 */
    volatile uint32_t perf_latency_max_us; /**< 上次窗口最大延迟(us)。 */
#endif
} rtos_kernel_t;

/** @brief 内核全局状态实例(定义于 rtos_sched.c)。 */
extern rtos_kernel_t rtos_kernel;

/* ============================== 调度器内部 API ============================== */

/**
 * @brief 初始化调度器(清空就绪表/延时表，建立空闲任务)。
 * @return RTOS_OK 或错误。
 */
rtos_status_t rtos_sched_init(void);

/**
 * @brief 启动调度器。
 * @details 在特权 Thread 的 MSP 上选择首任务、校验并配置 SysTick，由端口启动。
 *          成功后不再返回。启动失败时保留原调度状态和中断屏蔽。
 * @return RTOS_ERR_ISR、RTOS_ERR_ALREADY、RTOS_ERR_SCHED（缺少首任务）或
 *         RTOS_ERR_PARAM（时钟、优先级、FPU 或 MPU 配置无效）、RTOS_ERR_BUSY
 *         （启动上下文或 MPU 冲突）。
 */
rtos_status_t rtos_sched_start(void);

/**
 * @brief 调度器主逻辑: 从就绪表中选取最高优先级任务，必要时触发切换。
 * @details 必须在临界区内调用。若选出任务 != 当前任务，置 next_tcb 并请求 PendSV。
 */
void rtos_sched_schedule(void);

/**
 * @brief 将任务加入就绪表(指定优先级)。
 */
void rtos_sched_add_ready(rtos_tcb_t *tcb);

/**
 * @brief 将任务从就绪表移除。
 */
void rtos_sched_remove_ready(rtos_tcb_t *tcb);

/**
 * @brief 将任务挂入延时链表(按唤醒时刻排序)。
 * @param ticks 延时 Tick 数。
 */
void rtos_sched_block(rtos_tcb_t *tcb, rtos_tick_t ticks);

/**
 * @brief 将任务从延时链表移除并放入就绪表。
 */
void rtos_sched_unblock(rtos_tcb_t *tcb);

/**
 * @brief 仅将任务从延时链表移除(不放入就绪表, 不触发调度)。
 * @details 供任务删除等路径使用: 避免 unblock 将任务加入就绪表并在其优先级
 *          更高时触发调度, 使 next_tcb 指向即将被释放的 TCB(use-after-free)。
 */
void rtos_sched_remove_delayed(rtos_tcb_t *tcb);

/**
 * @brief Tick 中断处理: 推进 Tick 计数、唤醒到期任务、检查时间片。
 * @details 必须在临界区内调用。完成处理后若有就绪任务优先级高于当前，
 *          触发上下文切换。
 */
void rtos_sched_tick(void);

/**
 * @brief 挂起调度器: 停止 Tick 推进并暂停调度决策(中断仍照常响应)。
 *
 * @details 用途: 包住一段"不能被任务切换打断"的流程, 期间只做**非阻塞**工作。
 *
 * @warning **挂起期间禁止任何会阻塞的 API。** 挂起后 `rtos_sched_tick()` 直接返回,
 *          `tick_count` 不再推进、到期处理不再运行, 因此挂起期间被阻塞的任务
 *          无法靠超时恢复。
 *          为此内核加了一道守卫(`rtos_internal_block_permitted`), 挂起期间:
 *          - `rtos_task_delay` / `rtos_task_delay_until` —— 不阻塞, 立即返回(void 无法报错);
 *          - `rtos_task_notify_wait` / `rtos_sem_take` / `rtos_mutex_take` /
 *            `rtos_queue_send` / `rtos_queue_recv` —— 立即返回 **`RTOS_ERR_SCHED`**;
 *          - `rtos_event_wait` —— 立即返回 **0**(该接口返回位掩码, 无法报错误码)。
 *          非阻塞路径(如 `RTOS_NO_WAIT`、计数充足时的 `sem_take`)不受影响。
 *
 * @note  与 `RTOS_PORT_ENTER_CRITICAL()` 的分工: 临界区屏蔽的是中断, 挂起影响的是
 *        调度与 tick。需要"长时间不被打断"时应改用临界区, 而不是挂起调度器。
 */
void rtos_sched_suspend(void);

/**
 * @brief 恢复调度器(重新允许 Tick 推进与调度决策)。
 * @details 恢复时会调用一次 `rtos_sched_schedule()`, 以处理挂起期间积累的就绪态变化。
 */
void rtos_sched_resume(void);

/** @brief 获取自启动以来的 Tick 数。 */
rtos_tick_t rtos_sched_get_tick_count(void);


/**
 * @brief 从当前内核 Tick 建立一次等待预算。
 * @param timeout 有限时长 0..INT32_MAX 或 RTOS_WAIT_FOREVER，其他值按零预算处理。
 * @return 可在多个 *_until 调用间按值共享的截止时间。
 */
static inline rtos_deadline_t rtos_deadline_after(rtos_tick_t timeout)
{
    const rtos_tick_t budget = (timeout <= (rtos_tick_t)INT32_MAX || timeout == RTOS_WAIT_FOREVER)
                                   ? timeout : RTOS_NO_WAIT;
    const rtos_deadline_t deadline = {rtos_sched_get_tick_count(), budget};

    return deadline;
}

/**
 * @brief 将绝对 Tick 转为等待预算。只将前方半圈内的时刻视为未来。
 * @param tick 绝对时刻，0 和 UINT32_MAX 都是普通 Tick。
 * @return 当前、已过或正好相隔半圈时返回零预算。
 */
static inline rtos_deadline_t rtos_deadline_at(rtos_tick_t tick)
{
    const rtos_tick_t now = rtos_sched_get_tick_count();
    const rtos_tick_t distance = tick - now;
    const rtos_deadline_t deadline = {now, distance <= (rtos_tick_t)INT32_MAX
                                               ? distance : RTOS_NO_WAIT};

    return deadline;
}

/**
 * @brief 查询同一预算的剩余 Tick。调用者只能将结果用作即时观测。
 * @param deadline 由 after 或 at 建立的预算，有限预算须在起点后一整圈内使用。
 * @return 到期为零，永久等待为 RTOS_WAIT_FOREVER，其余为尚可等待的 Tick 数。
 */
static inline rtos_tick_t rtos_deadline_remaining(rtos_deadline_t deadline)
{
    if (deadline.budget == RTOS_WAIT_FOREVER) {
        return RTOS_WAIT_FOREVER;
    }

    const rtos_tick_t elapsed = rtos_sched_get_tick_count() - deadline.start;

    if (deadline.budget > (rtos_tick_t)INT32_MAX || elapsed >= deadline.budget) {
        return RTOS_NO_WAIT;
    }

    return deadline.budget - elapsed;
}
/** @brief 获取调度器状态。 */
rtos_sched_state_t rtos_sched_get_state(void);

/** @brief 顶层上下文切换入口(由 PendSV 调用)。 */
void rtos_sched_context_switch(void);

#ifdef __cplusplus
}
#endif

#endif /* RTOS_SCHED_H_ */
