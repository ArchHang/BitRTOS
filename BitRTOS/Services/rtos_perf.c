/**
 * @file    rtos_perf.c
 * @brief   性能监视器实现
 *
 * @details 实现要点:
 *
 *          1. 周期计数器(Cortex-M3/M4/M7 使用 DWT_CYCCNT):
 *             - DWT(Data Watchpoint and Trace)单元含 32 位自由运行周期计数器,
 *               每个 CPU 时钟周期 +1。需先置 DEMCR.TRCENA=1, 再置 DWT_CTRL.CYCCNTENA=1。
 *             - 32 位 @168MHz 约 25.5s 回绕一次。本实现用无符号减法 (now - prev)
 *               可处理实际间隔短于一圈时跨过零点的情况。
 *             - Cortex-M0/M0+ 无 DWT, 回退到 rtos_kernel.tick_count(1ms 精度)。
 *
 *          2. 任务注册表:
 *             - 静态数组 s_task_registry[], 容量 RTOS_CONFIG_PERF_TASK_REGISTRY_SIZE。
 *             - rtos_task_create 调用 rtos_perf_on_task_created 加入;
 *               rtos_task_delete 调用 rtos_perf_on_task_deleted 移除(swap-with-last)。
 *             - 加删均 O(1), 遍历 O(n)。注册表操作在临界区内。
 *
 *          3. 内存池注册表:
 *             - 静态数组 s_pool_registry[], 容量 RTOS_CONFIG_PERF_POOL_REGISTRY_SIZE。
 *             - rtos_mempool_init 自动调用 rtos_perf_register_pool。
 *
 *          4. 热路径(上下文切换)开销:
 *             - rtos_perf_on_context_switch: 读 DWT_CYCCNT + 1 次减法 + 2 次加法 +
 *               延迟统计(1 减 + 2 比较 + 2 加)。共约 10 条指令, < 60ns @168MHz。
 *             - 不调用任何函数(除 get_cycles 内联), 不进临界区(已在临界区内)。
 *
 *          5. 安全性:
 *             - 所有查询接口校验指针(NULL 返回 RTOS_ERR_NULL)。
 *             - 多字段读取在临界区内, 防止读到中间状态。
 *             - 数组由调用方提供(max_count 限制), 无内部缓冲溢出。
 *             - 不动态分配, 不暴露内核指针(stats 只含值拷贝)。
 *             - 除法前检查除数非零, 避免除零异常。
 *
 *          6. 栈高水位(RTOS_CONFIG_PERF_STACK_WATERMARK=1):
 *             - 任务创建时把栈未用区填 0xA5A5A5A5。
 *             - 查询时从栈底向上扫描, 首个非 0xA5A5A5A5 字即为高水位。
 *             - 仅在查询时扫描(不影响热路径), O(stack_size) 但任务数有限。
 */
#include "rtos_perf.h"

#if RTOS_CONFIG_USE_PERF_MONITOR

#include <stdbool.h>
#include <string.h>

#include "rtos_internal.h"
#include "rtos_port.h"
#include "rtos_sched.h"
#include "rtos_task.h"

/* ============================== DWT 寄存器定义 ============================== */
/* ARMv7-M 架构手册: DWT 单元地址 0xE0001000。仅 Cortex-M3/M4/M7 有 DWT。 */

#define DWT_BASE (0xE0001000UL)
#define DEMCR_BASE (0xE000EDFCUL)

/** @brief DEMCR(TRCENA 在 bit24)。 */
#define DEMCR_TRCENA (1UL << 24)

/** @brief DWT 控制寄存器(CYCCNTENA 在 bit0)。 */
typedef struct {
    volatile uint32_t CTRL; /**< 0xE0001000: 控制。 */
    volatile uint32_t CYCCNT; /**< 0xE0001004: 周期计数器。 */
    volatile uint32_t CPICNT; /**< 0xE0001008: CPI 计数。 */
    volatile uint32_t EXCCNT; /**< 0xE000100C: 异常计数。 */
} DWT_Type;

