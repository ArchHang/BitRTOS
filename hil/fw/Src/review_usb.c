/**
 * @file review_usb.c
 * @brief CDC 多读者与 DWC2 初始化失败测试。寄存器在 RAM 中，不驱动物理 USB。
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "usbd_core.h"
#include "usb_dwc2_reg.h"

#include "rtos.h"
#include "rtos_usb.h"

typedef struct review_reader {
    rtos_tcb_t *task;
    volatile int32_t result;
    uint8_t byte;
} review_reader_t;

extern void review_check(const char *name, bool passed);
extern int rtos_usb_audit_begin(void);
extern void rtos_usb_audit_end(void);
extern bool rtos_usb_cdc_cursor_test_push(const uint8_t *data, uint32_t count);

/* 包含初始化所用的最后一个 PCGCCTL 寄存器。 */
static uint32_t s_registers[USB_OTG_PCGCCTL_BASE / sizeof(uint32_t) + 1U];
static uint32_t s_mode_polls;
static bool s_board_bypassed;

/** @brief 代替 ST 的 GPIO、时钟和 NVIC 初始化。 */
void __wrap_usb_dc_low_level_init(uint8_t busid)
{
    s_board_bypassed = (busid == 0U) && (g_usbdev_bus[0].reg_base == (uintptr_t)s_registers);
}

/** @brief 旧版无限轮询到第 12 次时解锁，确保负对照也能退出。 */
void __wrap_usbd_dwc2_delay_ms(uint8_t ms)
{
    DWC2_GlobalTypeDef *global = (DWC2_GlobalTypeDef *)(void *)s_registers;

    (void)ms;
    ++s_mode_polls;
    if (s_mode_polls == 12U) {
        global->GINTSTS &= ~USB_OTG_GINTSTS_CMOD;
    }
}

static void review_dwc2_init(void)
{
    DWC2_GlobalTypeDef *global = (DWC2_GlobalTypeDef *)(void *)s_registers;
    DWC2_DeviceTypeDef *device =
        (DWC2_DeviceTypeDef *)((uintptr_t)s_registers + USB_OTG_DEVICE_BASE);
    const uintptr_t saved_base = g_usbdev_bus[0].reg_base;
    const uint32_t reset_ready = USB_OTG_GRSTCTL_AHBIDL | USB_OTG_GRSTCTL_CSRSTDONE;
    static const char *const cases[] = {"usb_reset_timeout", "usb_mode_timeout", "usb_tx_timeout"};

    g_usbdev_bus[0].reg_base = (uintptr_t)s_registers;
    for (uint32_t i = 0U; i < 3U; ++i) {
        memset(s_registers, 0, sizeof(s_registers));
        s_board_bypassed = false;
        s_mode_polls = 0U;
        global->GSNPSID = 0x4F54420AU;
        global->GRXFSIZ = 320U;
        global->DIEPTXF0_HNPTXFSIZ = 64U << 16U;
        global->GRSTCTL = (i == 0U) ? 0U : reset_ready;
        global->GINTSTS = (i == 1U) ? USB_OTG_GINTSTS_CMOD : 0U;
        global->GAHBCFG = USB_OTG_GAHBCFG_GINT;

        const int32_t status = usb_dc_init(0U);
        const bool stopped = (status < 0) && s_board_bypassed &&
                             ((global->GAHBCFG & USB_OTG_GAHBCFG_GINT) == 0U) &&
                             ((device->DCTL & USB_OTG_DCTL_SDIS) != 0U);
        const bool phase_ok[] = {
            (global->GUSBCFG & USB_OTG_GUSBCFG_FDMOD) == 0U,
            (s_mode_polls > 0U) && (s_mode_polls < 12U) && (global->GINTMSK == 0U),
            (global->GRSTCTL & USB_OTG_GRSTCTL_TXFFLSH) != 0U
        };

        review_check(cases[i], stopped && phase_ok[i]);
    }

    g_usbdev_bus[0].reg_base = saved_base;
}

/** @brief 本用例不在任务切换处插入额外中断。 */
void audit_usb_port_pendsv_hook(void)
{
}

/** @brief 本用例保留原始 IRQ 注册时序。 */
void audit_usb_irq_pair_inject(uint32_t key)
{
    (void)key;
}

/** @brief 仅模拟 OUT 端点重新接收成功，不访问物理 USB 控制器。 */
int __wrap_usbd_ep_start_read(uint8_t busid, uint8_t ep, uint8_t *data, uint32_t length)
{
    (void)busid;
    (void)ep;
    (void)data;
    (void)length;

    return 0;
}

static void review_reader_task(void *argument)
{
    review_reader_t *reader = argument;

    reader->result = rtos_usb_cdc_read(0U, &reader->byte, 1U, RTOS_WAIT_FOREVER);
    for (;;) {
        rtos_task_delay(1000U);
    }
}

/** @brief 控制任务优先级为 9。两个读者先阻塞，再通过真实回调注入唯一一包数据。 */
void review_usb(void)
{
    static const uint8_t packet[] = {0xA5U, 0x5AU};
    review_reader_t readers[2] = {0};
    const bool ready = (rtos_usb_init() == RTOS_OK) && (rtos_usb_audit_begin() == 0);

    review_check("usb_init", ready);
    if (!ready) {
        return;
    }

    const bool created =
        (rtos_task_create(&readers[0].task, 256U, review_reader_task, &readers[0], 5U,
                          "cdc_first") == RTOS_OK) &&
        (rtos_task_create(&readers[1].task, 256U, review_reader_task, &readers[1], 6U,
                          "cdc_next") == RTOS_OK);

    rtos_task_delay(1U);
    review_check("usb_readers_blocked", created &&
                 (readers[0].task->state == RTOS_TASK_BLOCKED) &&
                 (readers[1].task->state == RTOS_TASK_BLOCKED));
    review_check("usb_one_packet", rtos_usb_cdc_cursor_test_push(packet, sizeof(packet)));
    rtos_task_delay(2U);
    review_check("usb_two_readers", (readers[0].result == 1) && (readers[1].result == 1) &&
                 (readers[0].byte == packet[0]) && (readers[1].byte == packet[1]) &&
                 (rtos_usb_cdc_available(0U) == 0U));
    for (uint32_t i = 0U; i < 2U; ++i) {
        if (readers[i].task != NULL) {
            review_check("usb_delete_reader", rtos_task_delete(readers[i].task) == RTOS_OK);
        }
    }

    rtos_usb_cdc_flush_rx(0U);
    rtos_usb_audit_end();
    review_dwc2_init();
}
