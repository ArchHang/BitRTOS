/**
 * @file review_ipc.c
 * @brief F446 任务观察表溢出、同刻互斥超时和固定池释放回归。
 * @details 使用真实 SysTick。DWT 的 API 区间含抢占，Tick 探针只包围内核处理。
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "hil_target.h"

#include "rtos.h"
#if defined(RTOS_HIL_REVIEW_WITNESS)
#include "review_serial.h"
#endif

extern void review_check(const char *name, bool passed);
void review_ipc_prestart(void);
void review_ipc(void);
void __real_rtos_sched_tick(void);
void __wrap_rtos_sched_tick(void);

enum {
    REVIEW_TASKS = RTOS_CONFIG_PERF_TASK_REGISTRY_SIZE,
    REVIEW_STACK_WORDS = 192U,
    REVIEW_WAITERS = 8U,
    REVIEW_BLOCKS = 65U,
    REVIEW_SAMPLES = 32U,
    REVIEW_TICK_SAMPLES = 8U,
    REVIEW_LEAD_TICKS = 6U,
};

static rtos_tcb_t s_tasks[REVIEW_TASKS];
static _Alignas(8) rtos_stack_t s_stacks[REVIEW_TASKS][REVIEW_STACK_WORDS];
static rtos_perf_task_t s_rows[REVIEW_TASKS];
static rtos_mutex_t s_lock;
static rtos_mempool_t s_pool;
static uint32_t s_blocks[REVIEW_BLOCKS];
static bool s_startup_ok;
static rtos_tick_t s_deadline;
static rtos_status_t s_results[REVIEW_WAITERS];
static uint32_t s_tick_cycles;
static bool s_armed;

/** @brief 在初始化后、首次调度前验证无 owner 的调用必须失败。 */
void review_ipc_prestart(void)
{
    if (rtos_mutex_init(&s_lock) != RTOS_OK) {
        return;
    }

    const rtos_status_t take = rtos_mutex_take(&s_lock, RTOS_NO_WAIT);
    const bool is_intact = s_lock.owner == NULL && s_lock.recursion_count == 0U;
    const rtos_status_t give = rtos_mutex_give(&s_lock);
    const rtos_status_t cleanup = rtos_mutex_deinit(&s_lock);

    s_startup_ok = take == RTOS_ERR_SCHED && give == RTOS_ERR_SCHED && is_intact &&
                   cleanup == RTOS_OK;
}

/** @brief 仅在预定的互斥超时 Tick 内采样一次，保留原屏蔽状态。 */
void __wrap_rtos_sched_tick(void)
{
    if (!s_armed || rtos_kernel.tick_count + 1U != s_deadline) {
        __real_rtos_sched_tick();
        return;
    }

    const uint32_t start = DWT->CYCCNT;

    __real_rtos_sched_tick();
    s_tick_cycles = DWT->CYCCNT - start;
    s_armed = false;
}

static void burn_then_park(void *argument)
{
    if (argument != NULL) {
        const rtos_tick_t start = rtos_sched_get_tick_count();

        while (rtos_sched_get_tick_count() - start < 2U) {
            /* 让表外任务在前一个观察窗口有确定的非零运行量。 */
        }
    }

    for (;;) {
        rtos_task_delay(RTOS_WAIT_FOREVER);
    }
}

static bool remove_tasks(uint32_t count)
{
    bool is_clean = true;

    for (uint32_t i = 0U; i < count; ++i) {
        is_clean = rtos_task_delete(&s_tasks[i]) == RTOS_OK && is_clean;
    }

    return is_clean;
}