#define DWT ((DWT_Type *)DWT_BASE)
#define DEMCR (*(volatile uint32_t *)DEMCR_BASE)

/* ============================== 内部数据 ============================== */

/** @brief 任务注册表(静态数组, 避免动态分配)。 */
static rtos_tcb_t *s_task_registry[RTOS_CONFIG_PERF_TASK_REGISTRY_SIZE];

/** @brief 任务注册表当前条目数。 */
static volatile uint32_t s_task_count = 0U;

/** @brief 存活但从未获得观察槽的任务数。未登记任务没有同步窗口基准。 */
static uint32_t s_untracked_tasks;

/** @brief 内存池注册表。 */
static rtos_mempool_t *s_pool_registry[RTOS_CONFIG_PERF_POOL_REGISTRY_SIZE];

/** @brief 内存池注册表当前条目数。 */
static volatile uint32_t s_pool_count = 0U;

/* ============================== 周期计数器 ============================== */

uint32_t rtos_perf_get_cycles(void)
{
#if RTOS_CONFIG_PERF_USE_DWT
    return DWT->CYCCNT;
#else
    return rtos_kernel.tick_count;
#endif
}

void rtos_perf_init_cycles(void)
{
#if RTOS_CONFIG_PERF_USE_DWT
    /* 使能 DWT 周期计数器:
     *   1. DEMCR.TRCENA=1 (使能 DWT/ITM 全局跟踪)
     *   2. DWT_CYCCNT=0   (清零计数器)
     *   3. DWT_CTRL.CYCCNTENA=1 (使能周期计数) */
    DEMCR |= DEMCR_TRCENA;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= 1U; /* CYCCNTENA */
#endif
}

uint32_t rtos_perf_cycles_to_us(uint32_t cycles)
{
#if RTOS_CONFIG_PERF_USE_DWT
    const uint32_t cpu_hz = SystemCoreClock;
    if (cpu_hz == 0U) {
        return 0U;
    }

    /* 整 MHz 主频可约去比例因子，保留常见配置的 32 位除法。 */
    const uint32_t cpu_mhz = cpu_hz / 1000000U;
    if (cpu_mhz * 1000000U == cpu_hz) {
        return cycles / cpu_mhz;
    }
    return (uint32_t)(((uint64_t)cycles * 1000000U) / cpu_hz);
#else
    if (RTOS_CONFIG_TICK_RATE_HZ == 0U) {
        return 0U;
    }
    return (uint32_t)(((uint64_t)cycles * 1000000U) / (uint64_t)RTOS_CONFIG_TICK_RATE_HZ);
#endif
}

/* ============================== 内核钩子 ============================== */

void rtos_perf_on_pend_switch(void)
{
    /* 在 rtos_port_context_switch 中调用: PendSV 即将挂起, 记录时刻。
     * 此处可能在中断上下文(调度器内部触发), 不可阻塞。
     * 仅一次内存写, 开销极小。 */
    rtos_kernel.perf_pend_cycle = rtos_perf_get_cycles();
}

void rtos_perf_on_context_switch(rtos_tcb_t *prev, rtos_tcb_t *next)
{
    /* 在 rtos_sched_context_switch 中调用, 已在临界区内(PendSV 最低优先级,
     * 不会被系统调用中断打断)。不可调用阻塞 API。
     *
     * 开销分析(@168MHz):
     *   - 读 CYCCNT: 1 cycle (LDR from peripheral)
     *   - 减法 + 累加: ~6 cycles
     *   - 延迟统计: ~8 cycles
     *   总计 ~15 cycles ≈ 90ns, 远小于上下文切换本身的 ~200 cycles。
     *
     * next 当前未使用(其运行周期将在下次切换作为 prev 时累加), 保留参数
     * 供未来扩展(如 next 预热缓存)。 */
    (void)next;

    uint32_t now = rtos_perf_get_cycles();
    uint32_t delta = now - rtos_kernel.perf_last_switch_cycle;
    rtos_kernel.perf_last_switch_cycle = now;

    /* 累加 prev 任务运行周期 */
    if (prev != NULL) {
        prev->perf_run_cycles += delta;
        rtos_kernel.perf_total_cycles += delta;
        if (prev == rtos_kernel.idle_tcb) {
            rtos_kernel.perf_idle_cycles += delta;
        }
    }

    /* 调度延迟: 从 PendSV 挂起到本次切换执行的时间差。
     * perf_pend_cycle 在 rtos_port_context_switch 中记录。
     * now - perf_pend_cycle 即派发延迟(含中断嵌套退出时间)。 */
    uint32_t latency = now - rtos_kernel.perf_pend_cycle;
    if (latency > rtos_kernel.perf_latency_max) {
        rtos_kernel.perf_latency_max = latency;
    }
    rtos_kernel.perf_latency_sum += latency;
    rtos_kernel.perf_latency_count++;

    rtos_kernel.perf_switch_total++;
}

