/**
 * @file rtos_mempool.c
 * @brief 固定块池。空闲块内保存后继指针，用户可补充每块一位的占用索引。
 * @details 普通池扫描空闲链检查重复释放，索引池直接检查位图。
 *          两种模式均在同一临界区内提交链、计数和占用状态。
 */
#include "rtos_mem.h"

#include <stdbool.h>
#include <string.h>

#include "rtos_perf.h"
#include "rtos_port.h"
#include "rtos_task.h"

enum { POOL_WORD_BITS = 32U };

static bool pool_regions_overlap(uintptr_t first, size_t first_size,
                                 uintptr_t second, size_t second_size)
{
    if (first <= second) {
        return second - first < first_size;
    }

    return first - second < second_size;
}

static bool pool_bitmap_valid(const rtos_mempool_index_t *index, uint32_t words,
                              const rtos_mempool_t *pool, const void *base, uint32_t span)
{
    const uintptr_t start = (uintptr_t)index->bitmap;
    const size_t bytes = words * sizeof(*index->bitmap);

    return index->bitmap != NULL && index->word_count >= words &&
           start % _Alignof(uint32_t) == 0U && start <= UINTPTR_MAX - bytes &&
           !pool_regions_overlap(start, bytes, (uintptr_t)base, span) &&
           !pool_regions_overlap(start, bytes, (uintptr_t)pool, sizeof(*pool));
}

static rtos_status_t pool_init(rtos_mempool_t *pool, void *base, uint32_t block_size,
                               uint32_t block_count, const rtos_mempool_index_t *index)
{
    if (pool == NULL || base == NULL || block_size == 0U || block_count == 0U) {
        return RTOS_ERR_PARAM;
    }

    const uint32_t mask = (uint32_t)_Alignof(void *) - 1U;
    const uint32_t minimum = block_size < sizeof(void *) ? (uint32_t)sizeof(void *) : block_size;

    if (minimum > UINT32_MAX - mask || ((uintptr_t)base & mask) != 0U) {
        return RTOS_ERR_PARAM;
    }

    const uint32_t aligned = (minimum + mask) & ~mask;

    if (block_count > UINT32_MAX / aligned) {
        return RTOS_ERR_PARAM;
    }

    const uint32_t span = aligned * block_count;
    const uint32_t words = (block_count - 1U) / POOL_WORD_BITS + 1U;

    if ((uintptr_t)base > UINTPTR_MAX - span ||
        pool_regions_overlap((uintptr_t)base, span, (uintptr_t)pool, sizeof(*pool))) {
        return RTOS_ERR_PARAM;
    }

    if (index != NULL && !pool_bitmap_valid(index, words, pool, base, span)) {
        return RTOS_ERR_PARAM;
    }

    uint32_t *const bitmap = index != NULL ? index->bitmap : NULL;
    void *head = NULL;

    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    pool->pool_base = base;
    pool->block_size = aligned;
    pool->block_count = block_count;
    pool->free_count = block_count;
    pool->alloc_bitmap = bitmap;
    if (bitmap != NULL) {
        (void)memset(bitmap, 0, words * sizeof(*bitmap));
    }

    /* 通过字节复制存取后继，不假定用户存储区的 C 对象类型。 */
    for (uint32_t i = 0U; i < block_count; ++i) {
        void *const node = pool->pool_base + i * aligned;

        (void)memcpy(node, &head, sizeof(head));
        head = node;
    }

    pool->free_list = head;
    RTOS_PORT_EXIT_CRITICAL();
    rtos_perf_register_pool(pool);

    return RTOS_OK;
}

rtos_status_t rtos_mempool_init(rtos_mempool_t *pool, void *base, uint32_t block_size,
                                uint32_t block_count)
{
    return pool_init(pool, base, block_size, block_count, NULL);
}

rtos_status_t rtos_mempool_init_indexed(rtos_mempool_t *pool, void *base, uint32_t block_size,
                                        uint32_t block_count, const rtos_mempool_index_t *index)
{
    if (index == NULL) {
        return RTOS_ERR_PARAM;
    }

    return pool_init(pool, base, block_size, block_count, index);
}

/* 同时检查完整块边界，绝不使用调用方提供的任意地址索引位图。 */
static bool pool_block_index(const rtos_mempool_t *pool, const void *block, uint32_t *position)
{
    const uintptr_t address = (uintptr_t)block;
    const uintptr_t start = (uintptr_t)pool->pool_base;
    const uint32_t size = pool->block_size;

    if (size == 0U || pool->block_count > UINT32_MAX / size || address < start) {
        return false;
    }

    const uintptr_t offset = address - start;

    if (offset >= size * pool->block_count || offset % size != 0U) {
        return false;
    }

    *position = (uint32_t)(offset / size);

    return true;
}

static bool pool_claim_index(const rtos_mempool_t *pool, const void *block)
{
    uint32_t position;

    if (!pool_block_index(pool, block, &position)) {
        return false;
    }

    uint32_t *const word = &pool->alloc_bitmap[position / POOL_WORD_BITS];
    const uint32_t mask = UINT32_C(1) << (position % POOL_WORD_BITS);

    if ((*word & mask) != 0U) {
        return false;
    }

    *word |= mask;

    return true;
}

void *rtos_mempool_alloc(rtos_mempool_t *pool)
{
    if (pool == NULL) {
        return NULL;
    }

    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    void *block = pool->free_list;

    if (block != NULL && pool->free_count != 0U &&
        (pool->alloc_bitmap == NULL || pool_claim_index(pool, block))) {
        (void)memcpy(&pool->free_list, block, sizeof(pool->free_list));
        --pool->free_count;
    } else {
        block = NULL;
    }

    RTOS_PORT_EXIT_CRITICAL();

    return block;
}

static rtos_status_t pool_check_release(const rtos_mempool_t *pool, void *block, uint32_t position)
{
    if (pool->alloc_bitmap != NULL) {
        uint32_t *const word = &pool->alloc_bitmap[position / POOL_WORD_BITS];
        const uint32_t mask = UINT32_C(1) << (position % POOL_WORD_BITS);

        if ((*word & mask) == 0U) {
            return RTOS_ERR_ALREADY;
        }

        if (pool->free_count >= pool->block_count) {
            return RTOS_ERR_PARAM;
        }

        *word &= ~mask;

        return RTOS_OK;
    }

    void *node = pool->free_list;

    for (uint32_t i = 0U; node != NULL && i < pool->block_count; ++i) {
        if (node == block) {
            return RTOS_ERR_ALREADY;
        }

        (void)memcpy(&node, node, sizeof(node));
    }

    return node == NULL && pool->free_count < pool->block_count ? RTOS_OK : RTOS_ERR_PARAM;
}

rtos_status_t rtos_mempool_free(rtos_mempool_t *pool, void *block)
{
    if (pool == NULL || block == NULL) {
        return RTOS_ERR_NULL;
    }

    uint32_t position;

    if (!pool_block_index(pool, block, &position)) {
        return RTOS_ERR_PARAM;
    }

    RTOS_ASSERT_ISR_OK();
    RTOS_PORT_ENTER_CRITICAL();
    const rtos_status_t status = pool_check_release(pool, block, position);

    if (status == RTOS_OK) {
        (void)memcpy(block, &pool->free_list, sizeof(pool->free_list));
        pool->free_list = block;
        ++pool->free_count;
    }

    RTOS_PORT_EXIT_CRITICAL();

    return status;
}

uint32_t rtos_mempool_get_free(const rtos_mempool_t *pool)
{
    return pool != NULL ? pool->free_count : 0U;
}
