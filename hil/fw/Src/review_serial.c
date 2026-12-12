/**
 * @file    review_serial.c
 * @brief   F446 单发送者测试的 UART 发送记录，供调试探针独立核对。
 *
 * @details 专用固件只由 main 和随后接管的控制线程通过阻塞式 HAL 发送。
 *          记录 HAL 成功完成的请求原文。超时请求可能已部分发出，不记为成功。
 *          原始故障报告直接写寄存器，不经过此记录。采样时应停核或确认完成。
 */
#if defined(RTOS_HIL_REVIEW_WITNESS)

#include "review_serial.h"

#include <stdbool.h>
#include <stddef.h>

#include "usart.h"

#define REVIEW_SERIAL_MAGIC UINT32_C(0x52565731)

enum {
    REVIEW_SERIAL_CAPACITY = 4096U,
    REVIEW_SERIAL_HEADER_WORDS = 24U,
};

/** @brief F446 小端记录，24 个 32 位头字段之后紧跟已成功发送的字节前缀。 */
typedef struct review_serial_witness {
    uint32_t magic;
    uint32_t boot_count;
    uint32_t boot_inverse;
    uint32_t reset_csr;
    uint32_t previous_stage;
    uint32_t previous_done;
    uint32_t previous_sent_bytes;
    uint32_t stage;
    uint32_t checks;
    uint32_t failed_checks;
    uint32_t requests;
    uint32_t requested_bytes;
    uint32_t successes;
    uint32_t sent_bytes;
    uint32_t failures;
    uint32_t overflow_bytes;
    uint32_t stored_bytes;
    uint32_t last_status;
    uint32_t last_size;
    uint32_t in_flight;
    uint32_t done;
    uint32_t previous_requests;
    uint32_t previous_failures;
    uint32_t previous_reset_csr;
    uint8_t shadow[REVIEW_SERIAL_CAPACITY];
} review_serial_witness_t;

_Static_assert(offsetof(review_serial_witness_t, shadow) ==
               REVIEW_SERIAL_HEADER_WORDS * sizeof(uint32_t), "Unexpected witness header");
_Static_assert(sizeof(review_serial_witness_t) == 4192U, "Unexpected witness size");

/** @brief 唯一对外观测符号，置于 HIL 专用 NOLOAD 段，不占用启动栈。 */
__attribute__((section(".noinit.review_serial"), used, aligned(8)))
volatile review_serial_witness_t g_review_witness;

extern HAL_StatusTypeDef __real_HAL_UART_Transmit(UART_HandleTypeDef *huart, const uint8_t *data,
                                                  uint16_t size, uint32_t timeout);
HAL_StatusTypeDef __wrap_HAL_UART_Transmit(UART_HandleTypeDef *huart, const uint8_t *data,
                                          uint16_t size, uint32_t timeout);

void review_serial_boot(void)
{
    const uint32_t csr = RCC->CSR;
    const bool retained = ((csr & (RCC_CSR_PORRSTF | RCC_CSR_BORRSTF)) == 0U) &&
                          (g_review_witness.magic == REVIEW_SERIAL_MAGIC) &&
                          (g_review_witness.boot_count != 0U) &&
                          (g_review_witness.boot_count != UINT32_MAX) &&
                          (g_review_witness.boot_inverse == ~g_review_witness.boot_count) &&
                          (g_review_witness.stage >= REVIEW_SERIAL_BOOT) &&
                          (g_review_witness.stage <= REVIEW_SERIAL_DONE);
    const uint32_t boot = retained ? (g_review_witness.boot_count + 1U) : 1U;

    /* 首次下载时 SRAM 可能来自其他固件。校验通过后才保留上一轮摘要。
     * 主动清除粘滞标志，使下一轮能独立解释复位来源。 */
    RCC->CSR |= RCC_CSR_RMVF;
    g_review_witness.magic = 0U;
    g_review_witness.previous_stage = retained ? g_review_witness.stage : 0U;
    g_review_witness.previous_done = retained ? g_review_witness.done : 0U;
    g_review_witness.previous_sent_bytes = retained ? g_review_witness.sent_bytes : 0U;
    g_review_witness.previous_requests = retained ? g_review_witness.requests : 0U;
    g_review_witness.previous_failures = retained ? g_review_witness.failures : 0U;
    g_review_witness.previous_reset_csr = retained ? g_review_witness.reset_csr : 0U;
    g_review_witness.boot_count = boot;
    g_review_witness.boot_inverse = ~boot;
    g_review_witness.reset_csr = csr;
    g_review_witness.stage = REVIEW_SERIAL_BOOT;
    g_review_witness.checks = 0U;
    g_review_witness.failed_checks = 0U;
    g_review_witness.requests = 0U;
    g_review_witness.requested_bytes = 0U;
    g_review_witness.successes = 0U;
    g_review_witness.sent_bytes = 0U;
    g_review_witness.failures = 0U;
    g_review_witness.overflow_bytes = 0U;
    g_review_witness.stored_bytes = 0U;
    g_review_witness.last_status = HAL_OK;
    g_review_witness.last_size = 0U;
    g_review_witness.in_flight = 0U;
    g_review_witness.done = 0U;
    for (uint32_t i = 0U; i < REVIEW_SERIAL_CAPACITY; ++i) {
        g_review_witness.shadow[i] = 0U;
    }

    __DMB();
    g_review_witness.magic = REVIEW_SERIAL_MAGIC;
    __DSB();
}

