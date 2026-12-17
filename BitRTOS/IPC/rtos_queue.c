/**
 * @file    rtos_queue.c
 * @brief   消息队列实现
 *
 * @details 基于环形缓冲区的定长消息队列。
 *            发送: 写入 tail 槽位，tail = (tail+1) % capacity，count++。
 *            接收: 读取 head 槽位，head = (head+1) % capacity，count--。
 *          队列满时发送者阻塞(挂入 send_wait_head)；队列空时接收者阻塞
 *          (挂入 recv_wait_head)。
 *
 *          等待接收者直传，省去经过环形缓冲的第二次复制:
 *            - 接收者阻塞时，其接收缓冲指针存入 wait_node.payload.queue.buffer。
 *            - 发送者直接复制到接收缓冲，再唤醒接收者。
 *            - 阻塞发送者保存源指针；接收者腾出槽位时代其入队并唤醒它。
 *          对齐消息优先使用定长复制，其他布局按字节长度复制。
 *
 *          支持插队发送(to_front=TRUE)，用于紧急消息(写入 head 前一格)。
 *          接收者阻塞时队列必为空, to_front 对该条消息的顺序没有影响,
 *          两种发送模式均可直传。
 *
 *          ISR 中调用必须 timeout=RTOS_NO_WAIT。
 */
#include "rtos_queue.h"

#include <stdbool.h>
#include <string.h>

#include "rtos_internal.h"
#include "rtos_sched.h"
#include "rtos_task.h"
#include "rtos_tick_internal.h"

rtos_status_t rtos_queue_init(rtos_queue_t *queue, void *storage, uint32_t item_size,
                              uint32_t capacity)
{
    if ((queue == NULL) || (storage == NULL) || (item_size == 0U) || (capacity == 0U) ||
        (capacity > UINT32_MAX / item_size)) {
        return RTOS_ERR_PARAM;
    }

    const uintptr_t data = (uintptr_t)storage;
    const uintptr_t control = (uintptr_t)queue;
    const uintptr_t span = (uintptr_t)(item_size * capacity);
    /* Compare distances so rejecting overlap never requires adding two addresses. */
    if ((data > UINTPTR_MAX - span) ||
        ((data <= control) ? ((control - data) < span) :
                            ((data - control) < sizeof(*queue)))) {
        return RTOS_ERR_PARAM;
    }

    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    if (rtos_internal_object_has_waiters((void *)queue)) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_ALREADY;
    }
    memset(queue, 0, sizeof(*queue));
    queue->storage = (uint8_t *)storage;
    queue->item_size = item_size;
    queue->capacity = capacity;
    queue->count = 0U;
    queue->head = 0U;
    queue->tail = 0U;
    queue->send_wait_head = NULL;
    queue->recv_wait_head = NULL;
    queue->is_initialized = 1U;
    RTOS_PORT_EXIT_CRITICAL();
    return RTOS_OK;
}

/** @brief 计算环形缓冲区下一索引。 */
static inline uint32_t queue_next_index(uint32_t index, uint32_t capacity)
{
    return (index + 1U >= capacity) ? 0U : (index + 1U);
}

/** @brief 队首插入位置(head 前一格, 环形回绕)。 */
static inline uint32_t queue_prev_index(uint32_t head, uint32_t capacity)
{
    return (head == 0U) ? (capacity - 1U) : (head - 1U);
}

#if defined(__OPTIMIZE__)
/**
 * @brief 用固定长度 memcpy 搬运对齐消息，不以 uint32_t 指针访问任意用户类型。
 * @note 不对齐或非整字长度走库函数，不能越过源缓冲末尾，也不假定端口允许非对齐访存。
 */
static void queue_copy_bytes(void *destination, const void *source, uint32_t item_size)
{
    if (item_size == 1U) {
        *(unsigned char *)destination = *(const unsigned char *)source;
        return;
    }

    if ((((uintptr_t)destination | (uintptr_t)source | item_size) & 3U) != 0U) {
        (void)memcpy(destination, source, item_size);
        return;
    }

    unsigned char *out = __builtin_assume_aligned(destination, 4U);
    const unsigned char *in = __builtin_assume_aligned(source, 4U);

    while (item_size >= 16U) {
        (void)memcpy(out, in, 16U);
        out += 16U;
        in += 16U;
        item_size -= 16U;
    }

    if ((item_size & 8U) != 0U) {
        (void)memcpy(out, in, 8U);
        out += 8U;
        in += 8U;
    }

    if ((item_size & 4U) != 0U) {
        (void)memcpy(out, in, 4U);
    }
}

