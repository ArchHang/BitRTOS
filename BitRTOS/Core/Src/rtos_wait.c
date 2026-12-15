/**
 * @file    rtos_wait.c
 * @brief   内核共用的对象等待链、阻塞登记与唤醒机制。
 *
 * @details IPC、超时和优先级继承通过本模块维护等待节点。
 *          调用方持有内核临界区；本模块不改变临界区嵌套层级。
 *          阻塞登记只请求调度，实际任务切换由退出临界区后的 PendSV 完成。
 */
#include "rtos_internal.h"
#include "rtos_task.h"
#include "rtos_sem.h"

#include <stdbool.h>

/**
 * @brief 按优先级将等待节点插入链表(数值小在前)。
 */
void rtos_internal_wait_insert_by_prio(rtos_wait_node_t **head, rtos_wait_node_t *node)
{
    rtos_wait_node_t *cur = *head;
    rtos_wait_node_t *prev = NULL;
    const rtos_prio_t priority = node->queued_priority;

    while ((cur != NULL) && (cur->queued_priority <= priority)) {
        prev = cur;
        cur = cur->next;
    }

    node->next = cur;
    node->prev = prev;
    if (prev != NULL) {
        prev->next = node;
    } else {
        *head = node;
    }
    if (cur != NULL) {
        cur->prev = node;
    }
}

/** @brief 摘除有序等待链上的节点并维护可选的优先级位图。 */
void rtos_internal_wait_remove_sync_bitmap(rtos_wait_node_t **head, rtos_wait_node_t *node)
{
#if RTOS_CONFIG_SEM_WAIT_BITMAP
    if (node->kind == RTOS_WAIT_SEM) {
        rtos_sem_t *const sem = node->wait_obj;
        const rtos_wait_node_t *const previous = node->prev;
        const rtos_wait_node_t *const next = node->next;
        const rtos_prio_t priority = node->queued_priority;
        /* Equal-priority nodes are contiguous. During a requeue, priority
         * still describes the old position even after the task value changes. */
        if (((previous == NULL) || (previous->queued_priority != priority)) &&
            ((next == NULL) || (next->queued_priority != priority))) {
            sem->wait_bitmap &= ~(1UL << priority);
        }
    }
#endif

    rtos_internal_wait_remove(head, node);
}

/**
 * @brief 唤醒等待链表中的最高优先级任务(并从链表移除)。
 * @param head 等待链表头指针的地址。
 * @return 被唤醒的 TCB，NULL 表示链表空。
 *
 * @details 链表已按优先级排序，链首即最高优先级。本函数:
 *          1. 取链首节点并从等待链表移除。
 *          2. 清除阻塞标记与对象指针。
 *          3. 调用 sched_unblock 从延时表移除(若因超时入表)并放入就绪表。
 *          4. sched_unblock 内会自动判断是否需要触发抢占。
 */
rtos_tcb_t *rtos_internal_wake_highest(rtos_wait_node_t **head)
{
    rtos_wait_node_t *best = *head;
    if (best == NULL) {
        return NULL;
    }

    /* 从等待链表移除(链首即最高优先级) */
    rtos_internal_wait_pop_head(head, best);

    best->tcb->blocked_on = NULL;
    best->tcb->wait_result = RTOS_OK;

    rtos_sched_unblock(best->tcb);
    return best->tcb;
}

/**
 * @brief 唤醒等待链表中所有任务(用于对象销毁)。
 */
void rtos_internal_wake_all(rtos_wait_node_t **head, rtos_status_t reason)
{
    bool first = true;

    while (*head != NULL) {
        rtos_wait_node_t *const node = *head;
        rtos_tcb_t *const task = node->tcb;

        rtos_internal_wait_pop_head(head, node);
        task->blocked_on = NULL;
        task->wait_result = reason;
        if (first) {
            rtos_sched_unblock(task);
            first = false;
        } else {
            rtos_internal_unblock_follower(task);
        }
    }
}

/* ============================== 等待链重挂(优先级变化后) ============================== */

void rtos_internal_requeue_wait_lists(rtos_tcb_t *tcb)
{
    if ((tcb->blocked_on == NULL) || (tcb->wait_node.list_head == NULL)) {
        return;
    }

    rtos_wait_node_t *const node = &tcb->wait_node;
    rtos_wait_node_t **const head = node->list_head;
    const rtos_prio_t new_prio = tcb->priority;
    if (new_prio == node->queued_priority) {
        /* Effective no-op must preserve FIFO. */
        return;
    }

    rtos_internal_wait_remove_sync_bitmap(head, node);
    node->queued_priority = (uint8_t)new_prio;
    rtos_internal_wait_insert_by_prio(head, node);
#if RTOS_CONFIG_SEM_WAIT_BITMAP
    if (node->kind == RTOS_WAIT_SEM) {
        rtos_sem_t *const sem = node->wait_obj;

        sem->wait_bitmap |= 1UL << new_prio;
    }
#endif
}
