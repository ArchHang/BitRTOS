/** @brief FreeRTOS ABI and configuration required by standalone heap_4. */
#ifndef INDUSTRY_FREERTOS_H
#define INDUSTRY_FREERTOS_H

#include <stddef.h>
#include <stdint.h>

#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configAPPLICATION_ALLOCATED_HEAP 1
#define configTOTAL_HEAP_SIZE (32U * 1024U)
#define configENABLE_HEAP_PROTECTOR 0
#define configHEAP_CLEAR_MEMORY_ON_FREE 0
#define configUSE_MALLOC_FAILED_HOOK 0

#define portBYTE_ALIGNMENT 8U
#define portBYTE_ALIGNMENT_MASK (portBYTE_ALIGNMENT - 1U)
#define portPOINTER_SIZE_TYPE uintptr_t
#define portMAX_DELAY UINT32_MAX
#define PRIVILEGED_DATA
#define PRIVILEGED_FUNCTION
#define traceMALLOC(address, size) ((void)(address), (void)(size))
#define traceFREE(address, size) ((void)(address), (void)(size))
#define mtCOVERAGE_TEST_MARKER() ((void)0)
#define configASSERT(condition) RTOS_ASSERT(condition)

/* Field names are required by the upstream heap_4 implementation. */
typedef struct heap_stats {
    size_t xAvailableHeapSpaceInBytes;
    size_t xSizeOfLargestFreeBlockInBytes;
    size_t xSizeOfSmallestFreeBlockInBytes;
    size_t xNumberOfFreeBlocks;
    size_t xMinimumEverFreeBytesRemaining;
    size_t xNumberOfSuccessfulAllocations;
    size_t xNumberOfSuccessfulFrees;
} HeapStats_t;

#endif
