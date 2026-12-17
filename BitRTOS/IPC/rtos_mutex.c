/**
 * @file    rtos_mutex.c
 * @brief   互斥锁实现(含优先级继承)
 *
 * @details 互斥锁与信号量的关键区别:
 *            - 有"拥有者"概念，仅拥有者可释放。
 *            - 支持递归(同一任务可多次 take，等次数 give 后真正释放)。
 *            - 实现优先级继承: 防止优先级反转。
 *
 *          优先级继承原理:
 *            当高优先级任务 H 等待低优先级任务 L 持有的锁时，临时将 L 的
 *            优先级提升到 H 的级别，使 L 能尽快运行并释放锁，避免中间优先级
 *            任务 M 抢占 L 导致 H 长时间阻塞。L 释放锁后依据剩余捐赠恢复优先级。
 *
 *          不可在中断中使用(中断没有"拥有者"语义)。
 */
#include "rtos_mutex.h"
#include "rtos_internal.h"
#include "rtos_sched.h"
#include "rtos_task.h" /* rtos_tcb_t 完整定义(访问 owner->priority/state) */
#include <stdbool.h>
#include <string.h>

/* ============================== 互斥锁注册表 ============================== */
/* 记录所有已初始化互斥锁, 供两类清理使用:
 *   1. 任务删除时释放其持有的所有锁(rtos_internal_mutex_release_all)
 *   2. 等待者离开等待链表时重新评估持有者的继承优先级
 *      (rtos_internal_mutex_waiter_left) */

/** @brief 已初始化互斥锁注册表。 */
static rtos_mutex_t *s_mutex_registry[RTOS_CONFIG_MAX_MUTEXES];

/** @brief 注册表当前条目数。 */
static uint32_t s_mutex_count = 0U;

/**
 * @brief 统一设置持有者优先级: 重挂就绪表 + 重挂其所在的对象等待链。
 * @details [bug fix PI-1/PI-2] 优先级变化的完整动作:
 *          1. 就绪表按新优先级重挂(原逻辑);
 *          2. 若 owner 正阻塞在另一把锁/其他对象的等待链上, 该链按优先级
 *             排序, 必须重排 —— 否则唤醒顺序按旧优先级倒置。
 * @note  调用方需在临界区内。
 */
static void mutex_set_owner_priority(rtos_tcb_t *owner, rtos_prio_t new_prio)
{
    if (owner->priority == new_prio) {
        return;
    }
    rtos_bool_t was_ready =
        (owner->state == RTOS_TASK_READY) || (owner->state == RTOS_TASK_RUNNING);
    if (was_ready) {
        rtos_sched_remove_ready(owner);
    }
    owner->priority = new_prio;
    if (was_ready) {
        rtos_sched_add_ready(owner);
    }
    rtos_internal_requeue_wait_lists(owner);
}

/* 每个持锁者至多等一把锁。路径最多含全部注册锁的持有者和刚摘锁的起点。 */
_Static_assert(RTOS_CONFIG_MAX_MUTEXES < UINT8_MAX, "Mutex path index must fit in a byte");

/**
 * @brief 只标记本次变化可能到达的持锁者，顺序为捐赠者到受赠者。
 * @param[in] first 首个受影响的持锁者。
 * @param[out] effective 从下标 1 开始记录基础优先级。
 * @param[out] cycle 环的入口编号，无环为零。
 * @return 本次参与计算的任务数。
 * @note 整个求解过程由同一内核临界区保护，发布时清除所有临时编号。
 */
static uint32_t mutex_mark_path(rtos_tcb_t *first, uint8_t *effective, uint32_t *cycle)
{
    rtos_tcb_t *task = first;
    uint32_t count = 0U;

    *cycle = 0U;
    while (task != NULL) {
        if (task->pi_slot != 0U) {
            *cycle = task->pi_slot;
            break;
        }

        RTOS_ASSERT(count <= RTOS_CONFIG_MAX_MUTEXES);
        ++count;
        task->pi_slot = (uint8_t)count;
        effective[count] = (uint8_t)task->base_priority;
        if (task->wait_node.kind != RTOS_WAIT_MUTEX) {
            break;
        }

        const rtos_mutex_t *const next = task->wait_node.wait_obj;

        task = next->owner;
    }

    return count;
}

