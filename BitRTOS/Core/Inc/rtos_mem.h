/**
 * @file    rtos_mem.h
 * @brief   固定块内存池接口(保留 rtos_mem.h 名称以兼容现有应用)。
 *
 * @details 固定块内存池(Fixed Block Pool)提供 O(1) 分配，无碎片。
 *          每个池内块大小固定，独立实现位于 Memory/rtos_mempool.c。
 *          本模块不依赖通用堆，RTOS_CONFIG_USE_HEAP=0 时仍可使用。
 *          固定块池用于应用层需要动态分配等长结构的场景(如网络数据包)。
 */
#ifndef RTOS_MEM_H_
#define RTOS_MEM_H_

#include <stddef.h>
#include <stdint.h>

#include "rtos_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @struct rtos_mempool
 * @brief  固定块内存池。
 */
typedef struct rtos_mempool {
    uint8_t *pool_base; /**< 池起始地址。 */
    uint32_t block_size; /**< 单块大小(已含对齐填充)。 */
    uint32_t block_count; /**< 块数。 */
    volatile uint32_t free_count; /**< 空闲块数。 */
    void *free_list; /**< 空闲链表头(指向第一个空闲块)。 */
    uint32_t *alloc_bitmap; /**< 可选的占用位图，NULL 时使用空闲链查重。 */
} rtos_mempool_t;

/** @brief 调用方提供的占用位图配置，初始化后仅保留 bitmap 指针。 */
typedef struct rtos_mempool_index {
    uint32_t *bitmap; /**< 可写、自然对齐的位图，置位表示对应块已分配。 */
    uint32_t word_count; /**< bitmap 容量，单位为 uint32_t 字。 */
} rtos_mempool_index_t;

/**
 * @brief 初始化内存池。
 * @param pool        池对象。
 * @param base        用户提供的存储区基址，按指针类型自然对齐，F446 为 4 字节。
 * @param block_size  每块大小(字节)。
 * @param block_count 块数。
 * @note 存储区至少包含 block_count 个实际块。每块先取 block_size 与指针大小的较大值，
 *       再向上舍入到指针对齐边界。
 *       接口不接收存储区容量，调用方必须提供足够空间。
 *       存储区不得和池对象重叠；重叠时返回 RTOS_ERR_PARAM，不改写两者。
 *       pool 和 base 在使用期间必须保持有效；池自动登记到性能统计表，
 *       因此 pool 需保持有效直到性能监视器重新初始化。
 */
rtos_status_t rtos_mempool_init(rtos_mempool_t *pool, void *base, uint32_t block_size,
                                uint32_t block_count);

/**
 * @brief 用外部位图初始化固定块池，保留重复释放检查，使分配和释放均为 O(1)。
 * @param[out] pool 控制块，寿命及性能登记规则同 rtos_mempool_init。
 * @param[in,out] base 可写块存储，尺寸和对齐要求同 rtos_mempool_init。
 * @param[in] block_size 请求的每块字节数。
 * @param[in] block_count 块数，必须非零。
 * @param[in] index 提供至少向上取整的 block_count / 32 个字。
 * @return RTOS_OK 成功。参数、容量、位图对齐或区域重叠错误返回 RTOS_ERR_PARAM。
 * @note 初始化清零所需的位图字。位图不得与池控制块或块存储重叠，使用期间
 *       须保持有效且由池独占。重新初始化前必须收回全部块并停止所有访问。
 */
rtos_status_t rtos_mempool_init_indexed(rtos_mempool_t *pool, void *base, uint32_t block_size,
                                        uint32_t block_count, const rtos_mempool_index_t *index);

/**
 * @brief 分配一块(固定大小，O(1))。
 * @return 块指针，NULL 表示池空。
 */
void *rtos_mempool_alloc(rtos_mempool_t *pool);

/**
 * @brief 释放块。
 * @param pool 池。
 * @param block 之前分配的块指针。
 * @return 双重释放返回 RTOS_ERR_ALREADY；内部地址返回 RTOS_ERR_PARAM。
 * @note 普通池最坏 O(block_count)，带占用位图的池为 O(1)。
 */
rtos_status_t rtos_mempool_free(rtos_mempool_t *pool, void *block);

/** @brief 查询空闲块数。 */
uint32_t rtos_mempool_get_free(const rtos_mempool_t *pool);

#ifdef __cplusplus
}
#endif

#endif /* RTOS_MEM_H_ */
