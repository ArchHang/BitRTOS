/** @file native.c
 * @brief Benchmark the native newlib-nano API with its linked runtime hooks.
 */
#include <stdlib.h>

#include "industry_backend/adapter.h"

extern unsigned char __h743_libc_heap_start__[];
extern unsigned char __h743_libc_heap_end__[];

const void *industry_heap_arena(void)
{
    return __h743_libc_heap_start__;
}

bool industry_heap_init(void)
{
    const uintptr_t start = (uintptr_t)__h743_libc_heap_start__;
    const uintptr_t end = (uintptr_t)__h743_libc_heap_end__;
    return end > start && end - start == 32U * 1024U;
}

void *industry_heap_alloc(uint32_t size)
{
    return malloc((size_t)size);
}

void industry_heap_free(void *address)
{
    free(address);
}