/* 高频的单字消息直接复制。对齐检查同时适用于环形槽位和调用者的任意缓冲。 */
static inline void queue_copy_item(void *destination, const void *source, uint32_t size)
{
    if (size == 4U && (((uintptr_t)destination | (uintptr_t)source) & 3U) == 0U) {
        (void)memcpy(__builtin_assume_aligned(destination, 4U),
                     __builtin_assume_aligned(source, 4U), 4U);
        return;
    }

    queue_copy_bytes(destination, source, size);
}
#else
/* 未打开编译优化时，分段循环的访存和调用开销会放大。交由库一次完成整条复制。 */
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
static inline void queue_copy_item(void *destination, const void *source, uint32_t size)
{
    (void)memcpy(destination, source, size);
}
#endif

/**
 * @brief 把一条消息写入环形缓冲(队尾追加, 或按 to_front 插到队首)。
 * @param queue    队列(调用方需保证有空位)。
 * @param item     源数据。
 * @param to_front 非 0 表示插队首。
 * @note  仅在临界区内调用; 调用方负责 count 的增减。
 */
static void queue_storage_push(rtos_queue_t *queue, const void *item, uint8_t to_front)
{
    if (to_front == 0U) {
        queue_copy_item(queue->storage + queue->tail * queue->item_size, item, queue->item_size);
        queue->tail = queue_next_index(queue->tail, queue->capacity);
    } else {
        const uint32_t new_head = queue_prev_index(queue->head, queue->capacity);
        queue_copy_item(queue->storage + new_head * queue->item_size, item, queue->item_size);
        queue->head = new_head;
    }
}

/**
 * @brief 从环形缓冲取走一条消息(队首)。
 * @param queue 队列(调用方需保证 count > 0)。
 * @param item  接收缓冲。
 * @note  仅在临界区内调用; 调用方负责 count 的增减。
 */
static void queue_storage_pop(rtos_queue_t *queue, void *item)
{
    queue_copy_item(item, queue->storage + queue->head * queue->item_size, queue->item_size);
    queue->head = queue_next_index(queue->head, queue->capacity);
}

/* 先摘链和完成消息复制，再发布结果并允许等待任务运行。 */
static inline void queue_finish_wait(rtos_wait_node_t *node, rtos_status_t result)
{
    rtos_tcb_t *const task = node->tcb;
    node->payload.queue.buffer = NULL;
    task->blocked_on = NULL;
    task->wait_result = result;
    rtos_sched_unblock(task);
}

/* 拒绝缓冲区与消息大小不匹配的节点，保留消息或槽位供下一位等待者使用。
 * 内联使空等待链的收发路径在调试构建中也无需调用辅助函数。 */
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
static inline rtos_wait_node_t *queue_take_waiter(rtos_wait_node_t **wait_head,
                                                 const rtos_queue_t *queue, uint8_t kind)
{
    while (*wait_head != NULL) {
        rtos_wait_node_t *const node = *wait_head;
        const bool has_valid_transfer =
            node->kind == kind && (node->payload.queue.buffer != NULL) &&
            (node->payload.queue.size == queue->item_size);

        rtos_internal_wait_pop_head(wait_head, node);
        if (has_valid_transfer) {
            return node;
        }
        queue_finish_wait(node, RTOS_ERR_PARAM);
    }
    return NULL;
}

/**
 * @brief 出队腾出空位后, 唤醒一个阻塞发送者并代其入队。
 * @param queue 队列(调用方刚完成一次出队, 必有空位)。
 * @note  仅在临界区内调用。
 * @note  代办写入位置按发送者阻塞时记录的 to_front 意图: 若无条件写队尾,
 *        to_front 的紧急消息会被排到全部旧消息之后, 插队语义在阻塞路径丢失。
 *        发送者的 payload.queue.buffer 置 NULL 表示"已代办, 无需重试"。
 */
static void queue_wake_sender_on_free_slot(rtos_queue_t *queue)
{
    rtos_wait_node_t *const sender =
        queue_take_waiter(&queue->send_wait_head, queue, RTOS_WAIT_QUEUE_SEND);
    if (sender != NULL) {
        queue_storage_push(queue, sender->payload.queue.buffer, sender->flags);
        queue->count++;
        queue_finish_wait(sender, RTOS_OK);
    }
}

