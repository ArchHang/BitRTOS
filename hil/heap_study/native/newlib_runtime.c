/** @file newlib_runtime.c
 * @brief Link newlib-nano malloc to a bounded linker-owned heap and single-core RTOS lock.
 *
 * Allocator calls are thread-mode only. BASEPRI keeps PendSV out of newlib's allocator
 * critical sections without changing higher-priority IRQ handling or the caller's mask.
 * Static tasks can opt into private newlib allocator errno state for their lifetime.
 */
#include "newlib_runtime.h"

#include <errno.h>
#include <reent.h>
#include <string.h>

#include "rtos_port.h"
#include "rtos_task.h"

#ifndef _REENT_SMALL
#error "Compile the runtime against newlib-nano headers with --specs=nano.specs"
#endif

enum { NATIVE_REENT_SLOTS = 8U };

typedef struct native_task_reent {
    const rtos_tcb_t *task;
    uint32_t task_id;
    struct _reent context;
} native_task_reent_t;

/* Names supplied by the board linker script and GNU ld wrapping of the PendSV C call. */
extern uint8_t __h743_libc_heap_start__[];
extern uint8_t __h743_libc_heap_end__[];
rtos_tcb_t *__real_rtos_sched_commit_context_switch(void);
rtos_tcb_t *__wrap_rtos_sched_commit_context_switch(void);

/* These externally defined spellings are part of newlib's malloc lock ABI. */
void __malloc_lock(struct _reent *context);
void __malloc_unlock(struct _reent *context);

static native_task_reent_t s_task_reent[NATIVE_REENT_SLOTS];
static size_t s_committed;
static size_t s_high_water;
static uint32_t s_growth_count;
static uint32_t s_lock_depth;
static uint32_t s_saved_mask;

static void require_thread_mode(void)
{
    if (RTOS_PORT_IN_ISR()) {
        __builtin_trap();
    }
}

/** @brief Enter newlib's recursive allocator lock from thread mode.
 * @param[in] context Calling newlib context, independent of the shared allocator state.
 */
void __malloc_lock(struct _reent *context)
{
    (void)context;
    require_thread_mode();
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    if (s_lock_depth == UINT32_MAX) {
        __builtin_trap();
    }
    if (s_lock_depth == 0U) {
        s_saved_mask = mask;
    }
    ++s_lock_depth;
}

/** @brief Leave the allocator lock and restore the outer caller's mask at depth zero.
 * @param[in] context Calling newlib context, independent of the shared allocator state.
 */
void __malloc_unlock(struct _reent *context)
{
    (void)context;
    require_thread_mode();
    if (s_lock_depth == 0U) {
        __builtin_trap();
    }
    --s_lock_depth;
    if (s_lock_depth == 0U) {
        RTOS_PORT_EXIT_LOCAL_CRITICAL(s_saved_mask);
    }
}

/** @brief Move the linker-owned break and return its old address.
 * @param[in,out] context Newlib context receiving ENOMEM if the break would leave the region.
 * @param[in] increment Signed byte count, which may be zero to query the break.
 * @return Previous break or (void *)-1 on failure, with the break unchanged on failure.
 */
void *_sbrk_r(struct _reent *context, ptrdiff_t increment)
{
    require_thread_mode();
    const uintptr_t base = (uintptr_t)__h743_libc_heap_start__;
    const uintptr_t end = (uintptr_t)__h743_libc_heap_end__;
    const size_t capacity = (size_t)(end - base);
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    const size_t previous = s_committed;

    if (increment < 0) {
        /* Offset the negation so PTRDIFF_MIN remains representable throughout. */
        const size_t amount = (size_t)(-(increment + 1)) + 1U;
        if (amount <= previous) {
            s_committed = previous - amount;
            RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
            return (void *)(base + previous);
        }
    } else if ((size_t)increment <= capacity - previous) {
        s_committed = previous + (size_t)increment;
        if (increment > 0) {
            if (s_growth_count != UINT32_MAX) {
                ++s_growth_count;
            }
            if (s_committed > s_high_water) {
                s_high_water = s_committed;
            }
        }
        RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
        return (void *)(base + previous);
    }

    context->_errno = ENOMEM;
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return (void *)-1;
}

void *_sbrk(ptrdiff_t increment)
{
    return _sbrk_r(_REENT, increment);
}

static native_task_reent_t *find_task_reent(const rtos_tcb_t *task)
{
    for (size_t index = 0U; index < NATIVE_REENT_SLOTS; ++index) {
        if (s_task_reent[index].task == task) {
            return &s_task_reent[index];
        }
    }
    return NULL;
}

bool heap_native_reent_attach(void)
{
    require_thread_mode();
    const rtos_tcb_t *const task = rtos_task_get_current();
    if ((task == NULL) || (task->is_static == RTOS_FALSE)) {
        return false;
    }

    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    native_task_reent_t *slot = find_task_reent(task);
    if (slot == NULL) {
        slot = find_task_reent(NULL);
    }
    if (slot != NULL) {
        if ((slot->task != task) || (slot->task_id != task->task_id)) {
            _REENT_INIT_PTR(&slot->context);
            slot->task = task;
            slot->task_id = task->task_id;
        }
        _impure_ptr = &slot->context;
    }
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return slot != NULL;
}

void heap_native_reent_detach(void)
{
    require_thread_mode();
    const rtos_tcb_t *const task = rtos_task_get_current();
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    native_task_reent_t *const slot = task == NULL ? NULL : find_task_reent(task);
    if ((slot != NULL) && (slot->task_id == task->task_id)) {
        _impure_ptr = _GLOBAL_REENT;
        slot->task = NULL;
    }
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
}

/** @brief Install the incoming task's libc context before PendSV restores thread execution.
 * @return The same selected TCB returned by the production scheduler.
 */
rtos_tcb_t *__wrap_rtos_sched_commit_context_switch(void)
{
    rtos_tcb_t *const task = __real_rtos_sched_commit_context_switch();
    native_task_reent_t *const slot = task == NULL ? NULL : find_task_reent(task);
    _impure_ptr = ((slot != NULL) && (slot->task_id == task->task_id))
        ? &slot->context : _GLOBAL_REENT;
    return task;
}

size_t heap_native_committed(void)
{
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    const size_t result = s_committed;
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return result;
}

size_t heap_native_high_water(void)
{
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    const size_t result = s_high_water;
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return result;
}

uint32_t heap_native_growth_count(void)
{
    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    const uint32_t result = s_growth_count;
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return result;
}
