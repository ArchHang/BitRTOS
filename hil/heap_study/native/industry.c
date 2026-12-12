/** @file industry.c
 * @brief Replay the business traces with one continuous allocator lifetime per boot.
 */
#include "industry_backend/adapter.h"

#if HEAP_NATIVE_LIBC
#include "newlib_runtime.h"
#endif

#include "industry.c.inc"

void h743_heap_native_industry_run(void *argument);

static bool run_continuous_case(uint32_t index, hib_result_t *result)
{
    (void)memset(s_slots, 0, sizeof(s_slots));
    result->input_hash = UINT32_C(2166136261);
    bool is_passed;
    switch (index) {
        case 0U:
            is_passed = fixed_packets(result);
            break;
        case 1U:
            is_passed = telemetry(result, false);
            break;
        case 2U:
            is_passed = telemetry(result, true);
            break;
        case 3U:
            is_passed = protocol_sessions(result);
            break;
        default:
            is_passed = fragment_recovery(result);
            break;
    }
    if (!is_passed) {
        return false;
    }
    HIB_CHECK(result, result->live == 0U && is_mask_clear());
    HIB_CHECK(result, result->samples[HIB_ALLOC].count + (index == 4U ? 1U : 0U) ==
              result->samples[HIB_FREE].count);
    if (index == 4U) {
        /* A capacity probe grows a native heap. Run it only after all timed work. */
        result->initial_largest = HIB_CAPACITY - 8U;
        result->restored_largest = probe_largest();
        HIB_CHECK(result, result->restored_largest == result->initial_largest);
    }
    return true;
}

#if HEAP_NATIVE_LIBC
static void report_heap_growth(const char *stage)
{
    (void)printf("H7NH|GROWTH|stage=%s|committed=%lu|high_water=%lu|calls=%lu\r\n",
                 stage, (unsigned long)heap_native_committed(),
                 (unsigned long)heap_native_high_water(),
                 (unsigned long)heap_native_growth_count());
}
#endif

/** @brief Replay all five traces without resetting or pre-expanding the heap. */
void h743_heap_native_industry_run(void *argument)
{
    (void)argument;
    const char *const cases[] = {"fixed", "telemetry", "burst", "sessions", "fragment"};
    const uint32_t count = (uint32_t)(sizeof(cases) / sizeof(cases[0]));
    if (!industry_heap_init()) {
        (void)printf("H7NH|FAIL|heap_init\r\n");
        return;
    }
    (void)printf("H7NH|MODE|mode=continuous\r\n");
#if HEAP_NATIVE_LIBC
    report_heap_growth("before_trace");
#endif
    (void)printf("HIB|START|backend=%s|hz=%lu|budget=%u|cases=%lu\r\n",
                 INDUSTRY_STRING(INDUSTRY_BACKEND), (unsigned long)SystemCoreClock,
                 (unsigned int)HIB_CAPACITY, (unsigned long)count);
    uint32_t failures = 0U;
    for (uint32_t index = 0U; index < count; ++index) {
        hib_result_t result = {0};
        const bool is_passed = run_continuous_case(index, &result);
#if HEAP_NATIVE_LIBC
        report_heap_growth(cases[index]);
#endif
        print_result(cases[index], &result, is_passed);
        if (!is_passed) {
            ++failures;
            break;
        }
    }
    (void)printf("HIB|DONE|status=%u|checks=%lu|failures=%lu\r\n",
                 (unsigned int)(failures != 0U), (unsigned long)count, (unsigned long)failures);
}
