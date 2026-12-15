/**
 * @file memory.c
 * @brief Matched heap ownership and a persistent fixed-block pool.
 */
#include "ai_examples.h"

#include <string.h>

static rtos_mempool_t sample_pool;
static _Alignas(8) uint8_t pool_storage[4][64];

#if RTOS_CONFIG_USE_HEAP
rtos_status_t ai_example_heap_use(uint32_t bytes, uint32_t *last_byte)
{
    if (last_byte == NULL) {
        return RTOS_ERR_NULL;
    }
    if (bytes == 0U) {
        return RTOS_ERR_PARAM;
    }
    uint8_t *buffer = (uint8_t *)rtos_heap_alloc(bytes);
    if (buffer == NULL) {
        return RTOS_ERR_NO_MEM;
    }
    memset(buffer, 0x5A, (size_t)bytes);
    uint32_t value = (uint32_t)buffer[bytes - 1U];
    rtos_heap_free(buffer);
    *last_byte = value;
    return RTOS_OK;
}
#endif

rtos_status_t ai_example_prepare_pool(void)
{
    /* The performance registry can retain &sample_pool for later observations. */
    return rtos_mempool_init(&sample_pool, pool_storage, 64U, 4U);
}

rtos_status_t ai_example_pool_use(void)
{
    void *block = rtos_mempool_alloc(&sample_pool);
    if (block == NULL) {
        return RTOS_ERR_NO_MEM;
    }
    memset(block, 0x3C, 64U);
    return rtos_mempool_free(&sample_pool, block);
}

enum {
    FRAME_BLOCKS = 8U,
    FRAME_BYTES = 128U,
    FRAME_QUEUE_DEPTH = 4U,
    FRAME_WAIT_TICKS = 10U,
};

typedef struct frame_descriptor {
    uint8_t *data;
    uint32_t size;
} frame_descriptor_t;

static rtos_mempool_t frame_pool;
static _Alignas(8) uint8_t frame_storage[FRAME_BLOCKS][FRAME_BYTES];
static uint32_t frame_bitmap[(FRAME_BLOCKS + 31U) / 32U];
static rtos_queue_t frame_queue;
static frame_descriptor_t descriptors[FRAME_QUEUE_DEPTH];

rtos_status_t ai_example_frame_prepare(void)
{
    const rtos_mempool_index_t index = {
        .bitmap = frame_bitmap,
        .word_count = (uint32_t)(sizeof(frame_bitmap) / sizeof(frame_bitmap[0])),
    };
    const rtos_status_t status =
        rtos_mempool_init_indexed(&frame_pool, frame_storage, FRAME_BYTES, FRAME_BLOCKS, &index);

    if (status != RTOS_OK) {
        return status;
    }

    return rtos_queue_init(&frame_queue, descriptors, sizeof(descriptors[0]), FRAME_QUEUE_DEPTH);
}

rtos_status_t ai_example_frame_publish(const uint8_t *data, uint32_t size)
{
    if (data == NULL) {
        return RTOS_ERR_NULL;
    }

    if (size == 0U || size > FRAME_BYTES) {
        return RTOS_ERR_PARAM;
    }

    frame_descriptor_t frame = {.data = rtos_mempool_alloc(&frame_pool), .size = size};

    if (frame.data == NULL) {
        return RTOS_ERR_NO_MEM;
    }

    /* Payload copying is outside the queue lock. In an IRQ budget for the entire copy. */
    (void)memcpy(frame.data, data, size);
    const rtos_status_t sent = rtos_queue_send(&frame_queue, &frame, RTOS_NO_WAIT, RTOS_FALSE);

    if (sent != RTOS_OK) {
        const rtos_status_t returned = rtos_mempool_free(&frame_pool, frame.data);

        return returned == RTOS_OK ? sent : returned;
    }

    /* A higher-priority receiver may already have returned or reused this block. */
    return RTOS_OK;
}

rtos_status_t ai_example_frame_consume(uint32_t *checksum)
{
    if (checksum == NULL) {
        return RTOS_ERR_NULL;
    }

    frame_descriptor_t frame;
    const rtos_status_t received = rtos_queue_recv(&frame_queue, &frame, FRAME_WAIT_TICKS);

    if (received != RTOS_OK) {
        return received;
    }

    uint32_t sum = 0U;

    for (uint32_t i = 0U; i < frame.size; ++i) {
        sum += frame.data[i];
    }

    const rtos_status_t returned = rtos_mempool_free(&frame_pool, frame.data);

    if (returned != RTOS_OK) {
        return returned;
    }

    *checksum = sum;

    return RTOS_OK;
}
