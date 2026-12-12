/** @file adapter.h
 * @brief Shared allocator interface for the isolated heap HIL fixtures.
 */
#ifndef INDUSTRY_ADAPTER_H
#define INDUSTRY_ADAPTER_H

#include <stdbool.h>
#include <stdint.h>

#if defined(HEAP_STUDY_BOARD)
#include "heap_study_board.h"
#endif

#ifndef HEAP_STUDY_ARENA
#define HEAP_STUDY_ARENA
#endif

/** @brief Return the base of the dedicated benchmark arena. */
const void *industry_heap_arena(void);

/** @brief Reset the dedicated arena between traces with no live allocations. */
bool industry_heap_init(void);

#if defined(INDUSTRY_HEAP_FINISH) && INDUSTRY_HEAP_FINISH
/** @brief Restore the original library heap before unrelated library calls. */
void industry_heap_finish(void);
#endif

/** @brief Allocate at least size bytes with 8-byte payload alignment. */
void *industry_heap_alloc(uint32_t size);

/** @brief Release a block from the dedicated arena. */
void industry_heap_free(void *address);

#if defined(INDUSTRY_HEAP_FINISH)
/** @brief Restore the runtime allocator after the independent fixture. */
void industry_heap_finish(void);
#endif

#endif
