/** @file stress.c
 * @brief Exercise H743 heap concurrency, exhaustion, recovery and malloc lock integration.
 *
 * Producers transfer payload ownership through RTOS queues. Consumers verify the full
 * payload before releasing it. The fixture's static task, queue and ledger storage is
 * independent of the allocator under test.
 */
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#if HEAP_NATIVE_LIBC
#include <errno.h>
#include <malloc.h>
#include <reent.h>
#endif

#include "stm32h7xx.h"

#include "industry_backend/adapter.h"
#if HEAP_NATIVE_LIBC
#include "newlib_runtime.h"
#endif
#include "rtos.h"

enum {
    NATIVE_ARENA_BYTES = 32U * 1024U,
    NATIVE_PRODUCERS = 2U,
    NATIVE_CONSUMERS = 2U,
    NATIVE_WORKERS = NATIVE_PRODUCERS + NATIVE_CONSUMERS,
    NATIVE_STACK_WORDS = 256U,
    NATIVE_QUEUE_DEPTH = 7U,
    NATIVE_ROUNDS = 2048U,
    NATIVE_LIVE_LIMIT = NATIVE_CONSUMERS * NATIVE_QUEUE_DEPTH + NATIVE_WORKERS,
    NATIVE_WORKER_TICKS = 2000U,
    NATIVE_COMPLETION_TICKS = 5000U,
    NATIVE_PRESSURE_SLOTS = 512U,
    NATIVE_PRESSURE_BYTES = 64U,
    NATIVE_MIN_BYTES = 8U,
    NATIVE_MAX_PAYLOAD = NATIVE_ARENA_BYTES - 8U,
    NATIVE_MIN_PRESSURE_BLOCKS = 420U,
    NATIVE_CHECKS = 4U
};

typedef struct native_packet {
    uint8_t *address;
    uint32_t size;
    uint32_t source;
    uint32_t sequence;
} native_packet_t;

typedef struct native_worker {
    uint32_t id;
    uint32_t count;
    uint32_t peer_progress;
} native_worker_t;

typedef struct native_pressure {
    uint32_t regular;
    uint32_t small;
    uint32_t failures;
    uint32_t recovered;
} native_pressure_t;

static rtos_tcb_t s_worker_tasks[NATIVE_WORKERS];
static _Alignas(RTOS_CONFIG_STACK_ALIGNMENT)
    rtos_stack_t s_worker_stacks[NATIVE_WORKERS][NATIVE_STACK_WORDS];
static rtos_queue_t s_queues[NATIVE_CONSUMERS];
static native_packet_t s_queue_storage[NATIVE_CONSUMERS][NATIVE_QUEUE_DEPTH];
static native_packet_t s_live[NATIVE_LIVE_LIMIT];
static uint8_t *s_pressure[NATIVE_PRESSURE_SLOTS];
static rtos_sem_t s_completion;
static native_worker_t s_workers[NATIVE_WORKERS];
static _Atomic uint32_t s_progress[NATIVE_PRODUCERS];
static _Atomic uint32_t s_failure_line;
static uint32_t s_live_count;
static uint32_t s_peak_live;

static rtos_tcb_t s_probe_task;
static _Alignas(RTOS_CONFIG_STACK_ALIGNMENT) rtos_stack_t s_probe_stack[NATIVE_STACK_WORDS];
static rtos_sem_t s_probe_start;
static rtos_sem_t s_probe_done;
static _Atomic bool s_has_probe_run;
static _Atomic bool s_is_probe_ok;

static bool fail_at(uint32_t line)
{
    uint32_t first = 0U;
    (void)atomic_compare_exchange_strong(&s_failure_line, &first, line);
    return false;
}

static bool attach_reent(void)
{
#if HEAP_NATIVE_LIBC
    return heap_native_reent_attach();
#else
    return true;
#endif
}

static void detach_reent(void)
{
#if HEAP_NATIVE_LIBC
    heap_native_reent_detach();
#endif
}

static bool is_mask_clear(void)
{
    return (__get_BASEPRI() == 0U) && (__get_PRIMASK() == 0U)
           && (rtos_port_get_critical_nesting() == 0U);
}

