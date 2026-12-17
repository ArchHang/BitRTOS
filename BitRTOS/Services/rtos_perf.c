/**
 * @file rtos_perf.c
 * @brief 单核任务、内存和运行时间统计。
 * @details 性能登记表与活跃任务表相互独立。完整快照在临界区采样，分段巡检
 *          逐次核对槽位和任务编号。热统计可独立裁剪，周期计数按 32 位取模。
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

static uint32_t perf_to_us(uint32_t cycles, uint32_t cpu_hz)
{
#if RTOS_CONFIG_PERF_USE_DWT
    if (cpu_hz == 0U) {
        return 0U;
    }

    /* 整 MHz 主频可约去比例因子，保留常见配置的 32 位除法。 */
    const uint32_t cpu_mhz = cpu_hz / 1000000U;

    if (cpu_mhz * 1000000U == cpu_hz) {
        return cycles / cpu_mhz;
    }

    return (uint32_t)((uint64_t)cycles * 1000000U / cpu_hz);
#else
    (void)cpu_hz;

    return (uint32_t)((uint64_t)cycles * 1000000U / RTOS_CONFIG_TICK_RATE_HZ);
#endif
}

uint32_t rtos_perf_cycles_to_us(uint32_t cycles)
{
    return perf_to_us(cycles, SystemCoreClock);
}

/* ============================== 内核钩子 ============================== */

#if RTOS_CONFIG_PERF_HOTPATH_STATS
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

#else
void rtos_perf_on_pend_switch(void)
{
}

void rtos_perf_on_context_switch(rtos_tcb_t *prev, rtos_tcb_t *next)
{
    (void)prev;
    (void)next;
}

void rtos_perf_on_scheduler_start(void)
{
}
#endif

void rtos_perf_on_task_created(rtos_tcb_t *tcb)
{
    if (tcb == NULL) {
        return;
    }

#if RTOS_CONFIG_PERF_HOTPATH_STATS
    tcb->perf_run_cycles = 0U;
    tcb->perf_window_run_base = 0U;
#endif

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

#if RTOS_CONFIG_PERF_HOTPATH_STATS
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
#endif

    return RTOS_OK;
}

#if RTOS_CONFIG_PERF_HOTPATH_STATS
typedef struct perf_window {
    uint32_t sequence;
    uint32_t cycles;
    uint32_t idle;
    uint32_t ticks;
    uint32_t switches;
    uint32_t latency_sum;
    uint32_t latency_max;
} perf_window_t;

/* 窗口序号独立于硬件计数器。即使两个采样落在同一 Tick，仍能识别过期发布。 */
static uint32_t s_window_sequence;

static uint32_t perf_get_running_slice(const rtos_tcb_t *tcb, uint32_t now)
{
    if (tcb != NULL && tcb == rtos_kernel.current_tcb) {
        return now - rtos_kernel.perf_last_switch_cycle;
    }

    return 0U;
}

static void perf_set_window_base(uint32_t now, uint32_t idle_cycles)
{
    ++s_window_sequence;
    rtos_kernel.perf_window_switch_base = rtos_kernel.perf_switch_total;
    rtos_kernel.perf_window_cycle_base = now;
    rtos_kernel.perf_window_idle_base = idle_cycles;
    rtos_kernel.perf_window_tick_base = rtos_kernel.tick_count;
    rtos_kernel.perf_window_latency_sum = rtos_kernel.perf_latency_sum;
    rtos_kernel.perf_window_latency_cnt = rtos_kernel.perf_latency_count;

    /* 把未切出的尾段计入基准，不改变切换钩子维护的累计值。 */
    const uint32_t count = s_task_count;

    for (uint32_t i = 0U; i < count; ++i) {
        rtos_tcb_t *const task = s_task_registry[i];

        task->perf_window_run_base = task->perf_run_cycles + perf_get_running_slice(task, now);
    }
}