void rtos_perf_on_scheduler_start(void)
{
    /* 在 rtos_sched_start 中调用: 内核即将运行, 初始化窗口基准 */
    rtos_kernel.perf_last_switch_cycle = rtos_perf_get_cycles();
    rtos_kernel.perf_pend_cycle = rtos_kernel.perf_last_switch_cycle;
    rtos_kernel.perf_switch_total = 0U;
    rtos_kernel.perf_latency_max = 0U;
    rtos_kernel.perf_latency_sum = 0U;
    rtos_kernel.perf_latency_count = 0U;
    rtos_kernel.perf_idle_cycles = 0U;
    rtos_kernel.perf_total_cycles = 0U;
    rtos_kernel.perf_window_switch_base = 0U;
    rtos_kernel.perf_window_cycle_base = rtos_kernel.perf_last_switch_cycle;
    rtos_kernel.perf_window_idle_base = 0U;
    rtos_kernel.perf_window_tick_base = 0U;
    rtos_kernel.perf_window_latency_sum = 0U;
    rtos_kernel.perf_window_latency_cnt = 0U;
    rtos_kernel.perf_cpu_usage_x100 = 0U;
    rtos_kernel.perf_switch_rate = 0U;
    rtos_kernel.perf_latency_avg_us = 0U;
    rtos_kernel.perf_latency_max_us = 0U;
}

void rtos_perf_on_task_created(rtos_tcb_t *tcb)
{
    if (tcb == NULL) {
        return;
    }

    /* 初始化任务性能字段 */
    tcb->perf_run_cycles = 0U;
    tcb->perf_window_run_base = 0U;

    /* 栈水印填充: 把栈未用区填为 0xA5A5A5A5, 供高水位检测。
     * 栈布局(栈向下生长):
     *   stack_base[0..stack_size-1]  (低地址, 栈底)
     *   ...
     *   top_of_stack                 (当前栈顶, 高地址侧)
     *   stack_base + stack_size      (栈顶上限)
     * top_of_stack 指向初始化帧的最低地址, 之上是已用区(伪现场),
     * 之下(stack_base ~ top_of_stack)是未用区, 可填充模式。
     * 注意: top_of_stack 可能略低于 stack_base + stack_size(对齐消耗)。 */
#if RTOS_CONFIG_PERF_STACK_WATERMARK
    if ((tcb->stack_base != NULL) && (tcb->top_of_stack != NULL)) {
        rtos_stack_t *p = tcb->stack_base;
        rtos_stack_t *end = tcb->top_of_stack; /* 不含, top_of_stack 以上是已用帧 */
        while (p < end) {
            *p = RTOS_INTERNAL_STACK_FILL_WORD;
            p++;
        }
    }
#endif

    /* 加入注册表(临界区保护, 防止与查询并发) */
    RTOS_PORT_ENTER_CRITICAL();
    if (s_task_count < RTOS_CONFIG_PERF_TASK_REGISTRY_SIZE) {
        s_task_registry[s_task_count] = tcb;
        s_task_count++;
    } else {
        ++s_untracked_tasks;
    }

    RTOS_PORT_EXIT_CRITICAL();
}