static void measure_snapshots(bool is_basic)
{
    bool passed = true;
    uint32_t total = 0U;

    for (uint32_t i = 0U; i < REVIEW_SAMPLES; ++i) {
        uint32_t count = 0U;
        rtos_status_t status;
        const uint32_t start = DWT->CYCCNT;

#ifdef RTOS_REVIEW_FIXED
        if (is_basic) {
            status = rtos_perf_get_all_tasks_basic(s_rows, REVIEW_TASKS, &count);
        } else
#endif
        {
            status = rtos_perf_get_all_tasks(s_rows, REVIEW_TASKS, &count);
        }

        total += DWT->CYCCNT - start;
        passed = passed && status == RTOS_OK && count == REVIEW_TASKS;
    }

    for (uint32_t i = 0U; i < REVIEW_TASKS; ++i) {
        const rtos_tcb_t *task = rtos_perf_task_at(i);
        const rtos_perf_task_t *row = &s_rows[i];

        passed = passed && task != NULL && row->task_id == task->task_id &&
                 row->stack_total_bytes == task->stack_size * sizeof(rtos_stack_t) &&
                 row->cpu_usage_x100 <= 10000U;
        if (is_basic) {
            passed = passed && row->stack_used_bytes == 0U && row->stack_free_bytes == 0U;
        } else {
            passed = passed && row->stack_used_bytes + row->stack_free_bytes ==
                               row->stack_total_bytes;
        }
#ifdef RTOS_REVIEW_FIXED
        passed = passed && (((row->valid_flags & RTOS_PERF_VALID_STACK) != 0U) != is_basic);
#endif
    }

    (void)printf("RIPC|snapshot|basic=%u|rows=%u|n=%u|avg=%lu\r\n", (unsigned int)is_basic,
                 (unsigned int)REVIEW_TASKS, (unsigned int)REVIEW_SAMPLES,
                 (unsigned long)(total / REVIEW_SAMPLES));
    review_check(is_basic ? "basic_rows" : "full_rows", passed);
}

static void check_observer_overflow(void)
{
    rtos_tcb_t *const target = &s_tasks[REVIEW_TASKS - 1U];
    uint32_t count = 0U;

    for (; count < REVIEW_TASKS; ++count) {
        void *arg = &s_tasks[count] == target ? target : NULL;

        if (rtos_task_create_static(&s_tasks[count], s_stacks[count], REVIEW_STACK_WORDS,
                                    burn_then_park, arg, 12U, "overflow") != RTOS_OK) {
            break;
        }
    }

    rtos_task_delay(8U);
    bool outside = count == REVIEW_TASKS && rtos_perf_task_registry_count() == REVIEW_TASKS;

    for (uint32_t i = 0U; i < REVIEW_TASKS; ++i) {
        outside = outside && rtos_perf_task_at(i) != target;
    }

    rtos_perf_task_t before = {0};
    rtos_perf_task_t after = {0};
    const bool ready = outside && target->state == RTOS_TASK_BLOCKED &&
                       rtos_perf_get_task(target, &before) == RTOS_OK && before.run_cycles > 0U;

    rtos_perf_reset();
    rtos_task_delay(5U);
    bool valid = ready && rtos_perf_get_task(target, &after) == RTOS_OK &&
                 after.task_id == target->task_id && after.run_cycles == before.run_cycles &&
                 after.cpu_usage_x100 == 0U;

#ifdef RTOS_REVIEW_FIXED
    rtos_perf_system_t system;

    valid = valid && (after.valid_flags & RTOS_PERF_VALID_CPU) == 0U &&
            rtos_perf_get_system(&system) == RTOS_OK &&
            (system.valid_flags & RTOS_PERF_COMPLETE_TASKS) == 0U;
#endif
    (void)printf("RIPC|outside|before=%lu|after=%lu|busy_x100=%lu\r\n",
                 (unsigned long)before.run_cycles, (unsigned long)after.run_cycles,
                 (unsigned long)after.cpu_usage_x100);
    review_check("outside_fixture", ready);
    review_check("outside_cpu", valid);
    measure_snapshots(false);
#ifdef RTOS_REVIEW_FIXED
    measure_snapshots(true);
#endif
    review_check("outside_cleanup", remove_tasks(count));
}

static void wait_for_lock(void *argument)
{
    rtos_status_t *const result = argument;
    const rtos_tick_t remaining = s_deadline - rtos_sched_get_tick_count();

    *result = remaining > 0U && remaining <= REVIEW_LEAD_TICKS
                  ? rtos_mutex_take(&s_lock, remaining) : RTOS_ERR_PARAM;

    for (;;) {
        rtos_task_delay(RTOS_WAIT_FOREVER);
    }
}