/* 允许一次跨零点的模差。用 Tick 多放宽一拍，排除可能跨过完整 DWT 周期的窗口。 */
static bool perf_window_valid(uint32_t cycles, uint32_t ticks, uint32_t frequency)
{
#if RTOS_CONFIG_PERF_USE_DWT
    const uint64_t upper = ((uint64_t)ticks + 1U) * frequency;

    return cycles != 0U && frequency != 0U &&
           upper < (UINT64_C(1) << 32U) * RTOS_CONFIG_TICK_RATE_HZ;
#else
    (void)ticks;
    (void)frequency;

    return cycles != 0U;
#endif
}

static void perf_capture_window(perf_window_t *window, rtos_perf_system_t *stats)
{
    const uint32_t now = rtos_perf_get_cycles();
    const uint32_t idle = rtos_kernel.perf_idle_cycles +
                          perf_get_running_slice(rtos_kernel.idle_tcb, now);

    /* 计数器按 32 位回绕，所有差值属于同一个受保护的采样时刻。 */
    window->cycles = now - rtos_kernel.perf_window_cycle_base;
    window->idle = idle - rtos_kernel.perf_window_idle_base;
    window->ticks = stats->uptime_ticks - rtos_kernel.perf_window_tick_base;
    window->latency_max = rtos_kernel.perf_latency_max;
    window->latency_sum = rtos_kernel.perf_latency_sum - rtos_kernel.perf_window_latency_sum;
    stats->total_switches = rtos_kernel.perf_switch_total;
    window->switches = stats->total_switches - rtos_kernel.perf_window_switch_base;
    stats->sched_latency_count = rtos_kernel.perf_latency_count -
                                 rtos_kernel.perf_window_latency_cnt;

    perf_set_window_base(now, idle);
    window->sequence = s_window_sequence;
}

static void perf_finish_window(const perf_window_t *window, rtos_perf_system_t *stats)
{
    const uint32_t frequency = stats->cpu_freq_hz;
    const uint32_t samples = stats->sched_latency_count;

    stats->cpu_usage_x100 = 0U;
    stats->idle_usage_x100 = 0U;
    stats->switch_rate = 0U;
    stats->sched_latency_avg_us = 0U;
    if (window->idle <= window->cycles &&
        perf_window_valid(window->cycles, window->ticks, frequency)) {
        const uint32_t busy = window->cycles - window->idle;

        stats->cpu_usage_x100 = (uint32_t)((uint64_t)busy * 10000U / window->cycles);
        stats->idle_usage_x100 = 10000U - stats->cpu_usage_x100;
        stats->valid_flags |= RTOS_PERF_VALID_CPU;
    }

    if (window->ticks != 0U) {
        const uint64_t scaled = (uint64_t)window->switches * RTOS_CONFIG_TICK_RATE_HZ;

        stats->switch_rate = (uint32_t)(scaled / window->ticks);
    }

    if (samples != 0U) {
        stats->sched_latency_avg_us = perf_to_us(window->latency_sum / samples, frequency);
    }

    stats->sched_latency_max_us = perf_to_us(window->latency_max, frequency);

    /* 换算期间允许高优先级任务查询或复位。过期快照只交还给原调用者。 */
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();

    if (window->sequence == s_window_sequence) {
        rtos_kernel.perf_cpu_usage_x100 = stats->cpu_usage_x100;
        rtos_kernel.perf_switch_rate = stats->switch_rate;
        rtos_kernel.perf_latency_avg_us = stats->sched_latency_avg_us;
        rtos_kernel.perf_latency_max_us = stats->sched_latency_max_us;
    }

    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
}
#endif

void rtos_perf_reset(void)
{
    RTOS_ASSERT_ISR_OK();
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    RTOS_PORT_ENTER_CRITICAL();
    const uint32_t now = rtos_perf_get_cycles();
    const uint32_t idle = rtos_kernel.perf_idle_cycles +
                          perf_get_running_slice(rtos_kernel.idle_tcb, now);

    perf_set_window_base(now, idle);
    RTOS_PORT_EXIT_CRITICAL();
#endif
}

