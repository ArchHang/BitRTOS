/**
 * @file review_tasks.c
 * @brief 任务创建、提前恢复和静态任务切出确认的定向回归。
 *
 * 控制任务优先级为 9。优先级 8 的工作任务运行至阻塞点后交还 CPU。
 * 旧版可能留下构造中的子任务，故所有静态存储均常驻，泄漏探针最后运行。
 */
#include <stdbool.h>
#include <stdint.h>

#include "rtos.h"

extern void review_check(const char *name, bool passed);

enum {
    REVIEW_WORKER_PRIORITY = 8U,
    REVIEW_CHILD_PRIORITY = 10U,
    REVIEW_STACK_WORDS = 320U,
    REVIEW_PERIOD = 100U,
};

static rtos_tcb_t s_worker;
static rtos_tcb_t s_child;
static _Alignas(8) rtos_stack_t s_worker_stack[REVIEW_STACK_WORDS];
static _Alignas(8) rtos_stack_t s_child_stack[REVIEW_STACK_WORDS];
static rtos_tcb_t *s_dynamic_child;
static rtos_status_t s_creation_status;
static bool s_hook_entered;
static bool s_hook_returned;
static bool s_dynamic_creation;
static rtos_tick_t s_anchor;
static rtos_tick_t s_target;

static rtos_status_t start_worker(rtos_task_func_t entry)
{
    return rtos_task_create_static(&s_worker, s_worker_stack, REVIEW_STACK_WORDS, entry, NULL,
                                   REVIEW_WORKER_PRIORITY, "review_worker");
}

static void phase_worker(void *arg)
{
    (void)arg;
    s_anchor = rtos_sched_get_tick_count();
    s_target = s_anchor + REVIEW_PERIOD;
    rtos_task_delay_until(&s_anchor, REVIEW_PERIOD);
    rtos_task_delay_until(&s_anchor, REVIEW_PERIOD);
}

static void review_phase(void)
{
    const bool started = start_worker(phase_worker) == RTOS_OK;
    const bool waiting = started && s_worker.state == RTOS_TASK_DELAYED &&
                         s_worker.wake_tick == s_target;
    const bool suspended = waiting && rtos_task_suspend(&s_worker) == RTOS_OK;
    const bool resumed = suspended && rtos_task_resume(&s_worker) == RTOS_OK;
    const bool aligned = resumed && s_worker.state == RTOS_TASK_DELAYED &&
                         s_worker.wake_tick == s_target && s_anchor == s_target;
    const bool cleaned = started && rtos_task_delete(&s_worker) == RTOS_OK;

    /* 旧版下一次到期可能仅剩四个 Tick，采样与回收都应早于串口输出。 */
    review_check("phase_interrupted", resumed);
    review_check("phase_keeps_target", aligned);
    review_check("phase_cleanup", cleaned);
}

#ifdef RTOS_REVIEW_FIXED
static bool s_exit_requested;

static void exit_worker(void *arg)
{
    (void)arg;
    s_exit_requested = rtos_task_suspend(NULL) == RTOS_OK;
}

static void review_static_exit(void)
{
    uint32_t original = 0U;
    uint32_t replacement = 0U;

    s_exit_requested = false;
    const bool started = start_worker(exit_worker) == RTOS_OK;
    const bool captured = started && rtos_task_get_id(&s_worker, &original) == RTOS_OK;

    review_check("exit_live_busy", captured &&
                 rtos_task_check_exit(&s_worker, original) == RTOS_ERR_BUSY);

    const bool resumed = started && rtos_task_resume(&s_worker) == RTOS_OK;
    const bool exited = resumed && s_exit_requested &&
                        rtos_task_check_exit(&s_worker, original) == RTOS_OK;

    review_check("exit_switched_out", exited);

    const bool rebuilt = exited && start_worker(exit_worker) == RTOS_OK;
    const bool identified = rebuilt && rtos_task_get_id(&s_worker, &replacement) == RTOS_OK;

    review_check("exit_old_id_rejected", identified && original != replacement &&
                 rtos_task_check_exit(&s_worker, original) == RTOS_ERR_PARAM);
    review_check("exit_replacement_busy", identified &&
                 rtos_task_check_exit(&s_worker, replacement) == RTOS_ERR_BUSY);
    review_check("exit_external_delete", rebuilt && rtos_task_delete(&s_worker) == RTOS_OK &&
                 rtos_task_check_exit(&s_worker, replacement) == RTOS_OK);
}
#endif

