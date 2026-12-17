/**
 * @file rtos_diag.c
 * @brief 单核有界诊断。写入、拷贝和换窗均使用原始局部屏蔽，避免自观测。
 */
#include "rtos_diag.h"

#if RTOS_CONFIG_USE_DIAG

#include <string.h>

#include "rtos_perf.h"
#include "rtos_port.h"
#include "rtos_sched.h"
#include "rtos_task.h"

typedef struct diag_interval {
    uint32_t depth;
    rtos_bool_t local;
    rtos_diag_critical_t sample;
} diag_interval_t;

static rtos_diag_report_t s_report;
static diag_interval_t s_interval;
static rtos_diag_event_t s_events[RTOS_CONFIG_DIAG_CAPACITY];

static inline uint32_t diag_now(void)
{
#if RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_DWT
    return rtos_perf_get_cycles();
#elif RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_CCOUNT
    uint32_t count;

    __asm volatile("rsr.ccount %0" : "=a"(count) :: "memory");

    return count;
#elif RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_BSP
    return rtos_diag_counter();
#else
    return rtos_kernel.tick_count;
#endif
}

static uint32_t diag_frequency(void)
{
#if RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_TICK
    return RTOS_CONFIG_TICK_RATE_HZ;
#elif RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_BSP
    return RTOS_CONFIG_DIAG_HZ;
#else
#if RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_DWT
    /* 只在工程明确启用 DWT 时检查 CYCCNTENA 和 NOCYCCNT。不接管调试器。 */
    const volatile uint32_t *ctrl = (const volatile uint32_t *)UINT32_C(0xe0001000);

    if ((*ctrl & UINT32_C(0x02000001)) != 1U) {
        return 0U;
    }
#endif
    return SystemCoreClock;
#endif
}

static inline uint16_t diag_irq(void)
{
#if RTOS_PORT_ESP
    return (uint16_t)rtos_port_isr_priority();
#else
    uint32_t exception;

    __asm volatile("mrs %0, ipsr" : "=r"(exception) :: "memory");

    return (uint16_t)exception;
#endif
}

static inline rtos_diag_actor_t diag_actor(void)
{
    const rtos_tcb_t *task = rtos_kernel.current_tcb;
    const rtos_diag_actor_t actor = {
        .task_id = task != NULL ? task->task_id : 0U,
        .epoch = task != NULL ? task->task_epoch : 0U,
        .irq = diag_irq(),
    };

    return actor;
}

static inline void diag_increment(uint32_t *value)
{
    if (*value != UINT32_MAX) {
        ++*value;
    }
}

/* 在 BASEPRI 端口上，采样位于短 PRIMASK 事务以外。只允许系统调用级 ISR。 */
uint32_t rtos_diag_lock(const char *file, uint32_t line, rtos_bool_t local)
{
    uint32_t saved;

    if (local != RTOS_FALSE) {
        saved = rtos_port_enter_local_critical();
    } else {
        rtos_port_enter_critical();
        saved = rtos_port_saved_mask;
    }

    if (s_report.running != RTOS_FALSE) {
        rtos_diag_critical_t *sample = &s_interval.sample;

        if (s_interval.depth == 0U) {
            if (RTOS_CONFIG_DIAG_CLOCK != RTOS_DIAG_CLOCK_TICK) {
                sample->start = diag_now();
                sample->file = file;
                sample->line = line;
                sample->actor = diag_actor();
            }

            sample->saved_mask = saved;
#if RTOS_CONFIG_USE_BASEPRI
            __asm volatile("mrs %0, primask" : "=r"(sample->primask) :: "memory");
#endif
            sample->depth = 1U;
            s_interval.local = local;
        }

        ++s_interval.depth;
        if (s_interval.depth > sample->depth) {
            sample->depth = s_interval.depth;
        }
    }

    return saved;
}

static void diag_finish_interval(void)
{
    rtos_diag_critical_t *sample = &s_interval.sample;
    rtos_diag_critical_t *stats = s_interval.local != RTOS_FALSE
                                      ? &s_report.local : &s_report.global;

    /* Tick 处理本身会在临界区内加一。不能据此给临界区计时或排名。 */
    if (RTOS_CONFIG_DIAG_CLOCK != RTOS_DIAG_CLOCK_TICK) {
        sample->maximum = diag_now() - sample->start;
        if (stats->count == 0U || sample->maximum > stats->maximum) {
            sample->count = stats->count;
            sample->over_limit = stats->over_limit;
            sample->pre_masked = stats->pre_masked;
            *stats = *sample;
        }
    }

    diag_increment(&stats->count);
    if (sample->saved_mask != 0U || sample->primask != 0U) {
        diag_increment(&stats->pre_masked);
    }

    if (s_report.limit != 0U && sample->maximum > s_report.limit) {
        diag_increment(&stats->over_limit);
    }
}