rtos_status_t rtos_perf_get_system(rtos_perf_system_t *stats)
{
    if (stats == NULL) {
        return RTOS_ERR_NULL;
    }

    RTOS_ASSERT_ISR_OK();
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();

    stats->uptime_ticks = rtos_kernel.tick_count;
    stats->task_count = s_task_count;
    stats->cpu_freq_hz = SystemCoreClock;
    stats->valid_flags = s_untracked_tasks == 0U ? RTOS_PERF_COMPLETE_TASKS : 0U;
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    perf_window_t window;

    perf_capture_window(&window, stats);
#endif
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);

    stats->tick_rate_hz = RTOS_CONFIG_TICK_RATE_HZ;
    stats->uptime_ms = (uint32_t)((uint64_t)stats->uptime_ticks * 1000U /
                                  RTOS_CONFIG_TICK_RATE_HZ);
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    perf_finish_window(&window, stats);
#else
    stats->cpu_usage_x100 = 0U;
    stats->idle_usage_x100 = 0U;
    stats->total_switches = 0U;
    stats->switch_rate = 0U;
    stats->sched_latency_avg_us = 0U;
    stats->sched_latency_max_us = 0U;
    stats->sched_latency_count = 0U;
#endif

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

/* 只读取栈底与有效的保存 SP 之间的完整栈字。越界按没有剩余空间处理。 */
static uint32_t perf_stack_limit(const rtos_tcb_t *task)
{
    const uintptr_t base = (uintptr_t)task->stack_base;
    const uintptr_t saved = (uintptr_t)task->top_of_stack;

    if (base == 0U || saved < base || (saved - base) % sizeof(rtos_stack_t) != 0U) {
        return 0U;
    }

    const uintptr_t words = (saved - base) / sizeof(rtos_stack_t);

    return words <= task->stack_size ? (uint32_t)words : 0U;
}

static uint32_t perf_stack_bytes(const rtos_tcb_t *task, uint32_t unused_words)
{
    const uint32_t bytes = unused_words * (uint32_t)sizeof(rtos_stack_t);

#if RTOS_CONFIG_MPU_STACK_GUARD
    /* 32 字节保护区及其向上对齐的空隙均不可用。 */
    const uintptr_t base = (uintptr_t)task->stack_base;
    const uint32_t reserved = (uint32_t)(((base + 31U) & ~(uintptr_t)31U) + 32U - base);

    return bytes > reserved ? bytes - reserved : 0U;
#else
    (void)task;

    return bytes;
#endif
}

static inline uint32_t perf_scan_words(const rtos_tcb_t *task, uint32_t start, uint32_t end)
{
#if RTOS_CONFIG_PERF_STACK_WATERMARK
    const rtos_stack_t *const stack = task->stack_base;

    /* 每组都按地址递增检查，首个非填充值之后的字不能算作可用空间。 */
    while (end - start >= 4U) {
        if (stack[start] != RTOS_INTERNAL_STACK_FILL_WORD) {
            return start;
        }
        if (stack[start + 1U] != RTOS_INTERNAL_STACK_FILL_WORD) {
            return start + 1U;
        }
        if (stack[start + 2U] != RTOS_INTERNAL_STACK_FILL_WORD) {
            return start + 2U;
        }
        if (stack[start + 3U] != RTOS_INTERNAL_STACK_FILL_WORD) {
            return start + 3U;
        }

        start += 4U;
    }

    while (start < end && stack[start] == RTOS_INTERNAL_STACK_FILL_WORD) {
        ++start;
    }

    return start;
#else
    (void)task;
    (void)start;

    return end;
#endif
}

