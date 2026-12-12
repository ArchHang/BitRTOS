/**
 * @file review_tx.c
 * @brief 通过真实 _write 路径验证 HAL 发送失败、长度边界和无重放恢复。
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

#include "main.h"
#include "usart.h"

int _write(int file, char *ptr, int len);
void review_tx(void *arg);
HAL_StatusTypeDef __real_HAL_UART_Transmit(UART_HandleTypeDef *uart, const uint8_t *data,
                                           uint16_t size, uint32_t timeout);
HAL_StatusTypeDef __wrap_HAL_UART_Transmit(UART_HandleTypeDef *uart, const uint8_t *data,
                                           uint16_t size, uint32_t timeout);

static uint32_t s_probe_active;
static uint32_t s_calls;
static uint32_t s_size;
static HAL_StatusTypeDef s_forced;

HAL_StatusTypeDef __wrap_HAL_UART_Transmit(UART_HandleTypeDef *uart, const uint8_t *data,
                                           uint16_t size, uint32_t timeout)
{
    if ((s_probe_active != 0U) && (uart == &huart2)) {
        ++s_calls;
        s_size = size;

        return s_forced;
    }

    return __real_HAL_UART_Transmit(uart, data, size, timeout);
}

/** @brief 注入期间不读取缓冲区，避免将边界样本实际发送到串口。 */
static int probe_tx(const char *label, char *data, int length, HAL_StatusTypeDef forced,
                    int expected_result, int expected_error, uint32_t expected_calls)
{
    s_calls = 0U;
    s_size = 0U;
    s_forced = forced;
    s_probe_active = 1U;
    errno = 0;
    const int result = _write(1, data, length);
    const int error = errno;

    s_probe_active = 0U;
    const int passed = (result == expected_result) && (error == expected_error) &&
                       (s_calls == expected_calls) &&
                       ((expected_calls == 0U) || (s_size == (uint32_t)length));

    (void)printf("TX|%s|%s|ret=%d|errno=%d|calls=%lu|size=%lu\r\n", passed ? "PASS" : "FAIL",
                 label, result, error, (unsigned long)s_calls, (unsigned long)s_size);

    return passed;
}

void review_tx(void *arg)
{
    char message[] = "test";
    int passed = 0;

    (void)arg;
    passed += probe_tx("busy", message, 4, HAL_BUSY, -1, EBUSY, 1U);
    passed += probe_tx("timeout", message, 4, HAL_TIMEOUT, -1, ETIMEDOUT, 1U);
    passed += probe_tx("io", message, 4, HAL_ERROR, -1, EIO, 1U);
    passed += probe_tx("null", NULL, 4, HAL_OK, -1, EINVAL, 0U);
    passed += probe_tx("negative", message, -1, HAL_OK, -1, EINVAL, 0U);
    passed += probe_tx("empty", NULL, 0, HAL_OK, 0, 0, 0U);
    passed += probe_tx("over", message, 65536, HAL_OK, -1, EINVAL, 0U);
    passed += probe_tx("limit", message, 65535, HAL_OK, 65535, 0, 1U);
    passed += probe_tx("recover", message, 4, HAL_OK, 4, 0, 1U);
    (void)printf("TX|DONE|pass=%d|fail=%d\r\n", passed, 9 - passed);
}