static bool measure_expiry(void)
{
    uint32_t count = 0U;

    rtos_task_delay(1U);
    s_deadline = rtos_sched_get_tick_count() + REVIEW_LEAD_TICKS;
    for (; count < REVIEW_WAITERS; ++count) {
        s_results[count] = RTOS_ERR_PARAM;
        if (rtos_task_create_static(&s_tasks[count], s_stacks[count], REVIEW_STACK_WORDS,
                                    wait_for_lock, &s_results[count], REVIEW_WAITERS - count,
                                    "expire") != RTOS_OK) {
            break;
        }
    }

    RTOS_PORT_ENTER_CRITICAL();
    bool passed = count == REVIEW_WAITERS && rtos_task_get_priority(NULL) == 1U;

    for (uint32_t i = 0U; i < count; ++i) {
        passed = passed && s_tasks[i].wake_tick == s_deadline &&
                 s_tasks[i].blocked_on == &s_lock && s_tasks[i].state == RTOS_TASK_DELAYED;
    }

    s_tick_cycles = 0U;
    s_armed = passed;
    RTOS_PORT_EXIT_CRITICAL();
    rtos_task_delay(REVIEW_LEAD_TICKS + 1U);

    RTOS_PORT_ENTER_CRITICAL();
    passed = passed && !s_armed && s_tick_cycles > 0U && rtos_task_get_priority(NULL) == 9U &&
             s_lock.wait_head == NULL && s_lock.owner == rtos_task_get_current();
    s_armed = false;
    for (uint32_t i = 0U; i < count; ++i) {
        passed = passed && s_results[i] == RTOS_ERR_TIMEOUT;
    }
    RTOS_PORT_EXIT_CRITICAL();

    return remove_tasks(count) && passed;
}

static void check_expiry(void)
{
    if (rtos_mutex_init(&s_lock) != RTOS_OK) {
        review_check("expiry_init", false);
        return;
    }

    bool passed = rtos_mutex_take(&s_lock, RTOS_NO_WAIT) == RTOS_OK;
    uint32_t total = 0U;

    for (uint32_t i = 0U; i < REVIEW_TICK_SAMPLES && passed; ++i) {
        passed = measure_expiry();
        total += s_tick_cycles;
    }

    if (passed) {
        (void)printf("RIPC|expiry|waiters=%u|n=%u|avg=%lu\r\n", (unsigned int)REVIEW_WAITERS,
                     (unsigned int)REVIEW_TICK_SAMPLES,
                     (unsigned long)(total / REVIEW_TICK_SAMPLES));
    }

    review_check("expiry_donation", passed);
    review_check("expiry_release", rtos_mutex_give(&s_lock) == RTOS_OK);
    review_check("expiry_deinit", rtos_mutex_deinit(&s_lock) == RTOS_OK);
}

static void measure_pool(bool is_indexed)
{
    bool passed = true;
    uint32_t total = 0U;

    for (uint32_t i = 0U; i < REVIEW_SAMPLES; ++i) {
        void *const block = rtos_mempool_alloc(&s_pool);
        const uint32_t start = DWT->CYCCNT;
        const rtos_status_t status = rtos_mempool_free(&s_pool, block);

        total += DWT->CYCCNT - start;
        passed = passed && block != NULL && status == RTOS_OK &&
                 rtos_mempool_free(&s_pool, block) == RTOS_ERR_ALREADY &&
                 rtos_mempool_get_free(&s_pool) == REVIEW_BLOCKS;
    }

    (void)printf("RIPC|pool|indexed=%u|blocks=%u|n=%u|avg=%lu\r\n", (unsigned int)is_indexed,
                 (unsigned int)REVIEW_BLOCKS, (unsigned int)REVIEW_SAMPLES,
                 (unsigned long)(total / REVIEW_SAMPLES));
    review_check(is_indexed ? "indexed_pool" : "legacy_pool", passed);
}

#ifdef RTOS_REVIEW_FIXED
static rtos_status_t initialize_index(uint32_t *bitmap, uint32_t words)
{
    const rtos_mempool_index_t index = {.bitmap = bitmap, .word_count = words};

    return rtos_mempool_init_indexed(&s_pool, s_blocks, sizeof(s_blocks[0]), REVIEW_BLOCKS,
                                     &index);
}