#if defined(RTOS_HIL_REVIEW_STALL)
volatile uint32_t g_review_primask;
#endif

void review_serial_stage(review_serial_phase_t phase)
{
    g_review_witness.stage = (uint32_t)phase;
#if defined(RTOS_HIL_REVIEW_REBOOT) && (RTOS_HIL_REVIEW_REBOOT == 1)
    /* 仅负对照在互斥超时阶段前重启。上一轮同阶段中断时继续完成本轮。 */
    if ((phase == REVIEW_SERIAL_EXPIRY) &&
        (g_review_witness.previous_stage != REVIEW_SERIAL_EXPIRY)) {
        __DSB();
        NVIC_SystemReset();
    }
#if defined(RTOS_HIL_REVIEW_STALL)
    /* 专用负例。第二次进入同一位置后冻结节拍，等待独立 SWD 读取现场。 */
    if (phase == REVIEW_SERIAL_EXPIRY) {
        __disable_irq();
        g_review_primask = __get_PRIMASK();
        __DSB();
        for (;;) {
            __WFI();
        }
    }
#endif
#endif

    if (phase == REVIEW_SERIAL_DONE) {
        __DMB();
        g_review_witness.done = 1U;
    }
}

void review_serial_checks(uint32_t checks, uint32_t failures)
{
    g_review_witness.checks = checks;
    g_review_witness.failed_checks = failures;
}

/**
 * @brief 保留本轮成功请求的前 4096 字节，尾部超额部分单独计数。
 * @param [in] data 本次已完成的 USART2 发送缓冲。
 * @param [in] size 请求长度，单位字节。
 */
static void record_success(const uint8_t *data, uint32_t size)
{
    const uint32_t start = g_review_witness.stored_bytes;
    const uint32_t available = REVIEW_SERIAL_CAPACITY - start;
    const uint32_t copied = size < available ? size : available;

    for (uint32_t i = 0U; i < copied; ++i) {
        g_review_witness.shadow[start + i] = data[i];
    }

    ++g_review_witness.successes;
    g_review_witness.sent_bytes += size;
    g_review_witness.stored_bytes = start + copied;
    g_review_witness.overflow_bytes += size - copied;
}

/**
 * @brief 拦截 USART2 的阻塞发送，其他串口原样转交 HAL。
 * @param [in,out] huart UART 控制块。
 * @param [in] data 本次调用期间有效的 8 位发送数据。
 * @param [in] size 发送字节数。
 * @param [in] timeout HAL 超时值，单位毫秒。
 * @return HAL 原始状态。显式负对照仅模拟一次 HAL_BUSY。
 */
HAL_StatusTypeDef __wrap_HAL_UART_Transmit(UART_HandleTypeDef *huart, const uint8_t *data,
                                          uint16_t size, uint32_t timeout)
{
    if (huart != &huart2) {
        return __real_HAL_UART_Transmit(huart, data, size, timeout);
    }

    g_review_witness.in_flight = 1U;
    ++g_review_witness.requests;
    g_review_witness.requested_bytes += size;

    HAL_StatusTypeDef status;
#if defined(RTOS_HIL_REVIEW_TX_FAIL) && (RTOS_HIL_REVIEW_TX_FAIL == 1)
    static bool injected;

    if (!injected && (g_review_witness.stage == REVIEW_SERIAL_EXPIRY)) {
        injected = true;
        status = HAL_BUSY;
    } else
#endif
    {
        status = __real_HAL_UART_Transmit(huart, data, size, timeout);
    }

    /* 发生错误后保留最近一次失败状态和请求长度，避免被后续成功覆盖。 */
    if ((status != HAL_OK) || (g_review_witness.failures == 0U)) {
        g_review_witness.last_status = (uint32_t)status;
        g_review_witness.last_size = size;
    }

    if (status == HAL_OK) {
        record_success(data, size);
    } else {
        ++g_review_witness.failures;
    }

    __DMB();
    g_review_witness.in_flight = 0U;

    return status;
}

#endif /* RTOS_HIL_REVIEW_WITNESS */