static bool is_arena_range(const void *address, uint32_t size)
{
    const uintptr_t base = (uintptr_t)industry_heap_arena();
    const uintptr_t start = (uintptr_t)address;
    return (address != NULL) && ((start & 7U) == 0U) && (start >= base)
           && (size <= NATIVE_ARENA_BYTES) && (start - base <= NATIVE_ARENA_BYTES - size);
}

static bool register_packet(const native_packet_t *packet)
{
    const uintptr_t start = (uintptr_t)packet->address;
    uint32_t free_slot = NATIVE_LIVE_LIMIT;
    bool is_disjoint = true;
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    for (uint32_t i = 0U; i < NATIVE_LIVE_LIMIT; ++i) {
        if (s_live[i].address == NULL) {
            free_slot = i;
        } else {
            const uintptr_t other = (uintptr_t)s_live[i].address;
            if ((start < other + s_live[i].size) && (other < start + packet->size)) {
                is_disjoint = false;
            }
        }
    }
    const bool can_register = is_disjoint && (free_slot < NATIVE_LIVE_LIMIT);
    if (can_register) {
        s_live[free_slot] = *packet;
        ++s_live_count;
        if (s_live_count > s_peak_live) {
            s_peak_live = s_live_count;
        }
    }
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return can_register;
}

static bool unregister_packet(const native_packet_t *packet)
{
    bool is_found = false;
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    for (uint32_t i = 0U; i < NATIVE_LIVE_LIMIT; ++i) {
        if ((s_live[i].address == packet->address) && (s_live[i].source == packet->source)
            && (s_live[i].sequence == packet->sequence) && (s_live[i].size == packet->size)) {
            s_live[i].address = NULL;
            --s_live_count;
            is_found = true;
            break;
        }
    }
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return is_found;
}

static uint8_t payload_byte(const native_packet_t *packet, uint32_t offset)
{
    return (uint8_t)(packet->source * 53U + packet->sequence * 17U + offset * 13U);
}

static bool check_payload(const native_packet_t *packet)
{
    if (!is_arena_range(packet->address, packet->size)) {
        return false;
    }
    for (uint32_t i = 0U; i < packet->size; ++i) {
        if (packet->address[i] != payload_byte(packet, i)) {
            return false;
        }
    }
    return true;
}

static bool send_packet(uint32_t source, uint32_t sequence)
{
    static const uint32_t sizes[] = {24U, 40U, 64U, 96U, 128U, 256U, 512U, 1024U};
    const uint32_t size = sizes[(sequence * 3U + source) % 8U];
    native_packet_t packet = {industry_heap_alloc(size), size, source, sequence};
    if (!is_arena_range(packet.address, size) || !is_mask_clear()
        || !register_packet(&packet)) {
        return fail_at(__LINE__);
    }
    for (uint32_t i = 0U; i < size; ++i) {
        packet.address[i] = payload_byte(&packet, i);
    }

    rtos_queue_t *const destination = &s_queues[sequence % NATIVE_CONSUMERS];
    if (rtos_queue_send(destination, &packet, NATIVE_WORKER_TICKS, RTOS_FALSE) != RTOS_OK) {
        if (unregister_packet(&packet)) {
            industry_heap_free(packet.address);
        }
        return fail_at(__LINE__);
    }
    return true;
}

static bool produce(native_worker_t *worker)
{
    const uint32_t peer = (worker->id + 1U) % NATIVE_PRODUCERS;
    for (uint32_t sequence = 0U; sequence < NATIVE_ROUNDS; ++sequence) {
        if (!send_packet(worker->id, sequence)) {
            return false;
        }
        ++worker->count;
        atomic_store(&s_progress[worker->id], worker->count);
        const uint32_t peer_count = atomic_load(&s_progress[peer]);
        if ((peer_count > 0U) && (peer_count < NATIVE_ROUNDS)) {
            ++worker->peer_progress;
        }
        if ((sequence % 32U) == 0U) {
            rtos_task_delay(1U);
        }
    }
    return true;
}