/**
 * @brief 在子任务已登记、现场尚未构造时暂停创建者，让控制任务尝试删除它。
 * @param [in] tcb 正在创建的任务，钩子不访问其未初始化字段。
 */
void audit_task_constructing_hook(rtos_tcb_t *tcb)
{
    if (rtos_task_get_current() != &s_worker || (tcb != &s_child && !s_dynamic_creation)) {
        return;
    }

    s_hook_entered = true;
    s_hook_returned = rtos_task_suspend(NULL) == RTOS_OK;
}

static void child_entry(void *arg)
{
    (void)arg;
}

static rtos_status_t start_static_child(void)
{
    return rtos_task_create_static(&s_child, s_child_stack, REVIEW_STACK_WORDS, child_entry,
                                   NULL, REVIEW_CHILD_PRIORITY, "review_child");
}

static void create_child(void *arg)
{
    (void)arg;

    if (s_dynamic_creation) {
        s_creation_status = rtos_task_create(&s_dynamic_child, REVIEW_STACK_WORDS, child_entry,
                                             NULL, REVIEW_CHILD_PRIORITY, "review_dynamic");
    } else {
        s_creation_status = start_static_child();
    }
}

static void review_creator(bool dynamic)
{
    const uint32_t capacity = rtos_heap_get_max_alloc();
    const uint32_t allocations = rtos_heap_get_alloc_count();
    const uint32_t releases = rtos_heap_get_free_count();

    s_dynamic_creation = dynamic;
    s_dynamic_child = NULL;
    s_hook_entered = false;
    s_hook_returned = false;
    s_creation_status = RTOS_ERR_PARAM;

    const bool started = start_worker(create_child) == RTOS_OK;
    const bool interrupted = started && s_hook_entered && !s_hook_returned &&
                             s_worker.state == RTOS_TASK_SUSPENDED;
    const rtos_status_t result = interrupted ? rtos_task_delete(&s_worker) : RTOS_ERR_PARAM;

    review_check(dynamic ? "dynamic_creator_paused" : "static_creator_paused", interrupted);

#ifdef RTOS_REVIEW_FIXED
    const bool protected = result == RTOS_ERR_BUSY;
#else
    const bool protected = result != RTOS_OK;
#endif

    review_check(dynamic ? "dynamic_creator_protected" : "static_creator_protected", protected);

    const bool resumed = interrupted && protected && rtos_task_resume(&s_worker) == RTOS_OK;
    const bool published = resumed && s_hook_returned && s_creation_status == RTOS_OK &&
                           s_worker.state == RTOS_TASK_DELETED;
    rtos_tcb_t *const child = dynamic ? s_dynamic_child : &s_child;
    const bool cleaned = published && child != NULL && rtos_task_delete(child) == RTOS_OK;

    review_check(dynamic ? "dynamic_child_cleanup" : "static_child_cleanup", cleaned);

    if (dynamic) {
        const uint32_t acquired = rtos_heap_get_alloc_count() - allocations;
        const uint32_t released = rtos_heap_get_free_count() - releases;

        review_check("dynamic_creator_balance", acquired == 2U && acquired == released &&
                     rtos_heap_get_max_alloc() == capacity);
    } else {
        const bool recreated = start_static_child() == RTOS_OK;

        review_check("static_creator_reuse", recreated && rtos_task_delete(&s_child) == RTOS_OK);
    }
}

/** @brief 由优先级 9 的抢占式控制任务调用一次。 */
void review_tasks(void)
{
    review_phase();
#ifdef RTOS_REVIEW_FIXED
    review_static_exit();
#endif
    review_creator(false);
    review_creator(true);
}
