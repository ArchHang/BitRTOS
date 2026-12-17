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
 *            - 只在新增位可能满足等待条件时扫描，按优先级和同级登记顺序消费。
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

/* 同余位允许碰撞。只有交集为空才可排除命中，唤醒始终检查原始掩码。 */
static inline uint16_t event_interest(uint32_t bits)
{
    return (uint16_t)(bits | (bits >> 16U));
}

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

/* 在进入调度器前完成等待结果的发布，不持有被唤醒任务的栈指针。 */
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
static inline void event_complete(rtos_wait_node_t *node, rtos_event_bits_t snapshot, bool first)
{
    rtos_tcb_t *const task = node->tcb;

    node->payload.event.snapshot = snapshot;
    node->list_head = NULL;
    task->blocked_on = NULL;
    task->wait_result = RTOS_OK;
    if (first) {
        rtos_sched_unblock(task);
    } else {
        rtos_internal_unblock_follower(task);
    }
}

/* 调用方已排除空链和单节点。消费最后一个新增位后，不再检查尚未访问的后缀。 */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static uint32_t event_scan_waiters(rtos_event_t *event, uint32_t previous, uint32_t result)
{
    rtos_wait_node_t *node = event->wait_head;
    uint32_t remaining = 0U;
    bool first = true;

    while (node != NULL) {
        const uint32_t mask = node->payload.event.mask;
        const uint32_t matched = result & mask;

        /* 无交集时不读取模式或任务信息。只有部分命中才需要区分 ANY 和 ALL。 */
        if (matched == 0U || (matched != mask && (node->flags & RTOS_EVENT_WAIT_ALL) != 0U)) {
            remaining |= mask;
            node = node->next;
            continue;
        }

        rtos_wait_node_t *const ready = node;
        const uint32_t snapshot = result;

        node = node->next;
        if ((ready->flags & EVENT_CLEAR_FLAG) != 0U) {
            result &= ~mask;
        }

        rtos_internal_wait_remove(&event->wait_head, ready);
        event_complete(ready, snapshot, first);
        first = false;
        if ((result & ~previous) == 0U) {
            /* 保留原并集上界，不用已访问的前缀覆盖它。 */
            return result;
        }
    }

    if (remaining != 0U) {
        event->wait_interest = event_interest(remaining);
    }

    return result;
}

rtos_event_bits_t rtos_event_set(rtos_event_t *event, rtos_event_bits_t bits)
{
    if (event == NULL || event->is_initialized == 0U) {
        return 0U;
    }

    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();

    /* 合法 IRQ 可在首次检查后关闭对象。 */
    if (event->is_initialized == 0U) {
        RTOS_PORT_EXIT_CRITICAL();
        return 0U;
    }

    const uint32_t previous = event->bits;
    uint32_t result = previous | bits;
    rtos_wait_node_t *const head = event->wait_head;

    if (head != NULL) {
        if (event->is_uniform != 0U || head->next == NULL) {
            /* 同条件等待只判定一次。消费模式只交给首位，其余模式依次唤醒整链。 */
            const uint32_t mask = head->payload.event.mask;
            const uint8_t mode = head->flags;

            if (event_check(result, mask, mode) == RTOS_TRUE) {
                rtos_internal_wait_pop_head(&event->wait_head, head);
                event_complete(head, result, true);
                if ((mode & EVENT_CLEAR_FLAG) != 0U) {
                    result &= ~mask;
                } else {
                    while (event->wait_head != NULL) {
                        rtos_wait_node_t *const node = event->wait_head;

                        rtos_internal_wait_pop_head(&event->wait_head, node);
                        event_complete(node, result, false);
                    }
                }
            }
        } else if ((event_interest(result ^ previous) & event->wait_interest) != 0U) {
            /* 入链时条件必然未满足，只有新增的相关位能使它成立。 */
            result = event_scan_waiters(event, previous, result);
        }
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

static rtos_event_bits_t event_wait(rtos_event_t *event, rtos_event_bits_t wait_bits, uint32_t mode,
                                    rtos_tick_t timeout, const rtos_deadline_t *deadline)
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

    if (deadline != NULL) {
        timeout = rtos_deadline_remaining(*deadline);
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

    /* 空链重置上界。超时、删除和挂起只会留下多余位，不需要反向遍历。 */
    const uint16_t interest = event_interest(wait_bits);

    rtos_wait_node_t *const head = event->wait_head;

    if (head == NULL) {
        event->is_uniform = 1U;
        event->wait_interest = interest;
    } else {
        if (head->payload.event.mask != wait_bits || head->flags != node->flags) {
            event->is_uniform = 0U;
        }

        event->wait_interest |= interest;
    }

    rtos_internal_wait_begin(cur, event, &event->wait_head, RTOS_WAIT_EVENT);
    rtos_sched_block(cur, timeout);
    rtos_sched_schedule();
    RTOS_PORT_EXIT_CRITICAL();

    /* 超时和成功路径均已保存快照。对象关闭或挂起时，初始值 0 保持不变。 */
    return node->payload.event.snapshot;
}

rtos_event_bits_t rtos_event_wait(rtos_event_t *event, rtos_event_bits_t wait_bits, uint32_t mode,
                                  rtos_tick_t timeout)
{
    return event_wait(event, wait_bits, mode, timeout, NULL);
}

rtos_event_bits_t rtos_event_wait_until(rtos_event_t *event, rtos_event_bits_t bits,
                                       uint32_t mode, rtos_deadline_t deadline)
{
    return event_wait(event, bits, mode, RTOS_WAIT_FOREVER, &deadline);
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