void rtos_perf_on_task_deleted(rtos_tcb_t *tcb)
{
    if (tcb == NULL) {
        return;
    }

    RTOS_PORT_ENTER_CRITICAL();
    /* 删除已登记任务时交换末项。未登记任务只撤销缺项计数。 */
    for (uint32_t i = 0U; i < s_task_count; i++) {
        if (s_task_registry[i] == tcb) {
            s_task_count--;
            /* 用最后一个填补空位(若 i 就是最后一个, 自赋值无害) */
            s_task_registry[i] = s_task_registry[s_task_count];
            s_task_registry[s_task_count] = NULL;
            RTOS_PORT_EXIT_CRITICAL();
            return;
        }
    }

    if (s_untracked_tasks != 0U) {
        --s_untracked_tasks;
    }

    RTOS_PORT_EXIT_CRITICAL();
}

void rtos_perf_register_pool(rtos_mempool_t *pool)
{
    if (pool == NULL) {
        return;
    }
    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    if (s_pool_count < RTOS_CONFIG_PERF_POOL_REGISTRY_SIZE) {
        /* 防重复注册: 检查是否已存在 */
        rtos_bool_t exists = RTOS_FALSE;
        for (uint32_t i = 0U; i < s_pool_count; i++) {
            if (s_pool_registry[i] == pool) {
                exists = RTOS_TRUE;
                break;
            }
        }
        if (!exists) {
            s_pool_registry[s_pool_count] = pool;
            s_pool_count++;
        }
    }
    RTOS_PORT_EXIT_CRITICAL();
}

/* ============================== 初始化与重置 ============================== */

rtos_status_t rtos_perf_init(void)
{
    rtos_perf_init_cycles();

    /* 清零注册表 */
    s_task_count = 0U;
    s_untracked_tasks = 0U;
    s_pool_count = 0U;
    memset(s_task_registry, 0, sizeof(s_task_registry));
    memset(s_pool_registry, 0, sizeof(s_pool_registry));

    /* 内核性能字段清零(sched_init 已 memset 整个 rtos_kernel, 这里显式初始化
     * 确保即使 sched_init 先于 perf_init 也正确) */
    rtos_kernel.perf_last_switch_cycle = 0U;
    rtos_kernel.perf_pend_cycle = 0U;
    rtos_kernel.perf_switch_total = 0U;
    rtos_kernel.perf_latency_max = 0U;
    rtos_kernel.perf_latency_sum = 0U;
    rtos_kernel.perf_latency_count = 0U;
    rtos_kernel.perf_idle_cycles = 0U;
    rtos_kernel.perf_total_cycles = 0U;
    rtos_kernel.perf_window_switch_base = 0U;
    rtos_kernel.perf_window_cycle_base = 0U;
    rtos_kernel.perf_window_idle_base = 0U;
    rtos_kernel.perf_window_tick_base = 0U;
    rtos_kernel.perf_window_latency_sum = 0U;
    rtos_kernel.perf_window_latency_cnt = 0U;
    rtos_kernel.perf_cpu_usage_x100 = 0U;
    rtos_kernel.perf_switch_rate = 0U;
    rtos_kernel.perf_latency_avg_us = 0U;
    rtos_kernel.perf_latency_max_us = 0U;

    return RTOS_OK;
}

/* Read the running slice without changing the switch hook's cumulative state.
 * The caller holds the critical section and samples one common time for all baselines. */
static uint32_t perf_get_running_slice(const rtos_tcb_t *tcb, uint32_t now)
{
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    if ((tcb != NULL) && (tcb == rtos_kernel.current_tcb)) {
        return now - rtos_kernel.perf_last_switch_cycle;
    }
#else
    (void)tcb;
    (void)now;
#endif
    return 0U;
}