/* 路径内的旧继承值可能已失效。等待链按优先级排序，首个路径外节点即最强外部捐赠。 */
static void mutex_collect_donations(uint8_t *effective)
{
    for (uint32_t i = 0U; i < s_mutex_count; ++i) {
        const rtos_mutex_t *const mutex = s_mutex_registry[i];
        const rtos_tcb_t *const owner = mutex->owner;

        if (owner == NULL || owner->pi_slot == 0U) {
            continue;
        }

        const uint32_t slot = owner->pi_slot;
        const rtos_wait_node_t *node = mutex->wait_head;

        while (node != NULL && node->tcb->pi_slot != 0U) {
            node = node->next;
        }

        if (node != NULL && node->queued_priority < effective[slot]) {
            effective[slot] = node->queued_priority;
        }
    }
}

/* 各持锁者先取路径前缀最小值。若尾部回指前驱，环上所有任务都可取得末项的最小值。 */
static bool mutex_refresh_path(rtos_tcb_t *first)
{
    uint8_t effective[RTOS_CONFIG_MAX_MUTEXES + 2U];
    uint32_t cycle = 0U;
    const uint32_t count = mutex_mark_path(first, effective, &cycle);
    bool changed = false;

    mutex_collect_donations(effective);
    for (uint32_t i = 2U; i <= count; ++i) {
        if (effective[i - 1U] < effective[i]) {
            effective[i] = effective[i - 1U];
        }
    }

    if (cycle != 0U) {
        for (uint32_t i = cycle; i < count; ++i) {
            effective[i] = effective[count];
        }
    }

    /* 仍按锁登记顺序一次性发布，保留多个持锁者进入同一等待队列时的同级顺序。
     * 刚失去最后一把锁的起点可能已不在注册表中，最后再覆盖一次。 */
    for (uint32_t i = 0U; i <= s_mutex_count; ++i) {
        rtos_tcb_t *const task = i < s_mutex_count ? s_mutex_registry[i]->owner : first;

        if (task != NULL && task->pi_slot != 0U) {
            const rtos_prio_t priority = effective[task->pi_slot];

            task->pi_slot = 0U;
            if (task->priority != priority) {
                mutex_set_owner_priority(task, priority);
                changed = true;
            }
        }
    }

    return changed;
}

/**
 * @brief 撤销捐赠。持有者已运行在基础优先级时，移除一条边不会再降低它。
 * @note 未等待互斥锁的持有者没有出边。其变化无法反馈到捐赠者，取所有剩余持锁
 *       的等待链首与基础优先级的最小值即可。仍要重排它所在的非互斥等待链。
 */
static bool mutex_withdraw_donation(rtos_tcb_t *owner)
{
    if (owner == NULL || owner->priority == owner->base_priority) {
        return false;
    }

    if (owner->wait_node.kind == RTOS_WAIT_MUTEX) {
        return mutex_refresh_path(owner);
    }

    const rtos_prio_t priority = rtos_internal_mutex_compute_effective_priority(owner);

    if (priority == owner->priority) {
        return false;
    }

    mutex_set_owner_priority(owner, priority);

    return true;
}

/* take 与 set_priority 在最后统一调度。单独撤销时才在这里重新选择候选。 */
static void mutex_restore_priority(rtos_tcb_t *owner)
{
    if (mutex_withdraw_donation(owner) && rtos_kernel.sched_state == RTOS_SCHED_RUNNING) {
        rtos_sched_schedule();
    }
}

static void mutex_donate_priority(rtos_tcb_t *owner, rtos_prio_t priority)
{
    if (owner->wait_node.kind == RTOS_WAIT_MUTEX) {
        (void)mutex_refresh_path(owner);
    } else {
        mutex_set_owner_priority(owner, priority);
    }
}

/* 调用方持有临界区，唤醒的任务只能在交接状态发布后运行。 */
static void mutex_handoff(rtos_mutex_t *mutex)
{
    mutex->owner = NULL;
    rtos_tcb_t *owner = rtos_internal_wake_highest(&mutex->wait_head);
    mutex->owner = owner;
    mutex->recursion_count = (owner != NULL) ? 1U : 0U;
    mutex->is_handoff_pending = (owner != NULL) ? 1U : 0U;
}