rtos_status_t rtos_perf_scan_stack(uint32_t index, uint32_t task_id, uint32_t budget_words,
                                   uint32_t *cursor_words, uint32_t *free_bytes)
{
    if (cursor_words == NULL || free_bytes == NULL) {
        return RTOS_ERR_NULL;
    }

    if (budget_words == 0U || cursor_words == free_bytes ||
        index >= RTOS_CONFIG_PERF_TASK_REGISTRY_SIZE) {
        return RTOS_ERR_PARAM;
    }

    if (RTOS_PORT_IN_ISR()) {
        return RTOS_ERR_ISR;
    }

    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    const rtos_tcb_t *const task = index < s_task_count ? s_task_registry[index] : NULL;

    if (task == NULL || task->task_id != task_id || task->state == RTOS_TASK_INITIALIZING) {
        RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
        return RTOS_ERR_DELETED;
    }

    if (*cursor_words > task->stack_size) {
        RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
        return RTOS_ERR_PARAM;
    }

    /* 若保存的 SP 向栈底移动，先收紧上界。预算可以是 UINT32_MAX。 */
    const uint32_t limit = perf_stack_limit(task);
    const uint32_t start = *cursor_words < limit ? *cursor_words : limit;
    const uint32_t end = budget_words < limit - start ? start + budget_words : limit;
    const uint32_t unused = perf_scan_words(task, start, end);

    if (unused == end && end < limit) {
        *cursor_words = end;
        RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
        return RTOS_ERR_BUSY;
    }

    *free_bytes = perf_stack_bytes(task, unused);
    *cursor_words = 0U;
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);

    return RTOS_OK;
}

typedef struct perf_sample {
    uint32_t now;
    uint32_t window;
    bool valid_cpu;
} perf_sample_t;

static perf_sample_t perf_sample_locked(void)
{
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    const uint32_t now = rtos_perf_get_cycles();
    const uint32_t window = now - rtos_kernel.perf_window_cycle_base;
    const uint32_t ticks = rtos_kernel.tick_count - rtos_kernel.perf_window_tick_base;
    const bool is_valid = perf_window_valid(window, ticks, SystemCoreClock);

    return (perf_sample_t){now, window, is_valid};
#else
    return (perf_sample_t){0};
#endif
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
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    const uint32_t run = tcb->perf_run_cycles + perf_get_running_slice(tcb, sample->now);

    stats->run_cycles = run;
    stats->cpu_usage_x100 = sample->valid_cpu ? run - tcb->perf_window_run_base : 0U;
#else
    stats->run_cycles = 0U;
    stats->cpu_usage_x100 = 0U;
#endif

    stats->task_id = tcb->task_id;
    (void)memcpy(stats->name, tcb->name, sizeof(stats->name));
    stats->priority = tcb->priority;
    stats->state = tcb->state;
    stats->switch_count = tcb->switch_count;
    stats->valid_flags = sample->valid_cpu ? RTOS_PERF_VALID_CPU : 0U;
    stats->stack_total_bytes = tcb->stack_size * (uint32_t)sizeof(rtos_stack_t);
    if (include_stack) {
        const uint32_t limit = perf_stack_limit(tcb);
        const uint32_t unused = perf_scan_words(tcb, 0U, limit);

        stats->stack_free_bytes = perf_stack_bytes(tcb, unused);
        stats->stack_used_bytes = stats->stack_total_bytes - stats->stack_free_bytes;
        stats->valid_flags |= RTOS_PERF_VALID_STACK;
    } else {
        stats->stack_used_bytes = 0U;
        stats->stack_free_bytes = 0U;
    }
}

/* 只使用值拷贝，允许调度恢复后的任务删除和观察表重排。 */
static void perf_finish_task(rtos_perf_task_t *stats, uint32_t window)
{
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    const uint32_t cycles = stats->cpu_usage_x100;

    if (cycles != 0U) {
        stats->cpu_usage_x100 = cycles >= window ? 10000U :
            (uint32_t)(((uint64_t)cycles * 10000U) / window);
    }

    stats->run_time_us = rtos_perf_cycles_to_us(stats->run_cycles);
#else
    (void)window;
    stats->run_time_us = 0U;
#endif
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
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    return rtos_kernel.perf_cpu_usage_x100;
#else
    return 0U;
#endif
}

uint32_t rtos_perf_get_switch_rate(void)
{
#if RTOS_CONFIG_PERF_HOTPATH_STATS
    return rtos_kernel.perf_switch_rate;
#else
    return 0U;
#endif
}

#endif /* RTOS_CONFIG_USE_PERF_MONITOR */