static void perf_set_window_base(uint32_t now, uint32_t idle_cycles)
{
    rtos_kernel.perf_window_switch_base = rtos_kernel.perf_switch_total;
    rtos_kernel.perf_window_cycle_base = now;
    rtos_kernel.perf_window_idle_base = idle_cycles;
    rtos_kernel.perf_window_tick_base = rtos_kernel.tick_count;
    rtos_kernel.perf_window_latency_sum = rtos_kernel.perf_latency_sum;
    rtos_kernel.perf_window_latency_cnt = rtos_kernel.perf_latency_count;

    /* Include the unfinished slice so its pre-window cycles cannot be counted later. */
    for (uint32_t i = 0U; i < s_task_count; i++) {
        rtos_tcb_t *tcb = s_task_registry[i];
        if (tcb != NULL) {
            tcb->perf_window_run_base = tcb->perf_run_cycles + perf_get_running_slice(tcb, now);
        }
    }
}

void rtos_perf_reset(void)
{
    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    uint32_t now = rtos_perf_get_cycles();
    uint32_t idle_cycles = rtos_kernel.perf_idle_cycles
                           + perf_get_running_slice(rtos_kernel.idle_tcb, now);
    perf_set_window_base(now, idle_cycles);
    RTOS_PORT_EXIT_CRITICAL();
}

/* ============================== 查询实现 ============================== */

/* Tick 对首尾存在一拍量化误差，在固定主频、Tick 连续时保守拒绝过长窗口。
 * 乘法放宽后再加一拍，不要求读取 DWT 的频率整除 Tick 频率。 */
static bool perf_window_valid(uint32_t cycles, uint32_t ticks)
{
    if (RTOS_CONFIG_PERF_HOTPATH_STATS == 0 || cycles == 0U) {
        return false;
    }

#if RTOS_CONFIG_PERF_USE_DWT
    const uint32_t frequency = SystemCoreClock;
    const uint64_t upper = ((uint64_t)ticks + 1U) * frequency;

    return frequency != 0U && upper < (UINT64_C(1) << 32U) * RTOS_CONFIG_TICK_RATE_HZ;
#else
    (void)ticks;

    return true;
#endif
}