rtos_status_t rtos_mutex_init(rtos_mutex_t *mutex)
{
    if (mutex == NULL) {
        return RTOS_ERR_NULL;
    }
    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    /* Match the address before reading/resetting the object: init supports
     * previously uninitialized automatic storage. Duplicate registration would
     * leave a dangling entry after the first deinit and lose an active owner. */
    for (uint32_t i = 0U; i < s_mutex_count; i++) {
        if (s_mutex_registry[i] == mutex) {
            /* Preserve the existing idle re-init contract without appending a
             * second registry entry. An owned/waited-on mutex cannot reset. */
            rtos_status_t status = (mutex->owner == NULL && mutex->wait_head == NULL &&
                                    mutex->recursion_count == 0U) ? RTOS_OK : RTOS_ERR_ALREADY;
            RTOS_PORT_EXIT_CRITICAL();
            return status;
        }
    }
    if (s_mutex_count >= RTOS_CONFIG_MAX_MUTEXES) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_NO_MEM;
    }
    memset(mutex, 0, sizeof(*mutex));
    mutex->owner = NULL;
    mutex->recursion_count = 0U;
    mutex->wait_head = NULL;
    mutex->is_initialized = 1U;

    /* 注册到互斥锁注册表(供任务删除时清理所有权)。
     * [bug fix G-1] 池满时显式报错而非静默放弃注册: 未注册锁的 owner 被删时
     * release_all 扫不到 → 所有权悬垂 + 等待者永久死锁, 失败必须是显式的。 */
    s_mutex_registry[s_mutex_count] = mutex;
    s_mutex_count++;
    RTOS_PORT_EXIT_CRITICAL();
    return RTOS_OK;
}

static rtos_status_t mutex_take(rtos_mutex_t *mutex, rtos_tick_t timeout,
                                const rtos_deadline_t *deadline)
{
    if (mutex == NULL) {
        return RTOS_ERR_NULL;
    }
    if (mutex->is_initialized == 0U) {
        return RTOS_ERR_PARAM;
    }
    if (RTOS_PORT_IN_ISR()) {
        return RTOS_ERR_ISR; /* 互斥锁不可在中断中使用 */
    }

    RTOS_PORT_ENTER_CRITICAL();
    /* An allowed ISR may deinitialize the still-live storage after the fast
     * precheck. Revalidate with exclusion before any state access or wait. */
    if (mutex->is_initialized == 0U) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_PARAM;
    }
    rtos_tcb_t *cur = rtos_kernel.current_tcb;

    /* 启动阶段没有任务身份，不能把 NULL 赋给 owner 后报告成功。 */
    if (cur == NULL) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_SCHED;
    }

    /* 情况1: 锁未被持有 -> 当前任务获取 */
    if (mutex->owner == NULL) {
        mutex->owner = cur;
        mutex->recursion_count = 1U;
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_OK;
    }

    /* 情况2: 当前任务已持有 -> 递归计数加一 */
    if (mutex->owner == cur) {
        if (mutex->recursion_count == UINT32_MAX) {
            RTOS_PORT_EXIT_CRITICAL();
            return RTOS_ERR_OVERFLOW;
        }
        mutex->recursion_count++;
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_OK;
    }

    /* 情况3: 被其他任务持有 -> 阻塞等待(可能触发优先级继承) */
    if (deadline != NULL) {
        timeout = rtos_deadline_remaining(*deadline);
    }

    if (timeout == RTOS_NO_WAIT) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_TIMEOUT;
    }

    /* [缺陷修复 SD-1] 挂起期间禁止阻塞: 必须在登记等待和继承前返回,
     * 否则会白白提升持有者优先级(且此后无人把它恢复, 因为恢复发生在释放路径上,
     * 而释放者可能就是被永久阻塞的那个任务)。 */
    if (rtos_internal_block_permitted() != RTOS_OK) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_SCHED;
    }

    rtos_tcb_t *const owner = mutex->owner;

    rtos_internal_wait_begin(cur, mutex, &mutex->wait_head, RTOS_WAIT_MUTEX);
    rtos_sched_block(cur, timeout);
    /* 新增捐赠不会撤销旧来源，只有严格增强时才沿依赖路径传播。 */
    if (cur->priority < owner->priority) {
        mutex_donate_priority(owner, cur->priority);
    }

    rtos_sched_schedule();
    RTOS_PORT_EXIT_CRITICAL();

    /* deinit 与交接确认使用同一临界区。失败路径只访问当前任务，
     * 因为旧 mutex 可能已经销毁或在同址重建。 */
    RTOS_PORT_ENTER_CRITICAL();
    rtos_status_t result = cur->wait_result;
    if (result == RTOS_OK) {
        mutex->is_handoff_pending = 0U;
    }
    RTOS_PORT_EXIT_CRITICAL();
    return result;
}