static bool consume(native_worker_t *worker)
{
    const uint32_t lane = worker->id - NATIVE_PRODUCERS;
    uint32_t next[NATIVE_PRODUCERS] = {lane, lane};
    const uint32_t expected = NATIVE_PRODUCERS * NATIVE_ROUNDS / NATIVE_CONSUMERS;
    for (uint32_t index = 0U; index < expected; ++index) {
        native_packet_t packet = {0};
        if (rtos_queue_recv(&s_queues[lane], &packet, NATIVE_WORKER_TICKS) != RTOS_OK) {
            return fail_at(__LINE__);
        }
        if ((packet.source >= NATIVE_PRODUCERS) || (packet.sequence != next[packet.source])
            || !check_payload(&packet) || !unregister_packet(&packet)) {
            return fail_at(__LINE__);
        }
        next[packet.source] += NATIVE_CONSUMERS;
        industry_heap_free(packet.address);
        if (!is_mask_clear()) {
            return fail_at(__LINE__);
        }
        ++worker->count;
        if ((index % 16U) == 0U) {
            rtos_task_delay(1U);
        }
    }
    return true;
}

static void park_worker(void)
{
    for (;;) {
        rtos_task_delay(RTOS_WAIT_FOREVER);
    }
}

static void run_worker(void *argument)
{
    native_worker_t *const worker = argument;
    if (!attach_reent()) {
        (void)fail_at(__LINE__);
    } else {
        if (worker->id < NATIVE_PRODUCERS) {
            (void)produce(worker); /* On failure, the producer records the first failing line. */
        } else {
            (void)consume(worker); /* On failure, the consumer records the first failing line. */
        }
        detach_reent();
    }
    if (rtos_sem_give(&s_completion) != RTOS_OK) {
        (void)fail_at(__LINE__);
    }
    park_worker();
}

static bool run_concurrency(void)
{
    if (rtos_sem_init(&s_completion, 0U, NATIVE_WORKERS) != RTOS_OK) {
        return fail_at(__LINE__);
    }
    for (uint32_t i = 0U; i < NATIVE_CONSUMERS; ++i) {
        if (rtos_queue_init(&s_queues[i], s_queue_storage[i], (uint32_t)sizeof(native_packet_t),
                            NATIVE_QUEUE_DEPTH) != RTOS_OK) {
            return fail_at(__LINE__);
        }
    }

    uint32_t created = 0U;
    bool is_passed = true;
    for (uint32_t i = 0U; i < NATIVE_WORKERS; ++i) {
        const rtos_prio_t priority = (i < NATIVE_PRODUCERS) ? 9U : (rtos_prio_t)(5U + i);
        s_workers[i].id = i;
        const rtos_status_t status = rtos_task_create_static(&s_worker_tasks[i], s_worker_stacks[i],
            NATIVE_STACK_WORDS, run_worker, &s_workers[i], priority, "heap-worker");
        if (status != RTOS_OK) {
            is_passed = fail_at(__LINE__);
            break;
        }
        ++created;
    }
    for (uint32_t i = 0U; i < created; ++i) {
        if (rtos_sem_take(&s_completion, NATIVE_COMPLETION_TICKS) != RTOS_OK) {
            is_passed = fail_at(__LINE__);
            break;
        }
    }
    for (uint32_t i = 0U; i < created; ++i) {
        if (rtos_task_delete(&s_worker_tasks[i]) != RTOS_OK) {
            is_passed = fail_at(__LINE__);
        }
    }

    const uint32_t expected = NATIVE_PRODUCERS * NATIVE_ROUNDS / NATIVE_CONSUMERS;
    for (uint32_t i = 0U; i < NATIVE_WORKERS; ++i) {
        const uint32_t count = (i < NATIVE_PRODUCERS) ? NATIVE_ROUNDS : expected;
        if ((s_workers[i].count != count)
            || ((i < NATIVE_PRODUCERS) && (s_workers[i].peer_progress == 0U))) {
            is_passed = fail_at(__LINE__);
        }
    }
    for (uint32_t i = 0U; i < NATIVE_CONSUMERS; ++i) {
        if (rtos_queue_get_count(&s_queues[i]) != 0U) {
            is_passed = fail_at(__LINE__);
        }
    }
    if ((s_live_count != 0U) || (s_peak_live <= 1U) || !is_mask_clear()) {
        is_passed = fail_at(__LINE__);
    }
    return is_passed && (atomic_load(&s_failure_line) == 0U);
}

