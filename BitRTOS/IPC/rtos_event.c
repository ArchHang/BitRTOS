/**
 * @file    rtos_event.c
 * @brief   事件标志组实现
 *
 * @details 事件标志组提供 24 位标志(位 24~31 保留作内部标志)，任务可同时
 *          等待多个位:
 *            - RTOS_EVENT_WAIT_ANY: 任一所等待位被置位即唤醒。
 *            - RTOS_EVENT_WAIT_ALL: 全部所等待位都被置位才唤醒。
 *          可选 RTOS_EVENT_CLEAR_ON_EXIT: 唤醒时清除所等待的位。
 *
 *          实现要点:
 *            - set 时遍历等待链表，检查每个等待者是否满足条件，满足则唤醒。
 *            - 掩码与结果均存放在等待节点的事件成员中，与任务通知相互独立。
 *
 *          set 可在中断中调用。
 */
#include "rtos_event.h"
#include "rtos_internal.h"
#include "rtos_sched.h"
#include "rtos_task.h" /* rtos_tcb_t 完整定义(访问 node->tcb->blocked_on/wait_result) */
#include <stdbool.h>
#include <string.h>

/**
 * @brief 检查等待条件是否满足。
 * @param current_bits 当前标志位。
 * @param wait_bits    所等待的位掩码。
 * @param mode         等待模式。
 * @return TRUE 满足，FALSE 不满足。
 */
static rtos_bool_t event_check(rtos_event_bits_t current_bits, rtos_event_bits_t wait_bits,
                               uint32_t mode)
{
    const uint32_t matched = current_bits & wait_bits;

    /* 登记前已排除空掩码。完整命中可同时满足 ANY 和 ALL。 */
    if (matched == wait_bits) {
        return RTOS_TRUE;
    }

    return (matched != 0U && (mode & RTOS_EVENT_WAIT_ALL) == 0U) ? RTOS_TRUE : RTOS_FALSE;
}

/* 将公开的 bit 24 压缩为内部 bit 1，bit 0 保持 ANY/ALL 含义。 */
enum { EVENT_CLEAR_FLAG = 2U };

rtos_status_t rtos_event_init(rtos_event_t *event)
{
    if (event == NULL) {
        return RTOS_ERR_NULL;
    }
    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    if (rtos_internal_object_has_waiters((void *)event)) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_ALREADY;
    }
    memset(event, 0, sizeof(*event));
    event->bits = 0U;
    event->wait_head = NULL;
    event->is_initialized = 1U;
    RTOS_PORT_EXIT_CRITICAL();
    return RTOS_OK;
}

rtos_event_bits_t rtos_event_set(rtos_event_t *event, rtos_event_bits_t bits)
{
    if ((event == NULL) || (event->is_initialized == 0U)) {
        return 0U;
    }
    RTOS_ASSERT_ISR_OK(); /* [guard G-3] 违约优先级中断调用时立即捕获 */

    RTOS_PORT_ENTER_CRITICAL();
    /* An allowed ISR may deinitialize the still-live storage after the fast
     * precheck. Revalidate with exclusion before any state access or wait. */
    if (event->is_initialized == 0U) {
        RTOS_PORT_EXIT_CRITICAL();
        return 0U;
    }
    rtos_event_bits_t result = event->bits | bits;
    rtos_wait_node_t *node = event->wait_head;
    bool first = true;

    /* 仅同一临界区内合并调度决策。快照和清位仍按等待链顺序逐项生效。 */
    while (node != NULL) {
        rtos_wait_node_t *const next = node->next;
        const uint32_t mask = node->payload.event.mask;
        const uint8_t mode = node->flags;

        if (event_check(result, mask, mode) == RTOS_TRUE) {
            rtos_tcb_t *const task = node->tcb;

            node->payload.event.snapshot = result;
            if ((mode & EVENT_CLEAR_FLAG) != 0U) {
                result &= ~mask;
            }

            rtos_internal_wait_remove(&event->wait_head, node);
            node->list_head = NULL;
            task->blocked_on = NULL;
            task->wait_result = RTOS_OK;
            if (first) {
                rtos_sched_unblock(task);
                first = false;
            } else {
                rtos_internal_unblock_follower(task);
            }
        }

        node = next;
    }

    event->bits = result;
    RTOS_PORT_EXIT_CRITICAL();
    return result;
}

