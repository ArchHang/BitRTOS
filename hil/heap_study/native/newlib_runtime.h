/** @file newlib_runtime.h
 * @brief Cortex-M task integration for the H743 newlib-nano heap image.
 */
#ifndef RTOS_HIL_NEWLIB_RUNTIME_H_
#define RTOS_HIL_NEWLIB_RUNTIME_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief Attach private allocator errno state to the current static RTOS task.
 * @return True on success. A full registration table returns false.
 * @note Call before using malloc and errno together. The context is for the allocator family.
 */
bool heap_native_reent_attach(void);

/** @brief Detach the current task's allocator context before task deletion or storage reuse. */
void heap_native_reent_detach(void);

/** @brief Read the current number of bytes committed to the process heap. */
size_t heap_native_committed(void);

/** @brief Read the largest number of bytes committed since reset. */
size_t heap_native_high_water(void);

/** @brief Read the number of successful positive heap extensions since reset. */
uint32_t heap_native_growth_count(void);

/** @brief Newlib syscall ABI. Direct callers may inspect the break with a zero increment. */
void *_sbrk(ptrdiff_t increment);

#endif