static bool fill_pressure_slot(uint32_t index, uint32_t size)
{
    uint8_t *const address = industry_heap_alloc(size);
    if (address == NULL) {
        return false;
    }
    if (!is_arena_range(address, size) || !is_mask_clear()) {
        return fail_at(__LINE__);
    }
    s_pressure[index] = address;
    for (uint32_t offset = 0U; offset < size; ++offset) {
        address[offset] = (uint8_t)(index * 7U + offset);
    }
    return true;
}

static bool fill_to_failure(uint32_t size, uint32_t *used, native_pressure_t *result)
{
    while (*used < NATIVE_PRESSURE_SLOTS) {
#if HEAP_NATIVE_LIBC
        errno = 0;
#endif
        if (!fill_pressure_slot(*used, size)) {
#if HEAP_NATIVE_LIBC
            if (errno != ENOMEM) {
                return fail_at(__LINE__);
            }
#endif
            ++result->failures;
            return is_mask_clear() && (atomic_load(&s_failure_line) == 0U);
        }
        ++*used;
    }
    return fail_at(__LINE__);
}

static bool check_pressure_blocks(uint32_t used, uint32_t regular)
{
    for (uint32_t index = 0U; index < used; ++index) {
        const uint32_t size = (index < regular) ? NATIVE_PRESSURE_BYTES : NATIVE_MIN_BYTES;
        for (uint32_t offset = 0U; offset < size; ++offset) {
            if (s_pressure[index][offset] != (uint8_t)(index * 7U + offset)) {
                return fail_at(__LINE__);
            }
        }
    }
    return true;
}

static bool check_full_capacity(void)
{
    void *const oversized = industry_heap_alloc(NATIVE_MAX_PAYLOAD + 8U);
    if (oversized != NULL) {
        industry_heap_free(oversized);
        return fail_at(__LINE__);
    }
    uint8_t *const block = industry_heap_alloc(NATIVE_MAX_PAYLOAD);
    if (!is_arena_range(block, NATIVE_MAX_PAYLOAD)) {
        return fail_at(__LINE__);
    }
    for (uint32_t offset = 0U; offset < NATIVE_MAX_PAYLOAD; ++offset) {
        block[offset] = (uint8_t)(offset * 13U + 3U);
    }
    bool is_intact = true;
    for (uint32_t offset = 0U; offset < NATIVE_MAX_PAYLOAD; ++offset) {
        if (block[offset] != (uint8_t)(offset * 13U + 3U)) {
            is_intact = fail_at(__LINE__);
            break;
        }
    }
    industry_heap_free(block);
    return is_intact && is_mask_clear();
}

static bool run_pressure(native_pressure_t *result)
{
    uint32_t used = 0U;
    if (!attach_reent()) {
        return fail_at(__LINE__);
    }
    bool is_passed = fill_to_failure(NATIVE_PRESSURE_BYTES, &used, result);
    result->regular = used;
    if (is_passed) {
        is_passed = fill_to_failure(NATIVE_MIN_BYTES, &used, result);
    }
    result->small = used - result->regular;
    if (result->regular < NATIVE_MIN_PRESSURE_BLOCKS) {
        is_passed = fail_at(__LINE__);
    }
    if (is_passed) {
        is_passed = check_pressure_blocks(used, result->regular);
    }
    if (is_passed) {
        const uint32_t released = result->regular / 2U;
        industry_heap_free(s_pressure[released]);
        s_pressure[released] = NULL;
        if (!fill_pressure_slot(released, NATIVE_PRESSURE_BYTES)
            || !check_pressure_blocks(used, result->regular)) {
            is_passed = fail_at(__LINE__);
        } else {
            ++result->recovered;
        }
    }
    while (used != 0U) {
        --used;
        if (s_pressure[used] != NULL) {
            industry_heap_free(s_pressure[used]);
            s_pressure[used] = NULL;
        }
    }
    detach_reent();
    return is_passed && is_mask_clear();
}

static bool check_failure_isolation(void)
{
#if HEAP_NATIVE_LIBC
    errno = 0;
#endif
    void *const rejected = industry_heap_alloc(2U * NATIVE_ARENA_BYTES);
    if (rejected != NULL) {
        industry_heap_free(rejected);
        return false;
    }
#if HEAP_NATIVE_LIBC
    return errno == ENOMEM;
#else
    return true;
#endif
}