/* 在首次实际阻塞时固定相对超时，防御性重试不能重新获得整段预算。 */
static inline rtos_tick_t queue_wait_budget(const rtos_deadline_t *deadline,
                                           rtos_deadline_t *retry, rtos_tick_t timeout)
{
    if (deadline != NULL) {
        return rtos_deadline_remaining(*deadline);
    }

    if (timeout != RTOS_NO_WAIT) {
        retry->start = rtos_kernel.tick_count;
        retry->budget = timeout > RTOS_INTERNAL_TICK_MAX_FINITE ? RTOS_WAIT_FOREVER : timeout;
    }

    return timeout;
}

static rtos_status_t queue_send(rtos_queue_t *queue, const void *item, rtos_tick_t timeout,
                                rtos_bool_t to_front, const rtos_deadline_t *deadline)
{
    if ((queue == NULL) || (item == NULL)) {
        return RTOS_ERR_NULL;
    }
    const rtos_bool_t is_in_isr =
        ((RTOS_CONFIG_ASSERT_ENABLED != 0) || (timeout != RTOS_NO_WAIT))
        ? RTOS_PORT_IN_ISR() : RTOS_FALSE;
    RTOS_ASSERT_ISR_STATE_OK(is_in_isr);
    if (queue->is_initialized == 0U) {
        return RTOS_ERR_PARAM;
    }

    if ((is_in_isr != RTOS_FALSE) && (timeout != RTOS_NO_WAIT)) {
        return RTOS_ERR_ISR;
    }

    RTOS_PORT_ENTER_CRITICAL();
    /* 合法 ISR 可能在快速检查后关闭队列，进临界区后须重新校验。 */
    if (queue->is_initialized == 0U) {
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_ERR_PARAM;
    }

    /* 接收者仅在队列为空时等待，队首和队尾发送均可直接交付。 */
    rtos_wait_node_t *const receiver =
        queue_take_waiter(&queue->recv_wait_head, queue, RTOS_WAIT_QUEUE_RECV);
    if (receiver != NULL) {
        queue_copy_item(receiver->payload.queue.buffer, item, queue->item_size);
        queue_finish_wait(receiver, RTOS_OK);
        RTOS_PORT_EXIT_CRITICAL();
        return RTOS_OK;
    }

    rtos_deadline_t retry;

    for (;;) {
        if (queue->count < queue->capacity) {
            queue_storage_push(queue, item, (uint8_t)to_front);
            queue->count++;
            RTOS_PORT_EXIT_CRITICAL();
            return RTOS_OK;
        }

        timeout = queue_wait_budget(deadline, &retry, timeout);
        if (timeout == RTOS_NO_WAIT) {
            RTOS_PORT_EXIT_CRITICAL();
            return RTOS_ERR_TIMEOUT;
        }
        const rtos_status_t block_status = rtos_internal_block_permitted();
        if (block_status != RTOS_OK) {
            RTOS_PORT_EXIT_CRITICAL();
            return block_status;
        }

        rtos_tcb_t *const task = rtos_kernel.current_tcb;
        task->wait_node.payload.queue.buffer = (void *)item;
        task->wait_node.payload.queue.size = queue->item_size;
        task->wait_node.flags = (uint8_t)to_front;
        rtos_internal_wait_begin(task, queue, &queue->send_wait_head, RTOS_WAIT_QUEUE_SEND);
        rtos_sched_block(task, timeout);
        rtos_sched_schedule();
        RTOS_PORT_EXIT_CRITICAL();

        const rtos_status_t result = task->wait_result;
        if ((result != RTOS_OK) || (task->wait_node.payload.queue.buffer == NULL)) {
            return result;
        }

        if (deadline == NULL) {
            deadline = &retry;
        }

        RTOS_PORT_ENTER_CRITICAL();
        if (queue->is_initialized == 0U) {
            RTOS_PORT_EXIT_CRITICAL();
            return RTOS_ERR_PARAM;
        }
    }
}

rtos_status_t rtos_queue_send(rtos_queue_t *queue, const void *item, rtos_tick_t timeout,
                              rtos_bool_t to_front)
{
    return queue_send(queue, item, timeout, to_front, NULL);
}

