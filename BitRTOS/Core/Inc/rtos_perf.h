/**
 * @file rtos_perf.h
 * @brief 任务、栈和系统性能快照。完整查询要求任务上下文，快速查询可从 ISR 读取。
 * @details 监视器与热路径计时分别裁剪。运行周期来自 DWT 或 Tick，32 位差值
 *          只适用于短于一圈的窗口。切换延迟从最后一次请求计到调度提交。
 */
#ifndef RTOS_PERF_H_
#define RTOS_PERF_H_

#include <stdint.h>

#include "rtos_config.h"
#include "rtos_mem.h"
#include "rtos_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================== 公共数据结构 ============================== */

/** @brief 本窗口的 CPU 百分比可用，未置位时 CPU 字段的零值仅为占位。 */
#define RTOS_PERF_VALID_CPU (UINT32_C(1) << 0U)
/** @brief 该任务记录含栈使用量估计值；基础快照不扫描栈。 */
#define RTOS_PERF_VALID_STACK (UINT32_C(1) << 1U)
/** @brief 当前没有因性能登记表容量不足而遗漏的任务。 */
#define RTOS_PERF_COMPLETE_TASKS (UINT32_C(1) << 2U)

/**
 * @brief 系统级性能快照。
 * @details 所有 *_x100 字段为定点百分比, 范围 0~10000 表示 0.00%~100.00%。
 *          所有 *_us 字段单位为微秒。所有 *_x100 可用 /100 得到整数百分比。
 */
typedef struct {
    uint32_t cpu_usage_x100; /**< CPU 使用率, 0~10000。 */
    uint32_t idle_usage_x100; /**< 有效时为 10000 - cpu_usage，无效时为 0。 */
    uint32_t uptime_ticks; /**< 自启动以来的 Tick 数。 */
    uint32_t uptime_ms; /**< 自启动以来的毫秒数(= ticks * 1000 / TICK_RATE)。 */
    uint32_t total_switches; /**< 累计上下文切换次数(自启动)。 */
    uint32_t switch_rate; /**< 切换频率(次/秒, 基于上次查询窗口)。 */
    uint32_t sched_latency_avg_us; /**< 平均调度延迟(微秒)。 */
    uint32_t sched_latency_max_us; /**< 最大调度延迟(微秒)。 */
    uint32_t sched_latency_count; /**< 调度延迟采样数(= 窗口内切换数)。 */
    uint32_t task_count; /**< 已注册任务数。 */
    uint32_t tick_rate_hz; /**< 配置的 Tick 频率。 */
    uint32_t cpu_freq_hz; /**< CPU 主频(SystemCoreClock 快照)。 */
    uint32_t valid_flags; /**< RTOS_PERF_VALID_CPU 和 RTOS_PERF_COMPLETE_TASKS。 */
} rtos_perf_system_t;

/**
 * @brief 单任务性能统计。
 * @details run_time_us 由 32 位累计计数换算，计数回绕会使其重新起算。
 *          完整快照按栈水印估算用量，关闭水印时使用最近保存的 SP。
 *          MPU 栈保护启用时，保护区和底部对齐空隙计入占用。
 */
typedef struct {
    uint32_t task_id; /**< 任务 ID。 */
    char name[RTOS_CONFIG_MAX_TASK_NAME_LEN]; /**< 任务名。 */
    rtos_prio_t priority; /**< 当前优先级。 */
    rtos_task_state_t state; /**< 当前状态。 */
    uint32_t cpu_usage_x100; /**< 该任务 CPU 占用率, 0~10000(窗口内)。 */
    uint32_t run_cycles; /**< 累计运行周期数(DWT 模式)或 Tick 数(回退)。 */
    uint32_t run_time_us; /**< 累计运行时间(微秒)。 */
    uint32_t switch_count; /**< 被调度次数(累计)。 */
    uint32_t stack_total_bytes; /**< 栈总容量(字节)。 */
    uint32_t stack_used_bytes; /**< 估计的已用字节数，含不可用的保护空间。 */
    uint32_t stack_free_bytes; /**< 栈剩余(字节)。 */
    uint32_t valid_flags; /**< RTOS_PERF_VALID_CPU 和 RTOS_PERF_VALID_STACK。 */
} rtos_perf_task_t;