static void run_lock_probe(void *argument)
{
    (void)argument;
    bool is_ok = false;
    if (attach_reent()) {
        if (rtos_sem_take(&s_probe_start, NATIVE_WORKER_TICKS) == RTOS_OK) {
            atomic_store(&s_has_probe_run, true);
            is_ok = check_failure_isolation();
            void *const block = industry_heap_alloc(128U);
            is_ok = is_ok && is_arena_range(block, 128U);
            industry_heap_free(block);
        }
        detach_reent();
    }
    atomic_store(&s_is_probe_ok, is_ok && is_mask_clear());
    if (rtos_sem_give(&s_probe_done) != RTOS_OK) {
        (void)fail_at(__LINE__);
    }
    park_worker();
}

static uint32_t enter_malloc_lock(void)
{
#if HEAP_NATIVE_LIBC
    __malloc_lock(_REENT);
    return 0U;
#else
    return RTOS_PORT_ENTER_LOCAL_CRITICAL();
#endif
}

static void exit_malloc_lock(uint32_t mask)
{
#if HEAP_NATIVE_LIBC
    (void)mask;
    __malloc_unlock(_REENT);
#else
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
#endif
}

static bool test_locked_preemption(void)
{
    const uint32_t outer = enter_malloc_lock();
    const uint32_t inner = enter_malloc_lock();
    void *const block = industry_heap_alloc(96U);
    const bool is_in_range = is_arena_range(block, 96U);
    industry_heap_free(block);
#if HEAP_NATIVE_LIBC
    /* The successful call above can legally have changed errno. Isolate the switch check. */
    errno = EAGAIN;
#endif
    const bool is_woken = rtos_sem_give(&s_probe_start) == RTOS_OK;
    const bool is_pending = (SCB->ICSR & SCB_ICSR_PENDSVSET_Msk) != 0U;
    const bool is_masked_twice = (__get_BASEPRI() == RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)
                                && !atomic_load(&s_has_probe_run);
    exit_malloc_lock(inner);
    const bool is_masked_once = (__get_BASEPRI() == RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY)
                               && !atomic_load(&s_has_probe_run);
    exit_malloc_lock(outer);
    return is_in_range && is_woken && is_pending && is_masked_twice && is_masked_once;
}

static bool check_break_limits(void)
{
#if HEAP_NATIVE_LIBC
    const size_t committed = heap_native_committed();
    const size_t high_water = heap_native_high_water();
    void *const old_break = _sbrk(0);
    struct _reent *const context = _REENT;
    errno = 0;
    const bool low_rejected = (_sbrk_r(context, PTRDIFF_MIN) == (void *)-1) && (errno == ENOMEM);
    errno = 0;
    const bool high_rejected = (_sbrk_r(context, (ptrdiff_t)NATIVE_ARENA_BYTES + 1) == (void *)-1)
                               && (errno == ENOMEM);
    const uintptr_t base = (uintptr_t)industry_heap_arena();
    return low_rejected && high_rejected && (old_break == _sbrk(0))
           && ((uintptr_t)old_break == base + committed) && (heap_native_committed() == committed)
           && (committed <= high_water) && (high_water <= NATIVE_ARENA_BYTES)
           && (heap_native_growth_count() > 0U);
#else
    return true;
#endif
}

static bool run_lock_test(void)
{
    if ((rtos_sem_init(&s_probe_start, 0U, 1U) != RTOS_OK)
        || (rtos_sem_init(&s_probe_done, 0U, 1U) != RTOS_OK) || !attach_reent()) {
        return fail_at(__LINE__);
    }
    if (rtos_task_create_static(&s_probe_task, s_probe_stack, NATIVE_STACK_WORDS,
                                run_lock_probe, NULL, 2U, "heap-lock-probe") != RTOS_OK) {
        detach_reent();
        return fail_at(__LINE__);
    }
    const bool is_deferred = test_locked_preemption();
    const bool is_finished = rtos_sem_take(&s_probe_done, NATIVE_WORKER_TICKS) == RTOS_OK;
#if HEAP_NATIVE_LIBC
    const bool is_errno_preserved = errno == EAGAIN;
#else
    const bool is_errno_preserved = true;
#endif
    const bool are_break_limits_valid = check_break_limits();
    detach_reent();
    const bool is_deleted = rtos_task_delete(&s_probe_task) == RTOS_OK;
    if (!is_deferred || !is_finished || !is_errno_preserved || !are_break_limits_valid
        || !is_deleted || !atomic_load(&s_is_probe_ok) || !is_mask_clear()) {
        return fail_at(__LINE__);
    }
    return true;
}

