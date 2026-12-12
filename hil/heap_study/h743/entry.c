/** @file entry.c
 * @brief Verify H743 memory placement and Cache state before the allocator trace.
 */
#include <stdint.h>
#include <stdio.h>

#include "stm32h7xx.h"

#include "industry_backend/adapter.h"

#define HEAP_STUDY_STRING_VALUE(value) #value
#define HEAP_STUDY_STRING(value) HEAP_STUDY_STRING_VALUE(value)

enum { HEAP_STUDY_BYTES = 32768U };

void f446_heap_industry_run(void *argument);
void f446_heap_failure_run(void *argument);
void h743_heap_detail_run(void *argument);
void h743_heap_native_industry_run(void *argument);
void h743_heap_native_stress_run(void *argument);
void heap_native_tail_repro_run(void *argument);
void H743_TEST_ENTRY(void *argument);

/** @brief Check the configuration and run the common workload in the HIL task.
 * @param[in] argument Opaque argument forwarded to the workload.
 */
void H743_TEST_ENTRY(void *argument)
{
    const uintptr_t arena = (uintptr_t)industry_heap_arena();
    const uintptr_t start = HEAP_STUDY_DTCM ? UINT32_C(0x20000000) : UINT32_C(0x24000000);
    const uintptr_t size = HEAP_STUDY_DTCM ? 128U * 1024U : 512U * 1024U;
    const uint32_t ccr = SCB->CCR;
    const bool is_icache_on = (ccr & SCB_CCR_IC_Msk) != 0U;
    const bool is_dcache_on = (ccr & SCB_CCR_DC_Msk) != 0U;

    if ((arena < start) || (arena > start + size - HEAP_STUDY_BYTES)
        || ((arena & 31U) != 0U) || (is_icache_on != (H743_TEST_ICACHE != 0))
        || (is_dcache_on != (H743_TEST_DCACHE != 0))) {
        (void)printf("H743HEAP|FAIL|arena=0x%08lx|ccr=0x%08lx\r\n",
                     (unsigned long)arena, (unsigned long)ccr);
        return;
    }

    (void)printf("H743HEAP|CONFIG|memory=%s|dcache=%s|icache=%s|opt=%s"
                 "|backend=%s|arena=0x%08lx|budget=%u\r\n",
                 HEAP_STUDY_DTCM ? "dtcm" : "axi", is_dcache_on ? "on" : "off",
                 is_icache_on ? "on" : "off", HEAP_STUDY_STRING(HEAP_STUDY_OPT),
                 HEAP_STUDY_STRING(INDUSTRY_BACKEND), (unsigned long)arena,
                 (unsigned int)HEAP_STUDY_BYTES);
#if HEAP_STUDY_NATIVE_INDUSTRY
    h743_heap_native_industry_run(argument);
#elif HEAP_STUDY_NATIVE_STRESS
    h743_heap_native_stress_run(argument);
#elif HEAP_STUDY_NATIVE_TAIL
    heap_native_tail_repro_run(argument);
#elif HEAP_STUDY_DETAIL
    h743_heap_detail_run(argument);
#elif HEAP_STUDY_QUERY
    if (!industry_heap_init()) {
        (void)printf("H743HEAP|FAIL|query_heap_init\r\n");
        return;
    }
    f446_heap_failure_run(argument);
#else
    f446_heap_industry_run(argument);
#endif
}