static void check_index(void)
{
    static uint32_t bits[4] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
    bool rejected = initialize_index(bits, 2U) == RTOS_ERR_PARAM &&
                    initialize_index(s_blocks, 3U) == RTOS_ERR_PARAM &&
                    initialize_index((uint32_t *)&s_pool, 3U) == RTOS_ERR_PARAM &&
                    initialize_index(NULL, 3U) == RTOS_ERR_PARAM;

    review_check("pool_bitmap_reject", rejected && bits[0] == UINT32_MAX &&
                 s_pool.alloc_bitmap == NULL && s_pool.free_count == REVIEW_BLOCKS);
    if (initialize_index(bits, 4U) != RTOS_OK) {
        review_check("pool_bitmap_init", false);
        return;
    }

    bool passed = bits[0] == 0U && bits[1] == 0U && bits[2] == 0U && bits[3] == UINT32_MAX;

    measure_pool(true);
    for (uint32_t i = 0U; i < REVIEW_BLOCKS; ++i) {
        void *const block = rtos_mempool_alloc(&s_pool);

        passed = passed && block == &s_blocks[REVIEW_BLOCKS - 1U - i];
    }

    passed = passed && bits[0] == UINT32_MAX && bits[1] == UINT32_MAX && bits[2] == 1U &&
             rtos_mempool_alloc(&s_pool) == NULL &&
             rtos_mempool_free(&s_pool, (uint8_t *)s_blocks + 1U) == RTOS_ERR_PARAM &&
             rtos_mempool_free(&s_pool, bits) == RTOS_ERR_PARAM;
    for (uint32_t i = 0U; i < REVIEW_BLOCKS; ++i) {
        uint32_t *const block = &s_blocks[(i * 17U) % REVIEW_BLOCKS];

        passed = passed && rtos_mempool_free(&s_pool, block) == RTOS_OK &&
                 rtos_mempool_free(&s_pool, block) == RTOS_ERR_ALREADY;
    }

    review_check("pool_bitmap_edges", passed && bits[0] == 0U && bits[1] == 0U &&
                 bits[2] == 0U && bits[3] == UINT32_MAX && s_pool.free_count == REVIEW_BLOCKS);
    review_check("pool_legacy_reset",
                 rtos_mempool_init(&s_pool, s_blocks, sizeof(s_blocks[0]), REVIEW_BLOCKS) ==
                     RTOS_OK && s_pool.alloc_bitmap == NULL);
}

static void check_stat_window(void)
{
    rtos_perf_system_t system = {0};
    rtos_perf_task_t task = {0};
    uint32_t count = UINT32_MAX;

    review_check("basic_invalid",
                 rtos_perf_get_all_tasks_basic(NULL, 1U, &count) == RTOS_ERR_NULL &&
                 rtos_perf_get_all_tasks_basic(&task, 0U, &count) == RTOS_ERR_PARAM &&
                 count == UINT32_MAX);
    rtos_perf_reset();
    rtos_task_delay(2U);
    review_check("tracked_cpu",
                 rtos_perf_get_task(NULL, &task) == RTOS_OK &&
                 (task.valid_flags & RTOS_PERF_VALID_CPU) != 0U &&
                 rtos_perf_get_system(&system) == RTOS_OK &&
                 (system.valid_flags & RTOS_PERF_VALID_CPU) != 0U &&
                 (system.valid_flags & RTOS_PERF_COMPLETE_TASKS) != 0U);

    /* 仅注入观察窗口首拍，模拟超过 DWT 一圈的采样间隔，不改内核时间。 */
    RTOS_PORT_ENTER_CRITICAL();
    rtos_kernel.perf_window_tick_base = rtos_kernel.tick_count - 30000U;
    RTOS_PORT_EXIT_CRITICAL();
    review_check("long_window",
                 rtos_perf_get_task(NULL, &task) == RTOS_OK &&
                 (task.valid_flags & RTOS_PERF_VALID_CPU) == 0U &&
                 rtos_perf_get_system(&system) == RTOS_OK &&
                 (system.valid_flags & RTOS_PERF_VALID_CPU) == 0U);
}
#endif

/** @brief 由优先级 9 控制线程在独占测试阶段调用。 */
void review_ipc(void)
{
    review_check("prestart_owner", s_startup_ok);
#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_stage(REVIEW_SERIAL_OBSERVERS);
#endif
    check_observer_overflow();
#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_stage(REVIEW_SERIAL_EXPIRY);
#endif
    check_expiry();
#if defined(RTOS_HIL_REVIEW_WITNESS)
    review_serial_stage(REVIEW_SERIAL_POOL);
#endif
    if (rtos_mempool_init(&s_pool, s_blocks, sizeof(s_blocks[0]), REVIEW_BLOCKS) == RTOS_OK) {
        measure_pool(false);
    } else {
        review_check("legacy_pool_init", false);
    }

#ifdef RTOS_REVIEW_FIXED
    check_index();
    check_stat_window();
#endif
}