rtos_status_t rtos_queue_send_until(rtos_queue_t *queue, const void *item,
                                    rtos_deadline_t deadline, rtos_bool_t to_front)
{
    return queue_send(queue, item, RTOS_WAIT_FOREVER, to_front, &deadline);
}

static rtos_status_t queue_recv(rtos_queue_t *queue, void *item, rtos_tick_t timeout,
                                const rtos_deadline_t *deadline)
{
    rtos_deadline_t retry;

    if ((queue == NULL) || (item == NULL)) {
        return RTOS_ERR_NULL;
    }
    const rtos_bool_t is_in_isr =
        ((RTOS_CONFIG_ASSERT_ENABLED != 0) || (timeout != RTOS_NO_WAIT))
        ? RTOS_PORT_IN_ISR() : RTOS_FALSE;
    RTOS_ASSERT_ISR_STATE_OK(is_in_isr);
    if (queue->is_initialized == 0U) {
        return RTOS_ERR_PARAM;
    }

    if ((is_in_isr != RTOS_FALSE) && (timeout != RTOS_NO_WAIT)) {
        return RTOS_ERR_ISR;
    }

    for (;;) {
        RTOS_PORT_ENTER_CRITICAL();
        /* 首次进入和防御性重试都需要重新校验队列是否有效。 */
        if (queue->is_initialized == 0U) {
            RTOS_PORT_EXIT_CRITICAL();
            return RTOS_ERR_PARAM;
        }
        if (queue->count > 0U) {
            queue_storage_pop(queue, item);
            queue->count--;
            queue_wake_sender_on_free_slot(queue);
            RTOS_PORT_EXIT_CRITICAL();
            return RTOS_OK;
        }
        timeout = queue_wait_budget(deadline, &retry, timeout);
        if (timeout == RTOS_NO_WAIT) {
            RTOS_PORT_EXIT_CRITICAL();
            return RTOS_ERR_TIMEOUT;
        }
        const rtos_status_t block_status = rtos_internal_block_permitted();
        if (block_status != RTOS_OK) {
            RTOS_PORT_EXIT_CRITICAL();
            return block_status;
        }

        rtos_tcb_t *const task = rtos_kernel.current_tcb;
        task->wait_node.payload.queue.buffer = item;
        task->wait_node.payload.queue.size = queue->item_size;
        rtos_internal_wait_begin(task, queue, &queue->recv_wait_head, RTOS_WAIT_QUEUE_RECV);
        rtos_sched_block(task, timeout);
        rtos_sched_schedule();
        RTOS_PORT_EXIT_CRITICAL();

        const rtos_status_t result = task->wait_result;
        if ((result != RTOS_OK) || (task->wait_node.payload.queue.buffer == NULL)) {
            return result;
        }

        if (deadline == NULL) {
            deadline = &retry;
        }
    }
}

rtos_status_t rtos_queue_recv(rtos_queue_t *queue, void *item, rtos_tick_t timeout)
{
    return queue_recv(queue, item, timeout, NULL);
}

rtos_status_t rtos_queue_recv_until(rtos_queue_t *queue, void *item, rtos_deadline_t deadline)
{
    return queue_recv(queue, item, RTOS_WAIT_FOREVER, &deadline);
}

rtos_status_t rtos_internal_queue_recv_until(rtos_queue_t *queue, void *item,
                                             rtos_tick_t deadline)
{
    return rtos_queue_recv_until(queue, item, rtos_deadline_at(deadline));
}

uint32_t rtos_queue_get_count(const rtos_queue_t *queue)
{
    return (queue != NULL) ? queue->count : 0U;
}

uint32_t rtos_queue_get_free(const rtos_queue_t *queue)
{
    if (queue == NULL) {
        return 0U;
    }
    return (queue->capacity > queue->count) ? (queue->capacity - queue->count) : 0U;
}

rtos_status_t rtos_queue_deinit(rtos_queue_t *queue)
{
    if (queue == NULL) {
        return RTOS_ERR_NULL;
    }
    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    rtos_internal_wake_all(&queue->send_wait_head, RTOS_ERR_DELETED);
    rtos_internal_wake_all(&queue->recv_wait_head, RTOS_ERR_DELETED);
    queue->is_initialized = 0U;
    RTOS_PORT_EXIT_CRITICAL();
    return RTOS_OK;
}