/**
 * @brief 内存使用统计。
 * @details 包含任务对象池使用情况与用户注册的内存池聚合统计。
 */
typedef struct {
    uint32_t task_pool_capacity; /**< 兼容字段，返回登记表配置基数，不是任务创建上限。 */
    uint32_t task_pool_used; /**< 任务池已用(已注册任务数)。 */
    uint32_t pool_total_bytes; /**< 已注册内存池总容量(字节)。 */
    uint32_t pool_used_bytes; /**< 已注册内存池已用(字节)。 */
    uint32_t pool_free_bytes; /**< 已注册内存池空闲(字节)。 */
    uint32_t pool_usage_x100; /**< 内存池使用率, 0~10000。 */
    uint32_t registered_pools; /**< 已注册内存池数。 */
} rtos_perf_memory_t;

/* ============================== 公共 API ============================== */

/**
 * @brief 初始化性能监视器。
 * @details 在 rtos_init() 中自动调用, 用户无需手动调用。使能 DWT, 清零计数器。
 *          仅供启动阶段调用, 不允许与运行中的查询或内核钩子并发。
 * @return RTOS_OK 或错误码。
 */
rtos_status_t rtos_perf_init(void);

/**
 * @brief 开始新的测量窗口，关闭热统计后不更新窗口。
 * @details 不清除累计值(run_cycles/switch_count), 只重置窗口基准。
 *          累计值在任务创建时从 0 开始, 贯穿任务生命周期。
 *          启用热路径统计时，在当前采样时刻分割尚未结束的运行片段。
 * @note  可在任务上下文调用。
 */
void rtos_perf_reset(void);

/**
 * @brief 获取系统级性能快照。
 * @param stats 输出统计结构(不可为 NULL, 由调用方分配)。
 * @return RTOS_OK / RTOS_ERR_NULL。
 * @note  仅可在任务上下文调用(内部临界区)。
 *        调用本函数会推进测量窗口(本次查询成为下次窗口基准)。
 *        热统计关闭、窗口为空或 Tick 推算 DWT 可能绕满一圈时 CPU/空闲率无效。
 *        需保持主频、时基稳定且 Tick 连续，不能靠本检查识别停表或多圈 Tick。
 */
rtos_status_t rtos_perf_get_system(rtos_perf_system_t *stats);

/**
 * @brief 获取内存使用统计。
 * @param stats 输出统计结构(不可为 NULL)。
 * @return RTOS_OK / RTOS_ERR_NULL。
 */
rtos_status_t rtos_perf_get_memory(rtos_perf_memory_t *stats);

/**
 * @brief 获取单个任务的性能统计。
 * @param tcb   已发布的存活任务 TCB(NULL 表示当前任务)。
 * @param stats 输出统计结构(不可为 NULL)。
 * @return RTOS_OK / RTOS_ERR_NULL / RTOS_ERR_PARAM。
 * @note  在内部临界区校验任务登记并读取快照。无当前任务、未登记或仍在构造
 *        时返回 RTOS_ERR_PARAM，输出保持原值。TCB 地址复用无法区分旧、新句柄。
 *        保存栈指针越界或未按栈字对齐时，按栈已用尽上报。
 *        启用热路径统计时，统计包含当前任务截至查询时刻的运行片段。
 *        性能登记表外的存活任务仍返回身份、累计计数和栈，窗口 CPU 无效。
 */
rtos_status_t rtos_perf_get_task(rtos_tcb_t *tcb, rtos_perf_task_t *stats);