static void print_check(const char *name, bool is_passed, uint32_t *failures)
{
    if (!is_passed) {
        ++*failures;
    }
    /* UART output is for acceptance only. The runner rejects a missing or truncated record. */
    (void)printf("H7NS|CASE|case=%s|line=%lu|%s\r\n", name,
                 (unsigned long)atomic_load(&s_failure_line), is_passed ? "PASS" : "FAIL");
}

void h743_heap_native_stress_run(void *argument);

/** @brief Run the native allocation integration tests from the H743 supervisor task.
 * @param[in] argument Unused RTOS task argument.
 */
void h743_heap_native_stress_run(void *argument)
{
    (void)argument;
    native_pressure_t initial = {0};
    native_pressure_t repeated = {0};
    uint32_t failures = 0U;
    const bool is_ready = industry_heap_init();
    (void)printf("H7NS|START|workers=%u|rounds=%u|budget=%u|libc=%u\r\n",
                 (unsigned int)NATIVE_WORKERS, (unsigned int)NATIVE_ROUNDS,
                 (unsigned int)NATIVE_ARENA_BYTES, (unsigned int)HEAP_NATIVE_LIBC);
    const bool is_concurrency_ok = is_ready && run_concurrency();
    print_check("concurrent", is_concurrency_ok, &failures);
    (void)printf("H7NS|CONCURRENT|alloc=%lu|cross_free=%lu|peak_live=%lu|producer_overlap=%lu"
                 "|consumer0=%lu|consumer1=%lu\r\n",
                 (unsigned long)(s_workers[0].count + s_workers[1].count),
                 (unsigned long)(s_workers[2].count + s_workers[3].count),
                 (unsigned long)s_peak_live,
                 (unsigned long)(s_workers[0].peer_progress + s_workers[1].peer_progress),
                 (unsigned long)s_workers[2].count, (unsigned long)s_workers[3].count);

    const bool is_exhausted = is_concurrency_ok && run_pressure(&initial);
    print_check("exhaustion", is_exhausted, &failures);
    /* Coalescing may change how many blocks of each size the next sweep takes. */
    const bool is_recovered = is_exhausted && check_full_capacity() && run_pressure(&repeated)
        && check_full_capacity() && (initial.failures == 2U) && (repeated.failures == 2U)
        && (initial.recovered == 1U) && (repeated.recovered == 1U);
    print_check("recovery", is_recovered, &failures);
    (void)printf("H7NS|PRESSURE|blocks=%lu|small=%lu|repeat_blocks=%lu|repeat_small=%lu"
                 "|failures=%lu|retries=%lu|restored=%lu\r\n",
                 (unsigned long)initial.regular, (unsigned long)initial.small,
                 (unsigned long)repeated.regular, (unsigned long)repeated.small,
                 (unsigned long)(initial.failures + repeated.failures),
                 (unsigned long)(initial.recovered + repeated.recovered),
                 (unsigned long)(is_recovered ? NATIVE_MAX_PAYLOAD : 0U));

    const bool is_lock_ok = is_concurrency_ok && run_lock_test();
    print_check("port_lock", is_lock_ok, &failures);
    (void)printf("H7NS|LOCK|probe=%u|nested=%u|errno_checked=%u|sbrk_bounds=%u\r\n",
                 (unsigned int)atomic_load(&s_has_probe_run), (unsigned int)is_lock_ok,
                 (unsigned int)(is_lock_ok && HEAP_NATIVE_LIBC),
                 (unsigned int)(is_lock_ok && HEAP_NATIVE_LIBC));
#if HEAP_NATIVE_LIBC
    (void)printf("H7NS|SBRK|committed=%lu|high_water=%lu|growth_calls=%lu\r\n",
                 (unsigned long)heap_native_committed(), (unsigned long)heap_native_high_water(),
                 (unsigned long)heap_native_growth_count());
#endif
    (void)printf("H7NS|DONE|status=%u|checks=%u|failures=%lu\r\n",
                 (unsigned int)(failures != 0U), (unsigned int)NATIVE_CHECKS,
                 (unsigned long)failures);
}
