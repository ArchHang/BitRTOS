/** @file newlib.c
 * @brief Benchmark adapter for the GNU Arm newlib-nano malloc/free implementation.
 */
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>

#include "industry_backend/adapter.h"
#include "rtos_port.h"

enum {
    INDUSTRY_LIBC_ARENA_SIZE = 32U * 1024U,
    INDUSTRY_LIBC_ALIGNMENT = 8U,
    INDUSTRY_LIBC_SINGLE_CHUNK_OVERHEAD = 8U
};

static _Alignas(INDUSTRY_LIBC_ALIGNMENT)
uint8_t s_industry_libc_arena[INDUSTRY_LIBC_ARENA_SIZE] HEAP_STUDY_ARENA;
static volatile size_t s_arena_used;
static volatile bool s_is_active;
static void *s_runtime_free_list;
static void *s_runtime_sbrk_start;

/* These symbol names and the 8-byte chunk overhead match newlib-nano 4.2.0. */
extern void *volatile __malloc_free_list;
extern void *volatile __malloc_sbrk_start;

void *__real__sbrk(ptrdiff_t increment);
void *__wrap__sbrk(ptrdiff_t increment);

void *__wrap__sbrk(ptrdiff_t increment)
{
    if (!s_is_active) {
        return __real__sbrk(increment);
    }

    const size_t used = s_arena_used;
    if (increment < 0 || (size_t)increment > sizeof(s_industry_libc_arena) - used) {
        errno = ENOMEM;
        return (void *)-1;
    }

    s_arena_used = used + (size_t)increment;
    return &s_industry_libc_arena[used];
}

const void *industry_heap_arena(void)
{
    return s_industry_libc_arena;
}

void industry_heap_finish(void)
{
    if (s_is_active) {
        __malloc_free_list = s_runtime_free_list;
        __malloc_sbrk_start = s_runtime_sbrk_start;
        s_is_active = false;
    }
}

bool industry_heap_init(void)
{
    /* The isolated fixture makes no other libc allocation until finish(). */
    if (!s_is_active) {
        s_runtime_free_list = __malloc_free_list;
        s_runtime_sbrk_start = __malloc_sbrk_start;
        s_is_active = true;
    }
    s_arena_used = 0U;
    __malloc_free_list = NULL;
    __malloc_sbrk_start = NULL;

    /* Real calls are required even when GCC can optimize builtin malloc/free. */
    void *(*volatile allocate)(size_t) = malloc;
    void (*volatile release)(void *) = free;
    void *const whole = allocate(sizeof(s_industry_libc_arena) - INDUSTRY_LIBC_SINGLE_CHUNK_OVERHEAD);
    if (whole == NULL || s_arena_used != sizeof(s_industry_libc_arena)) {
        industry_heap_finish();
        return false;
    }
    release(whole);
    return true;
}

void *industry_heap_alloc(uint32_t size)
{
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    void *const address = malloc((size_t)size);
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return address;
}

void industry_heap_free(void *address)
{
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    free(address);
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
}