void rtos_diag_unlock(uint32_t saved, rtos_bool_t local)
{
    if (s_interval.depth != 0U) {
        --s_interval.depth;
        if (s_interval.depth == 0U) {
            diag_finish_interval();
        }
    }

    /* 先完成统计。恢复屏蔽后当前任务可能已被删除。 */
    if (local != RTOS_FALSE) {
        rtos_port_exit_local_critical(saved);
    } else {
        rtos_port_exit_critical();
    }
}

static rtos_status_t diag_start_locked(uint32_t limit)
{
    if (rtos_kernel.sched_state != RTOS_SCHED_RUNNING || rtos_port_crit_nest != 0U ||
        s_interval.depth != 0U) {
        return RTOS_ERR_SCHED;
    }

    if (s_report.running != RTOS_FALSE) {
        return RTOS_ERR_ALREADY;
    }

    if (s_report.session == UINT32_MAX) {
        return RTOS_ERR_OVERFLOW;
    }

    const uint32_t frequency = diag_frequency();

    if (frequency == 0U || limit > INT32_MAX ||
        (RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_TICK && limit != 0U)) {
        return RTOS_ERR_PARAM;
    }

    /* 换窗只清固定大小的汇总，旧记录由 session 和编号隔离。 */
    const uint32_t next = s_report.session + 1U;

    (void)memset(&s_report, 0, sizeof(s_report));
    s_report.session = next;
    s_report.source = RTOS_CONFIG_DIAG_CLOCK;
#if defined(__XTENSA__)
    s_report.mask_kind = RTOS_DIAG_INTLEVEL;
#elif defined(__riscv)
    s_report.mask_kind = RTOS_DIAG_MIE;
#elif RTOS_CONFIG_USE_BASEPRI
    s_report.mask_kind = RTOS_DIAG_BASEPRI;
#else
    s_report.mask_kind = RTOS_DIAG_PRIMASK;
#endif
    s_report.frequency_hz = frequency;
    s_report.tick_hz = RTOS_CONFIG_TICK_RATE_HZ;
    s_report.limit = limit;
    s_report.start_tick = rtos_kernel.tick_count;
    s_report.start = diag_now();
    s_report.running = RTOS_TRUE;

    return RTOS_OK;
}

rtos_status_t rtos_diag_start(uint32_t limit)
{
    if (RTOS_PORT_IN_ISR()) {
        return RTOS_ERR_ISR;
    }

    const uint32_t saved = rtos_port_enter_local_critical();
    uint32_t masked = saved;

#if RTOS_CONFIG_USE_BASEPRI
    uint32_t primask;

    __asm volatile("mrs %0, primask" : "=r"(primask) :: "memory");
    masked |= primask;
#endif
    const rtos_status_t result = masked != 0U ? RTOS_ERR_SCHED : diag_start_locked(limit);

    rtos_port_exit_local_critical(saved);

    return result;
}

static void diag_capture_end(rtos_diag_report_t *report)
{
    report->end = diag_now();
    report->end_tick = rtos_kernel.tick_count;
    if (report->frequency_hz != diag_frequency()) {
        report->clock_state = RTOS_DIAG_CHANGED;
    }
}

rtos_status_t rtos_diag_stop(void)
{
    if (RTOS_PORT_IN_ISR()) {
        return RTOS_ERR_ISR;
    }

    const uint32_t saved = rtos_port_enter_local_critical();

    if (s_report.running == RTOS_FALSE || s_interval.depth != 0U ||
        rtos_port_crit_nest != 0U) {
        rtos_port_exit_local_critical(saved);

        return RTOS_ERR_SCHED;
    }

    diag_capture_end(&s_report);
    s_report.running = RTOS_FALSE;
    rtos_port_exit_local_critical(saved);

    return RTOS_OK;
}