rtos_event_bits_t rtos_event_clear(rtos_event_t *event, rtos_event_bits_t bits)
{
    if ((event == NULL) || (event->is_initialized == 0U)) {
        return 0U;
    }
    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    /* An allowed ISR may deinitialize the still-live storage after the fast
     * precheck. Revalidate with exclusion before any state access or wait. */
    if (event->is_initialized == 0U) {
        RTOS_PORT_EXIT_CRITICAL();
        return 0U;
    }
    event->bits &= ~bits;
    rtos_event_bits_t result = event->bits;
    RTOS_PORT_EXIT_CRITICAL();
    return result;
}

rtos_event_bits_t rtos_event_wait(rtos_event_t *event, rtos_event_bits_t wait_bits, uint32_t mode,
                                  rtos_tick_t timeout)
{
    if ((event == NULL) || (event->is_initialized == 0U) || (wait_bits == 0U)) {
        return 0U;
    }
    RTOS_ASSERT_ISR_OK();
    if ((mode & ~0x1U & ~RTOS_EVENT_CLEAR_ON_EXIT) != 0U) {
        return 0U; /* 非法模式位 */
    }

    rtos_bool_t in_isr = RTOS_PORT_IN_ISR();
    if (in_isr && (timeout != RTOS_NO_WAIT)) {
        return 0U;
    }

    RTOS_PORT_ENTER_CRITICAL();
    /* An allowed ISR may deinitialize the still-live storage after the fast
     * precheck. Revalidate with exclusion before any state access or wait. */
    if (event->is_initialized == 0U) {
        RTOS_PORT_EXIT_CRITICAL();
        return 0U;
    }

    /* 先检查是否已满足 */
    if (event_check(event->bits, wait_bits, mode) == RTOS_TRUE) {
        /* 保存清除前的值作为返回值。旧实现在此处错误地用
         * "event->bits | wait_bits" 重算 result, ANY 模式下会把未置位的
         * 等待位也置成 1 返回, 与"返回清除前的真实标志位"语义不符。 */
        rtos_event_bits_t result = event->bits;
        if ((mode & RTOS_EVENT_CLEAR_ON_EXIT) != 0U) {
            event->bits &= ~wait_bits;
        }
        RTOS_PORT_EXIT_CRITICAL();
        return result;
    }

    if (timeout == RTOS_NO_WAIT) {
        rtos_event_bits_t result = event->bits;
        RTOS_PORT_EXIT_CRITICAL();
        return result;
    }

    /* [缺陷修复 SD-1] 挂起期间禁止阻塞: 此时 tick 停走, 阻塞下去既不会被
     * rtos_event_set 之外的任何路径唤醒, 也没有超时来源 ⇒ 永久挂死。
     * 本接口返回的是**位掩码**而非状态码, 无法上报 RTOS_ERR_SCHED ——
     * 按本模块既有约定(见文件头与 deinit 路径)返回 0 表示"未满足/不可用",
     * 与"当前位恰好为 0"不可区分(限制 R8, 已在头文件注明)。 */
    if (rtos_internal_block_permitted() != RTOS_OK) {
        RTOS_PORT_EXIT_CRITICAL();
        return 0U;
    }

    rtos_tcb_t *const cur = rtos_kernel.current_tcb;
    rtos_wait_node_t *const node = &cur->wait_node;

    node->payload.event.mask = wait_bits;
    node->payload.event.snapshot = 0U;
    node->flags = (uint8_t)(mode & RTOS_EVENT_WAIT_ALL);
    if ((mode & RTOS_EVENT_CLEAR_ON_EXIT) != 0U) {
        node->flags |= EVENT_CLEAR_FLAG;
    }

    rtos_internal_wait_begin(cur, event, &event->wait_head, RTOS_WAIT_EVENT);
    rtos_sched_block(cur, timeout);
    rtos_sched_schedule();
    RTOS_PORT_EXIT_CRITICAL();

    /* 超时和成功路径均已保存快照。对象关闭或挂起时，初始值 0 保持不变。 */
    return node->payload.event.snapshot;
}

rtos_event_bits_t rtos_event_get(const rtos_event_t *event)
{
    if (event == NULL) {
        return 0U;
    }
    return event->bits;
}

rtos_status_t rtos_event_deinit(rtos_event_t *event)
{
    if (event == NULL) {
        return RTOS_ERR_NULL;
    }
    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    rtos_internal_wake_all(&event->wait_head, RTOS_ERR_DELETED);
    event->is_initialized = 0U;
    RTOS_PORT_EXIT_CRITICAL();
    return RTOS_OK;
}