rtos_status_t rtos_mutex_take(rtos_mutex_t *mutex, rtos_tick_t timeout)
{
    return mutex_take(mutex, timeout, NULL);
}

rtos_status_t rtos_mutex_take_until(rtos_mutex_t *mutex, rtos_deadline_t deadline)
{
    return mutex_take(mutex, RTOS_WAIT_FOREVER, &deadline);
}

rtos_status_t rtos_mutex_give(rtos_mutex_t *mutex)
{
    if (mutex == NULL) {
        return RTOS_ERR_NULL;
    }
    if (mutex->is_initialized == 0U) {
        return RTOS_ERR_PARAM;
    }
    if (RTOS_PORT_IN_ISR()) {
        return RTOS_ERR_ISR;
    }

    RTOS_PORT_ENTER_CRITICAL();
    /* An allowed ISR may deinitialize the still-live storage after the fast
     * precheck. Revalidate with exclusion before any state access or wait. */
    if (mutex->is_initialized == 0U) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_PARAM;
    }
    rtos_tcb_t *cur = rtos_kernel.current_tcb;

    if (cur == NULL) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_SCHED;
    }

    /* 仅拥有者可释放 */
    if ((mutex->owner != cur) || (mutex->recursion_count == 0U)) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_PARAM;
    }

    /* 递归计数减一，未归零则仍持有 */
    mutex->recursion_count--;
    if (mutex->recursion_count > 0U) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_OK;
    }

    if (mutex->wait_head == NULL) {
        /* This lock contributes no donation edges. Any priority inherited
         * through other locks remains valid. */
        mutex->owner = NULL;
        mutex->is_handoff_pending = 0U;
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_OK;
    }

    /* 链首接手后，剩余等待者的优先级都不高于新持锁者。
     * wake 只挂起 PendSV，任务不能在所有权和有效优先级更新前运行。
     * 按其余持锁情况恢复旧持锁者，优先级变化时重新选择候选。 */
    mutex_handoff(mutex);
    mutex_restore_priority(cur);

    RTOS_PORT_EXIT_CRITICAL();
    return RTOS_OK;
}

rtos_status_t rtos_mutex_deinit(rtos_mutex_t *mutex)
{
    if (mutex == NULL) {
        return RTOS_ERR_NULL;
    }
    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    /* 无等待者的锁没有捐赠边。 */
    const bool had_waiters = mutex->wait_head != NULL;
    rtos_tcb_t *deinit_owner = mutex->owner;

    if ((deinit_owner != NULL) && (mutex->is_handoff_pending != 0U)) {
        deinit_owner->wait_result = RTOS_ERR_DELETED;
    }
    mutex->is_handoff_pending = 0U;
    mutex->owner = NULL;
    rtos_internal_wake_all(&mutex->wait_head, RTOS_ERR_DELETED);
    mutex->is_initialized = 0U;

    /* 从注册表移除(swap-with-last) */
    for (uint32_t i = 0U; i < s_mutex_count; i++) {
        if (s_mutex_registry[i] == mutex) {
            s_mutex_count--;
            s_mutex_registry[i] = s_mutex_registry[s_mutex_count];
            s_mutex_registry[s_mutex_count] = NULL;
            break;
        }
    }
    if (had_waiters) {
        mutex_restore_priority(deinit_owner);
    }

    RTOS_PORT_EXIT_CRITICAL();
    return RTOS_OK;
}

/* ============================== 内部接口(任务删除/等待者离开时调用) ============================== */

void rtos_internal_mutex_waiter_left(rtos_tcb_t *waiter)
{
    rtos_wait_node_t *const node = &waiter->wait_node;
    rtos_mutex_t *const mutex = (rtos_mutex_t *)node->wait_obj;
    RTOS_ASSERT((node->kind == RTOS_WAIT_MUTEX) && (node->list_head == NULL) &&
                (mutex != NULL) && (waiter->blocked_on == (void *)mutex) &&
                (mutex->is_initialized != 0U));

    /* Unlink, consume the tag and recompute under the same critical section. */
    node->kind = RTOS_WAIT_NONE;
    mutex_restore_priority(mutex->owner);
}

