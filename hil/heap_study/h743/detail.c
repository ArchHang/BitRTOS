/** @file detail.c
 * @brief Time low-occupancy operations and individual fragment-recovery stages.
 *
 * Reuse the business fixture's cycle markers, alignment and live-payload checks.
 * Timing records exclude setup, integrity checks, capacity queries and UART output.
 */
#include "industry.c"

enum { DETAIL_FEW_ROUNDS = 256U, DETAIL_FEW_BLOCKS = 4U, DETAIL_STAMP_COUNT = 1024U };

typedef enum detail_phase {
    DETAIL_FIRST_MISS = 0,
    DETAIL_REPEAT_MISS,
    DETAIL_RECOVERY_FREE,
    DETAIL_RETRY_ALLOC,
    DETAIL_FINAL_FREE,
    DETAIL_PHASE_COUNT
} detail_phase_t;

static bool detail_begin(hib_result_t *result)
{
    HIB_CHECK(result, industry_heap_init());
    (void)memset(s_slots, 0, sizeof(s_slots));
    result->initial_largest = probe_largest();
    HIB_CHECK(result, result->initial_largest >= 64U && industry_heap_init());
    return true;
}

static bool detail_end(hib_result_t *result)
{
    result->restored_largest = probe_largest();
    HIB_CHECK(result, result->live == 0U && is_mask_clear());
    HIB_CHECK(result, result->restored_largest == result->initial_largest);
    return true;
}

static bool detail_empty(hib_sample_t *sample)
{
    for (uint32_t i = 0U; i < DETAIL_STAMP_COUNT; ++i) {
        const rtos_tick_t tick = rtos_sched_get_tick_count();
        const uint32_t start = DWT->CYCCNT;
        atomic_signal_fence(memory_order_seq_cst);
        atomic_signal_fence(memory_order_seq_cst);
        const uint32_t cycles = DWT->CYCCNT - start;
        if (!add_sample(sample, cycles, tick)) {
            return false;
        }
    }
    return true;
}

static bool detail_few(hib_result_t *result)
{
    const uint32_t sizes[] = {32U, 64U, 128U, 256U};
    HIB_CHECK(result, detail_begin(result));
    for (uint32_t round = 0U; round < DETAIL_FEW_ROUNDS; ++round) {
        for (uint32_t slot = 0U; slot < DETAIL_FEW_BLOCKS; ++slot) {
            const uint32_t size = sizes[(round + slot) % DETAIL_FEW_BLOCKS];
            HIB_CHECK(result, take_slot(result, slot, size, true));
            HIB_CHECK(result, s_slots[slot].address != NULL);
        }
        for (uint32_t slot = 0U; slot < DETAIL_FEW_BLOCKS; ++slot) {
            HIB_CHECK(result, release_slot(result, (round + slot) % DETAIL_FEW_BLOCKS, true));
        }
    }
    HIB_CHECK(result, result->samples[HIB_ALLOC].count == DETAIL_STAMP_COUNT);
    HIB_CHECK(result, result->samples[HIB_FREE].count == DETAIL_STAMP_COUNT);
    HIB_CHECK(result, result->samples[HIB_MISS].count == 0U);
    return detail_end(result);
}

static bool detail_create_holes(hib_result_t *result, uint32_t *tail_out)
{
    /* Use the business trace's 128 isolated holes and tail filler sizes. */
    for (uint32_t index = 0U; index < HIB_HOLES * 2U; index += 2U) {
        const uint32_t size = 24U + ((index / 2U) % 4U) * 8U;
        HIB_CHECK(result, take_slot(result, index, size, false) && s_slots[index].address != NULL);
        HIB_CHECK(result, take_slot(result, index + 1U, 80U, false)
                  && s_slots[index + 1U].address != NULL);
    }

    uint32_t tail = HIB_HOLES * 2U;
    const uint32_t tail_sizes[] = {256U, 32U};
    for (uint32_t group = 0U; group < 2U; ++group) {
        for (;;) {
            HIB_CHECK(result, tail < HIB_SLOTS - 1U);
            HIB_CHECK(result, take_slot(result, tail, tail_sizes[group], false));
            if (s_slots[tail].address == NULL) {
                break;
            }
            ++tail;
        }
    }
    for (uint32_t index = 0U; index < HIB_HOLES * 2U; index += 2U) {
        HIB_CHECK(result, release_slot(result, index, false));
    }
    *tail_out = tail;
    return true;
}