rtos_status_t rtos_perf_get_system(rtos_perf_system_t *stats)
{
    if (stats == NULL) {
        return RTOS_ERR_NULL;
    }

    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();

    uint32_t now_cycle = rtos_perf_get_cycles();
    uint32_t total_cycles_window = now_cycle - rtos_kernel.perf_window_cycle_base;
    uint32_t idle_cycles = rtos_kernel.perf_idle_cycles
                           + perf_get_running_slice(rtos_kernel.idle_tcb, now_cycle);
    uint32_t idle_cycles_window = idle_cycles - rtos_kernel.perf_window_idle_base;
    uint32_t switches_window = rtos_kernel.perf_switch_total - rtos_kernel.perf_window_switch_base;
    uint32_t ticks_window = rtos_kernel.tick_count - rtos_kernel.perf_window_tick_base;
    uint32_t lat_sum_window = rtos_kernel.perf_latency_sum - rtos_kernel.perf_window_latency_sum;
    uint32_t lat_cnt_window = rtos_kernel.perf_latency_count - rtos_kernel.perf_window_latency_cnt;
    uint32_t lat_max = rtos_kernel.perf_latency_max;

    /* CPU 使用率: (total - idle) / total * 10000
     * 注意: total_cycles_window 是"墙上时间"周期数(从窗口起到现在),
     *       而 idle_cycles_window 是空闲实际运行的周期数。
     *       CPU 占用 = 1 - idle/total。
     * 除零保护: 窗口极短时 total 可能为 0, 返回 0%。 */
    uint32_t cpu_x100 = 0U;
    const bool valid_cpu = perf_window_valid(total_cycles_window, ticks_window) &&
                           idle_cycles_window <= total_cycles_window;

    if (valid_cpu) {
        if (idle_cycles_window >= total_cycles_window) {
            /* 空闲周期 >= 总周期(窗口边界或测量误差), CPU=0% */
            cpu_x100 = 0U;
        } else {
            uint32_t busy = total_cycles_window - idle_cycles_window;
            /* busy * 10000 / total, 用 64 位避免溢出(busy 可达 4G) */
            uint64_t busy64 = (uint64_t)busy * 10000U;
            cpu_x100 = (uint32_t)(busy64 / (uint64_t)total_cycles_window);
        }
    }

    /* 切换频率: switches / (ticks / tick_rate)
     * = switches * tick_rate / ticks */
    uint32_t switch_rate = 0U;
    if (ticks_window > 0U) {
        uint64_t rate64 = (uint64_t)switches_window * (uint64_t)RTOS_CONFIG_TICK_RATE_HZ;
        switch_rate = (uint32_t)(rate64 / (uint64_t)ticks_window);
    }

    /* 调度延迟(微秒) */
    uint32_t lat_avg_us = 0U;
    if (lat_cnt_window > 0U) {
        lat_avg_us = rtos_perf_cycles_to_us(lat_sum_window / lat_cnt_window);
    }
    uint32_t lat_max_us = rtos_perf_cycles_to_us(lat_max);

    /* 填充输出 */
    stats->cpu_usage_x100 = cpu_x100;
    stats->idle_usage_x100 = valid_cpu ? 10000U - cpu_x100 : 0U;
    stats->valid_flags = valid_cpu ? RTOS_PERF_VALID_CPU : 0U;
    if (s_untracked_tasks == 0U) {
        stats->valid_flags |= RTOS_PERF_COMPLETE_TASKS;
    }

    stats->uptime_ticks = rtos_kernel.tick_count;
    stats->uptime_ms =
        (uint32_t)(((uint64_t)rtos_kernel.tick_count * 1000U) / (uint64_t)RTOS_CONFIG_TICK_RATE_HZ);
    stats->total_switches = rtos_kernel.perf_switch_total;
    stats->switch_rate = switch_rate;
    stats->sched_latency_avg_us = lat_avg_us;
    stats->sched_latency_max_us = lat_max_us;
    stats->sched_latency_count = lat_cnt_window;
    stats->task_count = s_task_count;
    stats->tick_rate_hz = RTOS_CONFIG_TICK_RATE_HZ;
    stats->cpu_freq_hz = SystemCoreClock;

    /* 更新快照(供 ISR 安全的快速查询) */
    rtos_kernel.perf_cpu_usage_x100 = cpu_x100;
    rtos_kernel.perf_switch_rate = switch_rate;
    rtos_kernel.perf_latency_avg_us = lat_avg_us;
    rtos_kernel.perf_latency_max_us = lat_max_us;

    perf_set_window_base(now_cycle, idle_cycles);

    RTOS_PORT_EXIT_CRITICAL();
    return RTOS_OK;
}

rtos_status_t rtos_perf_get_memory(rtos_perf_memory_t *stats)
{
    if (stats == NULL) {
        return RTOS_ERR_NULL;
    }

    RTOS_ASSERT_ISR_OK();
    memset(stats, 0, sizeof(*stats));
    stats->task_pool_capacity = RTOS_CONFIG_MAX_TASKS;

    RTOS_PORT_ENTER_CRITICAL();
    stats->task_pool_used = s_task_count;

    /* 聚合所有已注册内存池 */
    for (uint32_t i = 0U; i < s_pool_count; i++) {
        rtos_mempool_t *pool = s_pool_registry[i];
        if (pool != NULL) {
            uint32_t total = pool->block_size * pool->block_count;
            uint32_t free_bytes = pool->block_size * pool->free_count;
            uint32_t used = total - free_bytes;
            stats->pool_total_bytes += total;
            stats->pool_used_bytes += used;
            stats->pool_free_bytes += free_bytes;
            stats->registered_pools++;
        }
    }
    RTOS_PORT_EXIT_CRITICAL();

    /* 使用率(除零保护) */
    if (stats->pool_total_bytes > 0U) {
        uint64_t used64 = (uint64_t)stats->pool_used_bytes * 10000U;
        stats->pool_usage_x100 = (uint32_t)(used64 / (uint64_t)stats->pool_total_bytes);
    }

    return RTOS_OK;
}