rtos_status_t rtos_diag_mark(uint16_t flow, uint32_t sequence, rtos_diag_stage_t stage,
                             rtos_status_t status)
{
    RTOS_ASSERT_ISR_OK();
    if (flow == 0U || stage < RTOS_DIAG_BEGIN || stage > RTOS_DIAG_DONE ||
        status < RTOS_ERR_BUSY || status > RTOS_OK ||
        (stage == RTOS_DIAG_IRQ && RTOS_PORT_IN_ISR() == RTOS_FALSE)) {
        return RTOS_ERR_PARAM;
    }

    const uint32_t saved = rtos_port_enter_local_critical();

    if (s_report.running == RTOS_FALSE) {
        rtos_port_exit_local_critical(saved);

        return RTOS_ERR_SCHED;
    }

    if (s_report.total == UINT32_MAX) {
        diag_increment(&s_report.rejected);
        rtos_port_exit_local_critical(saved);

        return RTOS_ERR_OVERFLOW;
    }

    /* 写完再发布。所有写者使用同一屏蔽级别，不在 IRQ 中输出或分配。 */
    rtos_diag_event_t *slot = &s_events[s_report.total % RTOS_CONFIG_DIAG_CAPACITY];

    slot->stamp = diag_now();
    slot->tick = rtos_kernel.tick_count;
    slot->sequence = sequence;
    slot->actor = diag_actor();
    slot->flow = flow;
    slot->stage = (uint8_t)stage;
    slot->status = (int8_t)status;
    ++s_report.total;
    if (s_report.total > RTOS_CONFIG_DIAG_CAPACITY) {
        ++s_report.overwritten;
    }

    rtos_port_exit_local_critical(saved);

    return RTOS_OK;
}

/* 锁外比较增量。容差取较慢时基的两个单位加 2%，两个计数均须在半圈内。 */
static rtos_diag_clock_state_t diag_check_clock(const rtos_diag_report_t *report)
{
    const uint32_t ticks = report->end_tick - report->start_tick;
    const uint32_t counts = report->end - report->start;

    if (report->clock_state == RTOS_DIAG_CHANGED) {
        return RTOS_DIAG_CHANGED;
    }

    const uint64_t expected = (uint64_t)ticks * report->frequency_hz;
    const uint64_t observed = (uint64_t)counts * report->tick_hz;

    if (ticks > INT32_MAX || counts > INT32_MAX ||
        expected > (uint64_t)INT32_MAX * report->tick_hz) {
        return RTOS_DIAG_RANGE;
    }

    if (report->source == RTOS_DIAG_CLOCK_TICK) {
        return RTOS_DIAG_COARSE;
    }

    /* 低频 BSP 在几个 Tick 内可能尚未加一，不能过早报停表。 */
    const uint32_t unit = report->frequency_hz > report->tick_hz
                              ? report->frequency_hz : report->tick_hz;

    if ((ticks == 0U && observed >= 8ULL * unit) ||
        (counts == 0U && expected >= 8ULL * unit)) {
        return RTOS_DIAG_STALLED;
    }

    if (expected < 8ULL * unit) {
        return RTOS_DIAG_SHORT;
    }

    const uint64_t difference = observed > expected ? observed - expected : expected - observed;

    return difference <= 2ULL * unit + expected / 50U
               ? RTOS_DIAG_MATCH : RTOS_DIAG_DRIFT;
}

rtos_status_t rtos_diag_snapshot(rtos_diag_report_t *report)
{
    if (report == NULL) {
        return RTOS_ERR_NULL;
    }

    if (RTOS_PORT_IN_ISR()) {
        return RTOS_ERR_ISR;
    }

    const uint32_t saved = rtos_port_enter_local_critical();

    if (s_report.session == 0U) {
        rtos_port_exit_local_critical(saved);

        return RTOS_ERR_SCHED;
    }

    *report = s_report;
    if (report->running != RTOS_FALSE) {
        diag_capture_end(report);
    }

    rtos_port_exit_local_critical(saved);
    report->clock_state = diag_check_clock(report);

    return RTOS_OK;
}

rtos_status_t rtos_diag_read(uint32_t session, uint32_t index, rtos_diag_event_t *event)
{
    if (event == NULL) {
        return RTOS_ERR_NULL;
    }

    if (RTOS_PORT_IN_ISR()) {
        return RTOS_ERR_ISR;
    }

    if (session == 0U || index == 0U) {
        return RTOS_ERR_PARAM;
    }

    const uint32_t saved = rtos_port_enter_local_critical();
    rtos_status_t status = RTOS_OK;

    if (session != s_report.session) {
        status = RTOS_ERR_DELETED;
    } else if (index <= s_report.overwritten) {
        status = RTOS_ERR_OVERFLOW;
    } else if (index > s_report.total) {
        status = RTOS_ERR_PARAM;
    } else {
        *event = s_events[(index - 1U) % RTOS_CONFIG_DIAG_CAPACITY];
    }

    rtos_port_exit_local_critical(saved);

    return status;
}

#endif /* RTOS_CONFIG_USE_DIAG */