static bool detail_fragment(hib_result_t *result, hib_sample_t *samples)
{
    uint32_t tail = 0U;
    HIB_CHECK(result, detail_begin(result) && detail_create_holes(result, &tail));
    HIB_CHECK(result, take_slot(result, tail, 80U, true) && s_slots[tail].address == NULL);
    samples[DETAIL_FIRST_MISS] = result->samples[HIB_MISS];
    result->samples[HIB_MISS] = (hib_sample_t){0};
    for (uint32_t attempt = 0U; attempt < 64U; ++attempt) {
        HIB_CHECK(result, take_slot(result, tail, 80U, true) && s_slots[tail].address == NULL);
    }
    samples[DETAIL_REPEAT_MISS] = result->samples[HIB_MISS];

    HIB_CHECK(result, release_slot(result, 1U, true));
    samples[DETAIL_RECOVERY_FREE] = result->samples[HIB_FREE];
    result->samples[HIB_FREE] = (hib_sample_t){0};
    HIB_CHECK(result, take_slot(result, tail, 80U, true) && s_slots[tail].address != NULL);
    samples[DETAIL_RETRY_ALLOC] = result->samples[HIB_ALLOC];
    HIB_CHECK(result, release_slot(result, tail, true));
    samples[DETAIL_FINAL_FREE] = result->samples[HIB_FREE];

    for (uint32_t slot = tail; slot != 0U; --slot) {
        if (s_slots[slot - 1U].address != NULL) {
            HIB_CHECK(result, release_slot(result, slot - 1U, false));
        }
    }
    return detail_end(result);
}

static void detail_print_sample(const char *name, const char *operation, const hib_sample_t *sample)
{
    (void)printf("H7HD|STAT|case=%s|op=%s|n=%lu|sum=%lu|min=%lu|max=%lu|ticks=%lu\r\n",
                 name, operation, (unsigned long)sample->count, (unsigned long)sample->sum,
                 (unsigned long)sample->min, (unsigned long)sample->max,
                 (unsigned long)sample->crossings);
}

static void detail_print_case(const char *name, const hib_result_t *result, bool is_passed)
{
    (void)printf("H7HD|CASE|case=%s|initial=%lu|restored=%lu|line=%lu|%s\r\n",
                 name, (unsigned long)result->initial_largest,
                 (unsigned long)result->restored_largest, (unsigned long)result->failure_line,
                 is_passed ? "PASS" : "FAIL");
}

void h743_heap_detail_run(void *argument);

/** @brief Measure the clock markers, low-occupancy heap and 128-hole recovery.
 * @param[in] argument Unused RTOS task argument.
 */
void h743_heap_detail_run(void *argument)
{
    (void)argument;
    const char *const names[DETAIL_PHASE_COUNT] = {
        "first_miss", "repeat_miss", "recovery_free", "retry_alloc", "final_free"
    };
    hib_sample_t empty = {0};
    hib_result_t few = {0};
    hib_result_t fragment = {0};
    hib_sample_t samples[DETAIL_PHASE_COUNT] = {0};
    (void)printf("H7HD|START|backend=%s|hz=%lu|budget=%u|cases=2\r\n",
                 INDUSTRY_STRING(INDUSTRY_BACKEND), (unsigned long)SystemCoreClock,
                 (unsigned int)HIB_CAPACITY);

    const bool is_empty_valid = detail_empty(&empty);
    const bool is_few_valid = detail_few(&few);
#if defined(INDUSTRY_HEAP_FINISH)
    industry_heap_finish();
#endif
    const bool is_fragment_valid = detail_fragment(&fragment, samples);
#if defined(INDUSTRY_HEAP_FINISH)
    industry_heap_finish();
#endif

    detail_print_sample("empty", "stamp", &empty);
    detail_print_sample("few", "alloc", &few.samples[HIB_ALLOC]);
    detail_print_sample("few", "free", &few.samples[HIB_FREE]);
    detail_print_case("few", &few, is_few_valid);
    for (uint32_t phase = 0U; phase < DETAIL_PHASE_COUNT; ++phase) {
        detail_print_sample("fragment", names[phase], &samples[phase]);
    }
    detail_print_case("fragment", &fragment, is_fragment_valid);
    const uint32_t failures = (uint32_t)!is_empty_valid + (uint32_t)!is_few_valid
                              + (uint32_t)!is_fragment_valid;
    (void)printf("H7HD|DONE|status=%u|checks=2|failures=%lu\r\n",
                 (unsigned int)(failures != 0U), (unsigned long)failures);
}