/**
 * @brief 测量任务栈高水位(从栈底向上扫描填充模式)。
 * @return 已用栈字数(含初始化帧); 0 表示无法测量。
 */
static uint32_t perf_measure_stack_used(const rtos_tcb_t *tcb)
{
    if ((tcb->stack_base == NULL) || (tcb->top_of_stack == NULL)) {
        return 0U;
    }

    const uintptr_t base = (uintptr_t)tcb->stack_base;
    const uintptr_t saved_sp = (uintptr_t)tcb->top_of_stack;
    const uintptr_t stack_bytes = (uintptr_t)tcb->stack_size * sizeof(rtos_stack_t);
    /* Fault diagnostics must never scan beyond the configured stack storage. */
    if (saved_sp < base || saved_sp - base > stack_bytes ||
        (saved_sp - base) % sizeof(rtos_stack_t) != 0U) {
        return tcb->stack_size;
    }

    uint32_t unused_words = (uint32_t)((saved_sp - base) / sizeof(rtos_stack_t));
#if RTOS_CONFIG_PERF_STACK_WATERMARK
    uint32_t watermark = 0U;
    while (watermark < unused_words &&
           tcb->stack_base[watermark] == RTOS_INTERNAL_STACK_FILL_WORD) {
        ++watermark;
    }
    unused_words = watermark;
#endif
    return tcb->stack_size - unused_words;
}

typedef struct perf_sample {
    uint32_t now;
    uint32_t window;
    bool valid_cpu;
} perf_sample_t;

static perf_sample_t perf_sample_locked(void)
{
    const uint32_t now = rtos_perf_get_cycles();
    const uint32_t window = now - rtos_kernel.perf_window_cycle_base;
    const uint32_t ticks = rtos_kernel.tick_count - rtos_kernel.perf_window_tick_base;
    const perf_sample_t sample = {now, window, perf_window_valid(window, ticks)};

    return sample;
}

/* 仅观察表满时才需检索身份。未获得观察槽的存活任务仍可查询累计计数和栈。 */
static bool perf_task_tracked(const rtos_tcb_t *task)
{
    if (s_untracked_tasks == 0U) {
        return true;
    }

    for (uint32_t i = 0U; i < s_task_count; ++i) {
        if (s_task_registry[i] == task) {
            return true;
        }
    }

    return false;
}

/* 在保护区内复制所需值，临时把窗口周期数存在独占输出行，避免额外数组。
 * 普通快照扫描水印时仍持有保护，不能让自删任务的栈在扫描中被回收。 */
static void perf_capture_task(const rtos_tcb_t *tcb, const perf_sample_t *sample,
                              rtos_perf_task_t *stats, bool include_stack)
{
    const uint32_t run = tcb->perf_run_cycles + perf_get_running_slice(tcb, sample->now);

    stats->task_id = tcb->task_id;
    (void)memcpy(stats->name, tcb->name, sizeof(stats->name));
    stats->priority = tcb->priority;
    stats->state = tcb->state;
    stats->run_cycles = run;
    stats->switch_count = tcb->switch_count;
    stats->valid_flags = sample->valid_cpu ? RTOS_PERF_VALID_CPU : 0U;
    stats->cpu_usage_x100 = sample->valid_cpu ? run - tcb->perf_window_run_base : 0U;
    stats->stack_total_bytes = tcb->stack_size * (uint32_t)sizeof(rtos_stack_t);
    if (include_stack) {
        const uint32_t used = perf_measure_stack_used(tcb);

        stats->stack_used_bytes = used * (uint32_t)sizeof(rtos_stack_t);
        stats->stack_free_bytes = stats->stack_total_bytes - stats->stack_used_bytes;
#if RTOS_CONFIG_MPU_STACK_GUARD
        /* 把不可写保护区和对齐空隙计入占用，保留 total = used + free。 */
        const uintptr_t base = (uintptr_t)tcb->stack_base;
        const uint32_t reserved = (uint32_t)(((base + 31U) & ~(uintptr_t)31U) + 32U - base);
        const uint32_t guard = (reserved > stats->stack_free_bytes)
                                   ? stats->stack_free_bytes : reserved;

        stats->stack_free_bytes -= guard;
        stats->stack_used_bytes += guard;
#endif
        stats->valid_flags |= RTOS_PERF_VALID_STACK;
    } else {
        stats->stack_used_bytes = 0U;
        stats->stack_free_bytes = 0U;
    }
}

