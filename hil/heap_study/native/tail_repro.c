/** @file tail_repro.c
 * @brief Exercise growth of the only free newlib chunk next to the heap break.
 */
#include "newlib_runtime.h"

#include <errno.h>
#include <reent.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    TAIL_SMALL_REQUEST = 20U * 1024U,
    TAIL_LARGE_REQUEST = 28U * 1024U,
    TAIL_HEAP_SIZE = 32U * 1024U
};

void heap_native_tail_repro_run(void *argument);

static bool check_break_roundtrip(void *initial_break)
{
    if (heap_native_committed() != 0U) {
        return false;
    }

    const void *const old_break = _sbrk(8);
    const uintptr_t extended = (uintptr_t)initial_break + 8U;
    const bool is_extended = (old_break == initial_break) && (heap_native_committed() == 8U)
        && ((uintptr_t)_sbrk(0) == extended);
    if (heap_native_committed() != 8U) {
        return false;
    }

    const void *const shortened_break = _sbrk(-8);
    return is_extended && ((uintptr_t)shortened_break == extended)
        && (heap_native_committed() == 0U) && (_sbrk(0) == initial_break);
}

/** @brief Run the singleton-tail growth sequence on the directly linked allocator.
 * @param[in] argument Unused test task argument.
 */
void heap_native_tail_repro_run(void *argument)
{
    (void)argument;
    (void)printf("H7TAIL|START|small=%u|large=%u|budget=%u\r\n",
                 (unsigned int)TAIL_SMALL_REQUEST, (unsigned int)TAIL_LARGE_REQUEST,
                 (unsigned int)TAIL_HEAP_SIZE);
    void *(*const volatile allocate)(size_t) = malloc;
    void (*const volatile release)(void *) = free;
    const size_t start = heap_native_committed();
    void *const previous_break = _sbrk(0);
    errno = 0;
    const bool is_underflow_rejected = (_sbrk_r(_REENT, PTRDIFF_MIN) == (void *)-1)
        && (errno == ENOMEM) && (_sbrk(0) == previous_break);
    errno = 0;
    const bool is_overflow_rejected = (_sbrk_r(_REENT, PTRDIFF_MAX) == (void *)-1)
        && (errno == ENOMEM) && (_sbrk(0) == previous_break);
    const bool is_roundtrip_valid = check_break_roundtrip(previous_break);
    const bool is_break_valid = is_underflow_rejected && is_overflow_rejected && is_roundtrip_valid;
    void *const small = is_break_valid ? allocate(TAIL_SMALL_REQUEST) : NULL;
    const size_t first_end = heap_native_committed();
    const bool is_small_valid = (small != NULL) && (first_end > start)
        && (first_end <= TAIL_HEAP_SIZE)
        && (TAIL_HEAP_SIZE - first_end < TAIL_LARGE_REQUEST)
        && (TAIL_HEAP_SIZE - first_end > TAIL_LARGE_REQUEST - TAIL_SMALL_REQUEST);
    const uintptr_t small_address = (uintptr_t)small;
    release(small);

    /* In the affected archive the next call faults, before any more UART output. */
    void *const large = is_small_valid ? allocate(TAIL_LARGE_REQUEST) : NULL;
    const size_t second_end = heap_native_committed();
    const bool is_growth_valid = (large != NULL) && ((uintptr_t)large == small_address)
        && (second_end > first_end) && (second_end <= TAIL_HEAP_SIZE);
    release(large);
    (void)printf("H7TAIL|BREAK|start=%lu|small_end=%lu|large_end=%lu|roundtrip=%u\r\n",
                 (unsigned long)start, (unsigned long)first_end, (unsigned long)second_end,
                 (unsigned int)is_roundtrip_valid);
    (void)printf("H7TAIL|CASE|sbrk_bounds|%s\r\n", is_break_valid ? "PASS" : "FAIL");
    (void)printf("H7TAIL|CASE|small_allocation|%s\r\n", is_small_valid ? "PASS" : "FAIL");
    (void)printf("H7TAIL|CASE|tail_growth|%s\r\n", is_growth_valid ? "PASS" : "FAIL");
    const uint32_t failures = (uint32_t)!is_break_valid + (uint32_t)!is_small_valid
                              + (uint32_t)!is_growth_valid;
    (void)printf("H7TAIL|DONE|status=%u|checks=3|failures=%lu\r\n",
                 (unsigned int)(failures != 0U), (unsigned long)failures);
}
