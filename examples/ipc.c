/**
 * @file ipc.c
 * @brief Separate, persistent queue/semaphore/mutex/event usage examples.
 */
#include "ai_examples.h"

#include <stdatomic.h>

static rtos_queue_t sample_queue;
static uint32_t queue_storage[4];
static rtos_sem_t signal;
static rtos_mutex_t sample_mutex;
static uint32_t protected_value;
static rtos_event_t sample_event;

rtos_status_t ai_example_prepare_queue(void)
{
    return rtos_queue_init(&sample_queue, queue_storage,
        (uint32_t)sizeof(queue_storage[0]), 4U);
}

rtos_status_t ai_example_queue_roundtrip(uint32_t sample, uint32_t *received)
{
    if (received == NULL) {
        return RTOS_ERR_NULL;
    }
    rtos_status_t status = rtos_queue_send(&sample_queue, &sample,
        RTOS_NO_WAIT, RTOS_FALSE);
    if (status != RTOS_OK) {
        return status;
    }
    uint32_t result = 0U;
    status = rtos_queue_recv(&sample_queue, &result, RTOS_NO_WAIT);
    if (status == RTOS_OK) {
        *received = result;
    }
    return status;
}

rtos_status_t ai_example_queue_send_from_irq(uint32_t sample)
{
    return rtos_queue_send(&sample_queue, &sample, RTOS_NO_WAIT, RTOS_FALSE);
}

rtos_status_t ai_example_prepare_signal(void)
{
    return rtos_sem_init(&signal, 0U, 1U);
}

rtos_status_t ai_example_signal_from_irq(void)
{
    return rtos_sem_give(&signal);
}

rtos_status_t ai_example_wait_signal(void)
{
    return rtos_sem_take(&signal, 10U);
}

rtos_status_t ai_example_prepare_mutex(void)
{
    return rtos_mutex_init(&sample_mutex);
}

rtos_status_t ai_example_mutex_update(uint32_t value)
{
    rtos_status_t status = rtos_mutex_take(&sample_mutex, 10U);
    if (status != RTOS_OK) {
        return status;
    }
    protected_value = value;
    return rtos_mutex_give(&sample_mutex);
}

rtos_status_t ai_example_prepare_event(void)
{
    return rtos_event_init(&sample_event);
}

rtos_event_bits_t ai_example_set_event_from_irq(void)
{
    return rtos_event_set(&sample_event, 3U);
}

rtos_event_bits_t ai_example_wait_event(void)
{
    return rtos_event_wait(&sample_event, 3U,
        RTOS_EVENT_WAIT_ALL | RTOS_EVENT_CLEAR_ON_EXIT, 10U);
}

/* 单核、一个生产 IRQ、一个消费任务。存储和信号量均与应用同寿命。 */
enum { SAMPLE_COUNT = 64U };

static uint32_t s_samples[SAMPLE_COUNT];
static _Atomic uint32_t s_written;
static _Atomic uint32_t s_read;
static rtos_sem_t s_available;
static bool s_initialized;

rtos_status_t ai_example_sample_init(void)
{
    if (s_initialized) {
        return RTOS_ERR_ALREADY;
    }

    const rtos_status_t status = rtos_sem_init(&s_available, 0U, 1U);

    s_initialized = (status == RTOS_OK);

    return status;
}

rtos_status_t ai_example_sample_push_irq(uint32_t sample)
{
    if (!s_initialized || RTOS_PORT_IN_ISR() == RTOS_FALSE) {
        return RTOS_ERR_PARAM;
    }

    const uint32_t write = atomic_load_explicit(&s_written, memory_order_relaxed);
    const uint32_t read = atomic_load_explicit(&s_read, memory_order_acquire);

    if (write - read >= SAMPLE_COUNT) {
        return RTOS_ERR_OVERFLOW;
    }

    s_samples[write % SAMPLE_COUNT] = sample;
    atomic_store_explicit(&s_written, write + 1U, memory_order_release);
    if (write == read) {
        /* 信号量只提示有数据。消费者主动排空后，上一次提示可能仍在。 */
        const rtos_status_t status = rtos_sem_give(&s_available);

        if (status != RTOS_OK && status != RTOS_ERR_OVERFLOW) {
            /* 单核下，生产中断返回前唯一消费者不可能执行。 */
            atomic_store_explicit(&s_written, write, memory_order_release);
            return status;
        }
    }

    return RTOS_OK;
}

rtos_status_t ai_example_sample_read(uint32_t *output, uint32_t capacity, uint32_t *received)
{
    if (output == NULL || received == NULL) {
        return RTOS_ERR_NULL;
    }

    if (!s_initialized || capacity == 0U) {
        return RTOS_ERR_PARAM;
    }

    if (RTOS_PORT_IN_ISR() != RTOS_FALSE) {
        return RTOS_ERR_ISR;
    }

    const uint32_t read = atomic_load_explicit(&s_read, memory_order_relaxed);
    uint32_t count;

    for (;;) {
        count = atomic_load_explicit(&s_written, memory_order_acquire) - read;
        if (count != 0U) {
            break;
        }

        const rtos_status_t status = rtos_sem_take(&s_available, RTOS_WAIT_FOREVER);

        if (status != RTOS_OK) {
            return status;
        }
    }

    if (count > capacity) {
        count = capacity;
    }

    for (uint32_t i = 0U; i < count; ++i) {
        output[i] = s_samples[(read + i) % SAMPLE_COUNT];
    }

    /* 最后一次读取完成才能允许中断复用这些槽。 */
    atomic_store_explicit(&s_read, read + count, memory_order_release);
    *received = count;

    return RTOS_OK;
}