/* 只使用值拷贝，允许调度恢复后的任务删除和观察表重排。 */
static void perf_finish_task(rtos_perf_task_t *stats, uint32_t window)
{
    const uint32_t cycles = stats->cpu_usage_x100;

    if (cycles != 0U) {
        stats->cpu_usage_x100 = cycles >= window ? 10000U :
            (uint32_t)(((uint64_t)cycles * 10000U) / window);
    }

    stats->run_time_us = rtos_perf_cycles_to_us(stats->run_cycles);
}

rtos_status_t rtos_perf_get_task(rtos_tcb_t *tcb, rtos_perf_task_t *stats)
{
    if (stats == NULL) {
        return RTOS_ERR_NULL;
    }

    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    if (tcb == NULL) {
        tcb = rtos_kernel.current_tcb;
    }

    if (tcb == NULL || rtos_internal_task_is_live(tcb) == RTOS_FALSE) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_PARAM;
    }

    perf_sample_t sample = perf_sample_locked();

    sample.valid_cpu = sample.valid_cpu && perf_task_tracked(tcb);
    perf_capture_task(tcb, &sample, stats, true);
    RTOS_PORT_EXIT_CRITICAL();
    perf_finish_task(stats, sample.window);

    return RTOS_OK;
}

uint32_t rtos_perf_task_registry_count(void)
{
    return s_task_count;
}

rtos_tcb_t *rtos_perf_task_at(uint32_t index)
{
    if (index >= s_task_count) {
        return NULL;
    }
    return s_task_registry[index];
}

static rtos_status_t perf_get_tasks(rtos_perf_task_t *stats_array, uint32_t max_count,
                                    uint32_t *actual_count, bool include_stack)
{
    if (stats_array == NULL) {
        return RTOS_ERR_NULL;
    }

    if (max_count == 0U) {
        return RTOS_ERR_PARAM;
    }

    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    const uint32_t registered = s_task_count;
    const uint32_t count = registered < max_count ? registered : max_count;
    const perf_sample_t sample = perf_sample_locked();

    for (uint32_t i = 0U; i < count; ++i) {
        const rtos_tcb_t *const task = s_task_registry[i];

        if (task != NULL) {
            perf_capture_task(task, &sample, &stats_array[i], include_stack);
        } else {
            (void)memset(&stats_array[i], 0, sizeof(stats_array[i]));
        }
    }

    RTOS_PORT_EXIT_CRITICAL();
    for (uint32_t i = 0U; i < count; ++i) {
        perf_finish_task(&stats_array[i], sample.window);
    }

    if (actual_count != NULL) {
        *actual_count = count;
    }

    return RTOS_OK;
}

rtos_status_t rtos_perf_get_all_tasks(rtos_perf_task_t *stats_array, uint32_t max_count,
                                      uint32_t *actual_count)
{
    return perf_get_tasks(stats_array, max_count, actual_count, true);
}

rtos_status_t rtos_perf_get_all_tasks_basic(rtos_perf_task_t *stats_array, uint32_t max_count,
                                            uint32_t *actual_count)
{
    return perf_get_tasks(stats_array, max_count, actual_count, false);
}

uint32_t rtos_perf_get_cpu_usage(void)
{
    /* ISR 安全: 仅读快照(volatile), 不进临界区 */
    return rtos_kernel.perf_cpu_usage_x100;
}

uint32_t rtos_perf_get_switch_rate(void)
{
    /* ISR 安全: 仅读快照 */
    return rtos_kernel.perf_switch_rate;
}

#endif /* RTOS_CONFIG_USE_PERF_MONITOR */
