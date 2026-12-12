/** @file freertos.c
 * @brief Benchmark adapter for unmodified FreeRTOS-Kernel V11.1.0 heap_4.
 */
#include "industry_backend/adapter.h"
#include "rtos_port.h"
#include "rtos_task.h"

#include "FreeRTOS.h"

/* heap_4 expects this exported name for configAPPLICATION_ALLOCATED_HEAP. */
_Alignas(portBYTE_ALIGNMENT) uint8_t ucHeap[configTOTAL_HEAP_SIZE] HEAP_STUDY_ARENA;

#include "industry_backend/upstream/heap_4.c"

const void *industry_heap_arena(void)
{
    return ucHeap;
}

bool industry_heap_init(void)
{
    /* The fixture resets only after releasing all live allocations. */
    vPortHeapResetState();
    prvHeapInit();
    return xFreeBytesRemaining == sizeof(ucHeap) - xHeapStructSize;
}

void *industry_heap_alloc(uint32_t size)
{
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    void *const address = pvPortMalloc((size_t)size);
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return address;
}

void industry_heap_free(void *address)
{
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    vPortFree(address);
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
}