void rtos_internal_mutex_waiter_timed_out(rtos_tcb_t *waiter, const rtos_tcb_t *next)
{
    const rtos_mutex_t *const mutex = waiter->wait_node.wait_obj;

    /* 在同一受保护的 Tick 内，下一人必然接着摘链。非就绪且不等其他锁的
     * owner 是捐赠链终点，中间优先级既不向外传播，也不影响就绪环 FIFO。
     * 最后一位始终恢复持锁者优先级，跨对象、锁链或可运行 owner 均保留逐次刷新。 */
    if (next != NULL && next->wake_tick == waiter->wake_tick &&
        next->wait_node.kind == RTOS_WAIT_MUTEX && next->blocked_on == mutex) {
        const rtos_tcb_t *const owner = mutex->owner;

        if (owner != NULL && owner->state != RTOS_TASK_READY &&
            owner->state != RTOS_TASK_RUNNING && owner->wait_node.kind != RTOS_WAIT_MUTEX) {
            waiter->wait_node.kind = RTOS_WAIT_NONE;
            return;
        }
    }

    rtos_internal_mutex_waiter_left(waiter);
}

void rtos_internal_mutex_release_all(rtos_tcb_t *owner)
{
    if (owner == NULL) {
        return;
    }

    RTOS_PORT_ENTER_CRITICAL();
    for (uint32_t i = 0U; i < s_mutex_count; i++) {
        rtos_mutex_t *mutex = s_mutex_registry[i];
        if ((mutex != NULL) && (mutex->owner == owner)) {
            mutex_handoff(mutex);
        }
    }

    /* 删除任务已离开所有等待链，中间优先级不会参与调度或产生新捐赠。 */
    owner->priority = owner->base_priority;
    RTOS_PORT_EXIT_CRITICAL();
}

rtos_prio_t rtos_internal_mutex_compute_effective_priority(rtos_tcb_t *owner)
{
    if (owner == NULL) {
        return (rtos_prio_t)RTOS_CONFIG_MAX_PRIORITIES;
    }

    /* 每把锁的等待链始终按有效优先级排序: 入链和优先级变化都会
     * insert_by_prio/requeue，离开时只摘链。故每把锁只需检查链首，
     * 不必重复扫描同一把锁的全部等待者。调用方持有内核临界区。 */
    rtos_prio_t effective = owner->base_priority;
    for (uint32_t i = 0U; i < s_mutex_count; i++) {
        rtos_mutex_t *mutex = s_mutex_registry[i];
        if ((mutex != NULL) && (mutex->owner == owner)) {
            rtos_wait_node_t *node = mutex->wait_head;
            if (node != NULL) {
                if (node->tcb->priority < effective) {
                    effective = node->tcb->priority;
                }
            }
        }
    }
    return effective;
}

/* 等待者调级后，只处理可能改变持有者有效优先级的捐赠。 */
void rtos_internal_mutex_waiter_requeued(rtos_tcb_t *waiter, rtos_prio_t previous_priority)
{
    const rtos_wait_node_t *const node = &waiter->wait_node;
    const rtos_mutex_t *const mutex = node->wait_obj;

    RTOS_ASSERT(node->kind == RTOS_WAIT_MUTEX && mutex != NULL &&
                waiter->blocked_on == mutex && node->list_head == &mutex->wait_head &&
                mutex->is_initialized != 0U && mutex->owner != waiter);

    rtos_tcb_t *const owner = mutex->owner;

    if (waiter->priority < owner->priority) {
        mutex_donate_priority(owner, waiter->priority);
    } else if (previous_priority == owner->priority) {
        /* 同级来源可能来自环内旧值，不能只根据重排后的链首判断。 */
        (void)mutex_withdraw_donation(owner);
    }
}

/**
 * @brief 当前已注册的互斥锁数量。
 * @return 注册表条目数(0 .. RTOS_CONFIG_MAX_MUTEXES)。
 *
 * @details 注册表用来枚举任务持有的锁。对象不再使用时应完成反初始化，
 *          否则仍占用槽位，注册表满后不能初始化新的互斥锁。
 */
uint32_t rtos_internal_mutex_registry_count(void)
{
    return s_mutex_count;
}
