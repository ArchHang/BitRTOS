/**
 * @file    probe.c
 * @brief   无 HAL 的双任务验收，使用 F446 复位时钟和固定 SWD 结果区。
 * @details 仅在 F446 运行兼容指令集。结果由调试探针只读，逐字段采样不保证同一时刻。
 *          两个任务各写一个累计值，借信号量交接，每轮检查现场和接收顺序。
 */
#include <stdint.h>

#include "rtos.h"

enum {
    PROBE_STACK_WORDS = 512U,
    PROBE_PASS_ROUNDS = 64U,
    PROBE_STAGE_INIT = 1U,
    PROBE_STAGE_START = 2U,
    PROBE_STAGE_RECEIVER = 3U,
    PROBE_STAGE_RUNNING = 4U,
    PROBE_STAGE_PASS = 0x600DU,
};

typedef struct port_result {
    uint32_t magic;
    uint32_t stage;
    uint32_t error;
    uint32_t sent;
    uint32_t received;
    uint32_t tick;
} port_result_t;

/* 结果区由链接脚本放在 SRAM 首地址，探针读 6 个字。 */
__attribute__((section(".result"), used)) volatile port_result_t g_port_result;
uint32_t SystemCoreClock = 16000000U;

static rtos_sem_t s_ready;
static rtos_tcb_t s_sender;
static rtos_tcb_t s_receiver;
static rtos_stack_t s_send_stack[PROBE_STACK_WORDS] __attribute__((aligned(8)));
static rtos_stack_t s_receive_stack[PROBE_STACK_WORDS] __attribute__((aligned(8)));

/** @brief 调用会切换任务的操作，核对保存寄存器。损坏返回 1，完整返回 0。 */
extern uint32_t port_probe_registers(void (*operation)(void), uint32_t pattern);

/** @brief 发生错误时保留阶段和错误码，禁止继续推进进度。 */
static _Noreturn void fail(uint32_t code)
{
    rtos_port_disable_interrupts();
    g_port_result.error = code;

    for (;;) {
    }
}

/** @brief 接管未预期的系统异常，冻结现场等待调试器。 */
_Noreturn void port_probe_fault(void)
{
    fail(1U);
}

/** @brief 覆盖弱钩子，便于从板外区分断言与调度停滞。 */
void rtos_assert_fail(const char *condition, const char *file, int line)
{
    (void)condition;
    (void)file;
    fail(UINT32_C(0xA0000000) | (uint32_t)line);
}

/** @brief 任务栈溢出后停止测试。 */
void rtos_stack_overflow_hook(rtos_tcb_t *task)
{
    (void)task;
    fail(2U);
}

static void send_once(void)
{
    rtos_task_delay(1U);
    ++g_port_result.sent;
    if (rtos_sem_give(&s_ready) != RTOS_OK) {
        fail(3U);
    }
}

static void receive_once(void)
{
    if (rtos_sem_take(&s_ready, 100U) != RTOS_OK) {
        fail(4U);
    }
}

static void sender(void *argument)
{
    if ((argument != &s_sender) || (g_port_result.stage != PROBE_STAGE_RECEIVER)) {
        fail(5U);
    }

    g_port_result.stage = PROBE_STAGE_RUNNING;

    for (;;) {
        if ((port_probe_registers(send_once, UINT32_C(0x13579BDF)) != 0U) ||
            (g_port_result.sent != g_port_result.received)) {
            fail(6U);
        }

        g_port_result.tick = rtos_sched_get_tick_count();
        if (g_port_result.sent == PROBE_PASS_ROUNDS) {
            g_port_result.stage = PROBE_STAGE_PASS;
        }
    }
}

static void receiver(void *argument)
{
    if ((argument != &s_receiver) || (g_port_result.stage != PROBE_STAGE_START)) {
        fail(7U);
    }

    g_port_result.stage = PROBE_STAGE_RECEIVER;

    for (;;) {
        if ((port_probe_registers(receive_once, UINT32_C(0x2468ACE0)) != 0U) ||
            (g_port_result.sent != (g_port_result.received + 1U))) {
            fail(8U);
        }

        ++g_port_result.received;
    }
}

/** @brief 复位后初始化两个静态任务，制造启动前已有待处理节拍的边界。 */
_Noreturn void port_probe_run(void)
{
    volatile uint32_t *const shpr2 = (volatile uint32_t *)UINT32_C(0xE000ED1C);
    volatile uint32_t *const shpr3 = (volatile uint32_t *)UINT32_C(0xE000ED20);
    volatile uint32_t *const icsr = (volatile uint32_t *)UINT32_C(0xE000ED04);

    g_port_result = (port_result_t){.magic = UINT32_C(0x504F5254), .stage = PROBE_STAGE_INIT};

    /* 基线内核使用整字访问。SVC 最高，PendSV 和 SysTick 取硬件实现的最低级。 */
    *shpr2 = 0U;
    *shpr3 = UINT32_C(0xFFFF0000);
    if ((rtos_init() != RTOS_OK) || (rtos_sem_init(&s_ready, 0U, 1U) != RTOS_OK)) {
        fail(9U);
    }

    if ((rtos_task_create_static(&s_sender, s_send_stack, PROBE_STACK_WORDS,
                                 sender, &s_sender, 2U, "send") != RTOS_OK) ||
        (rtos_task_create_static(&s_receiver, s_receive_stack, PROBE_STACK_WORDS,
                                 receiver, &s_receiver, 1U, "recv") != RTOS_OK)) {
        fail(10U);
    }

    g_port_result.stage = PROBE_STAGE_START;
    rtos_port_disable_interrupts();

    /* 故意把 PendSV 留在最高级。失败必须保持原 PRIMASK，且允许纠正后重试。 */
    *shpr3 = UINT32_C(0xFF000000);
    const rtos_status_t rejected = rtos_start();
    uint32_t primask;

    __asm volatile("mrs %0, primask" : "=r"(primask) :: "memory");
    if ((rejected != RTOS_ERR_PARAM) || (primask != 1U) ||
        (rtos_port_get_critical_nesting() != 0U)) {
        fail(13U);
    }

    *shpr3 = UINT32_C(0xFFFF0000);
#if defined(__ARM_FP) && (__ARM_FP != 0)
    /* 模拟 BSP 已运行浮点指令。首次启动时不能留下未完成的惰性保存。 */
    __asm volatile("vmov s0, %0" :: "r"(primask) : "s0", "memory");
#endif
    *icsr = UINT32_C(1) << 26U;
    if (rtos_start() != RTOS_OK) {
        fail(11U);
    }

    fail(12U);
}