/**
 * @brief 按字数预算分段估算已登记任务的剩余栈空间，仅限任务上下文。
 * @param [in] index 基础快照的行号，登记表换位时需重新采样。
 * @param [in] task_id 同一行的任务编号，不跨复位或编号整圈复用。
 * @param [in] budget_words 单次最多检查的 32 位填充字数，必须大于零。
 * @param [in,out] cursor_words 初值为零。仅 BUSY 时将更新值原样传回，成功时清零。
 * @param [out] free_bytes 仅成功时写回扣除保护区的剩余字节，不得与游标重叠。
 * @return OK 表示扫描完成，ERR_BUSY 表示未完成，ERR_DELETED 表示登记已变化，
 *         ERR_ISR、ERR_NULL、ERR_PARAM 分别表示上下文、空指针或参数错误。
 * @note 每段独立采样，任务随后可能使用已检查区域。需要一致快照时用完整查询。
 */
rtos_status_t rtos_perf_scan_stack(uint32_t index, uint32_t task_id, uint32_t budget_words,
                                   uint32_t *cursor_words, uint32_t *free_bytes);

/**
 * @brief 读取性能监视器当前登记的任务数。
 */
uint32_t rtos_perf_task_registry_count(void);

/**
 * @brief 按索引读取性能监视器登记的 TCB。
 * @return 越界返回 NULL。
 * @note 返回借用指针，调用方负责保证任务生命周期。
 */
rtos_tcb_t *rtos_perf_task_at(uint32_t index);

/**
 * @brief 获取所有已注册任务的性能统计。
 * @param stats_array 输出数组(由调用方分配, 容量 max_count)。
 * @param max_count   数组容量(避免溢出)。
 * @param actual_count 实际写入的条数(输出, 可为 NULL)。
 * @return RTOS_OK / RTOS_ERR_NULL / RTOS_ERR_PARAM(max_count=0)。
 * @note 在同一临界区采样全部登记项和栈，批次共享采样时刻。退出后完成数值换算。
 */
rtos_status_t rtos_perf_get_all_tasks(rtos_perf_task_t *stats_array, uint32_t max_count,
                                      uint32_t *actual_count);

/**
 * @brief 读取性能登记表中的任务基础快照，不扫描任何任务栈。
 * @param[out] stats_array 调用方独占的输出数组，至少 max_count 项。
 * @param[in] max_count 数组容量，单位为记录，必须大于 0。
 * @param[out] actual_count 写入的条数，可为 NULL。
 * @return RTOS_OK 成功，数组为空返回 RTOS_ERR_NULL，容量为零返回 RTOS_ERR_PARAM。
 * @note 仅限任务上下文。只报告栈总容量，使用和空闲字节均为 0，栈有效位清零。
 *       与完整快照共用观察表、截断规则和同一批次内的采样时刻。
 */
rtos_status_t rtos_perf_get_all_tasks_basic(rtos_perf_task_t *stats_array, uint32_t max_count,
                                            uint32_t *actual_count);

/**
 * @brief 快速获取 CPU 使用率(0~10000)。
 * @return 上次窗口的 CPU 使用率, 0~10000。
 * @note  ISR 安全(仅读快照)。值在每次 rtos_perf_get_system 调用时更新。
 */
uint32_t rtos_perf_get_cpu_usage(void);

/**
 * @brief 快速获取切换频率(次/秒)。
 * @return 上次窗口的切换频率。
 * @note  ISR 安全(仅读快照)。
 */
uint32_t rtos_perf_get_switch_rate(void);

/* ============================== 内部接口(供内核钩子调用, 用户不直接使用) ============================== */

#if RTOS_CONFIG_USE_PERF_MONITOR

/** @brief 读取高精度周期计数器。
 *         DWT 模式: 返回 DWT_CYCCNT(32 位自由运行, 每时钟周期 +1)。
 *         回退模式: 返回 rtos_kernel.tick_count。
 *         无符号减法天然处理 32 位单次回绕。 */
uint32_t rtos_perf_get_cycles(void);

/** @brief 初始化周期计数器(使能 DWT_CYCCNT)。在 rtos_perf_init 中调用。 */
void rtos_perf_init_cycles(void);

/**
 * @brief 将 DWT 周期数或回退时基的 Tick 数转换为微秒。
 * @param cycles 32 位计数差值，单位由 RTOS_CONFIG_PERF_USE_DWT 决定。
 * @return 以配置时基向下取整的微秒数，超出返回类型范围时按 32 位回绕。
 *         DWT 模式下 SystemCoreClock 为 0 时返回 0。
 */
uint32_t rtos_perf_cycles_to_us(uint32_t cycles);

/** @brief 上下文切换钩子(在 rtos_sched_context_switch 中调用, 临界区内)。
 *         累加 prev 任务运行周期, 计算调度延迟, 更新切换计数。 */
void rtos_perf_on_context_switch(rtos_tcb_t *prev, rtos_tcb_t *next);

/** @brief PendSV 触发钩子(在 rtos_port_context_switch 中调用)。
 *         记录 PendSV 挂起时刻, 供调度延迟计算。 */
void rtos_perf_on_pend_switch(void);

/** @brief 任务创建钩子: 加入注册表, 填充栈水印(若启用)。 */
void rtos_perf_on_task_created(rtos_tcb_t *tcb);

/** @brief 任务删除钩子: 从注册表移除。 */
void rtos_perf_on_task_deleted(rtos_tcb_t *tcb);

/** @brief 内存池注册(在 rtos_mempool_init 中自动调用)。
 *  @note  ISR 调用必须满足系统调用优先级约束, 关闭断言后仍须遵守。
 *  @param pool 待注册的有效内存池; NULL 时无操作。
 */
void rtos_perf_register_pool(rtos_mempool_t *pool);

/** @brief 内核启动后首次切换钩子: 初始化窗口基准。 */
void rtos_perf_on_scheduler_start(void);

#endif /* RTOS_CONFIG_USE_PERF_MONITOR */

/* ============================== 性能监视器关闭时的零开销桩 ============================== */

#if !RTOS_CONFIG_USE_PERF_MONITOR
#define rtos_perf_init() ((rtos_status_t)RTOS_OK)
#define rtos_perf_reset() ((void)0)
#define rtos_perf_get_system(s) ((void)(s), (rtos_status_t)RTOS_ERR_PARAM)
#define rtos_perf_get_memory(s) ((void)(s), (rtos_status_t)RTOS_ERR_PARAM)
#define rtos_perf_scan_stack(i, t, b, c, f) \
    ((void)(i), (void)(t), (void)(b), (void)(c), (void)(f), (rtos_status_t)RTOS_ERR_PARAM)
#define rtos_perf_get_task(t, s) ((void)(t), (void)(s), (rtos_status_t)RTOS_ERR_PARAM)
#define rtos_perf_get_all_tasks(a, m, c)                                                           \
    ((void)(a), (void)(m), (void)(c), (rtos_status_t)RTOS_ERR_PARAM)
#define rtos_perf_get_all_tasks_basic(a, m, c)                                                     \
    ((void)(a), (void)(m), (void)(c), (rtos_status_t)RTOS_ERR_PARAM)
#define rtos_perf_get_cpu_usage() (0U)
#define rtos_perf_get_switch_rate() (0U)
/* 性能监视器注册表不可用。 */
#define rtos_perf_task_registry_count() (0U)
#define rtos_perf_task_at(i) ((rtos_tcb_t *)NULL)
/* 内部钩子也编译为空 */
#define rtos_perf_get_cycles() (0U)
#define rtos_perf_init_cycles() ((void)0)
#define rtos_perf_cycles_to_us(c) (0U)
#define rtos_perf_on_context_switch(p, n) ((void)0)
#define rtos_perf_on_pend_switch() ((void)0)
#define rtos_perf_on_task_created(t) ((void)0)
#define rtos_perf_on_task_deleted(t) ((void)0)
#define rtos_perf_register_pool(p) ((void)0)
#define rtos_perf_on_scheduler_start() ((void)0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* RTOS_PERF_H_ */
