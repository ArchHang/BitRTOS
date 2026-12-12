/**
 * @file review_features.c
 * @brief F446 上用独立 TIM5 检查睡眠、定时器与 MPU。最后一次写保护区为预期故障。
 */
#include "audit_regressions.h"

#include <stdint.h>
#include <stdio.h>

#include "main.h"
#include "rtos.h"
#include "rtos_internal.h"

void review_watchdog(void);
void feature_check(const char *name, int passed);
void __real_rtos_sched_tick(void);
void __wrap_rtos_sched_tick(void);
void TIM5_IRQHandler(void);

static uint32_t s_checks;
static uint32_t s_failures;
static volatile uint32_t s_systick_count;
static volatile uint32_t s_irq_tick;
static volatile rtos_status_t s_notify_result;
static rtos_tcb_t *s_owner;
#if RTOS_CONFIG_MPU_STACK_GUARD
static rtos_status_t s_mpu_conflict;
#endif

void feature_check(const char *name, int passed)
{
    ++s_checks;
    if (passed == 0) {
        ++s_failures;
    }

    (void)printf("FEATURE|%s|%s\r\n", passed ? "PASS" : "FAIL", name);
}

void __wrap_rtos_sched_tick(void)
{
    ++s_systick_count;
    __real_rtos_sched_tick();
}

void audit_pre_start(void)
{
#if RTOS_CONFIG_MPU_STACK_GUARD
    MPU->CTRL = MPU_CTRL_PRIVDEFENA_Msk | MPU_CTRL_ENABLE_Msk;
    __DSB();
    __ISB();
    s_mpu_conflict = rtos_internal_port_prepare_scheduler();
    MPU->CTRL = 0U;
    __DSB();
    __ISB();
#endif
}

void TIM5_IRQHandler(void)
{
    TIM5->DIER = 0U;
    TIM5->SR = 0U;
    s_irq_tick = rtos_sched_get_tick_count();
    s_notify_result = rtos_task_notify(s_owner, 0x1234U, RTOS_NOTIFY_VALUE);
}

/** @brief 用 APB1 独立计数和比较中断观察长睡眠、提前唤醒、补时与重复入睡。 */
static void check_sleep(void)
{
    const uint32_t divider = ((RCC->CFGR & RCC_CFGR_PPRE1) == 0U) ? 1U : 2U;
    uint32_t value = 0U;

    __HAL_RCC_TIM5_CLK_ENABLE();
    TIM5->PSC = (HAL_RCC_GetPCLK1Freq() * divider / 1000000U) - 1U;
    TIM5->ARR = UINT32_MAX;
    TIM5->EGR = TIM_EGR_UG;
    TIM5->SR = 0U;
    TIM5->CR1 = TIM_CR1_CEN;
    NVIC_SetPriority(TIM5_IRQn, 6U);
    NVIC_EnableIRQ(TIM5_IRQn);

    rtos_task_delay(2U);
    const uint32_t start = TIM5->CNT;
    const uint32_t hal = HAL_GetTick();
    const uint32_t before = s_systick_count;
    const uint32_t initial = rtos_sched_get_tick_count();

    rtos_task_delay(235U);
    const uint32_t us = TIM5->CNT - start;
    const uint32_t elapsed = rtos_sched_get_tick_count() - initial;
    const uint32_t interrupts = s_systick_count - before;
    const uint32_t hal_delta = HAL_GetTick() - hal;

    (void)printf("FEATURE|sleep|ticks=%lu|us=%lu|hal=%lu|irqs=%lu\r\n",
                 (unsigned long)elapsed, (unsigned long)us, (unsigned long)hal_delta,
                 (unsigned long)interrupts);
    feature_check("clock", (elapsed == 235U) && (elapsed == hal_delta) &&
                  (us >= 234000U) && (us < 236000U));
#if RTOS_CONFIG_TICKLESS_IDLE
    feature_check("suppressed", (interrupts > 0U) && (interrupts < 10U));
#else
    feature_check("periodic", interrupts == elapsed);
#endif

    uint32_t hits = 0U;
    for (uint32_t index = 0U; index < 24U; ++index) {
        const uint32_t base = rtos_sched_get_tick_count();
        const uint32_t offset = 2100U + index * 93U;
        const uint32_t begin = TIM5->CNT;

        TIM5->CCR1 = begin + offset;
        TIM5->SR = 0U;
        TIM5->DIER = TIM_DIER_CC1IE;
        const rtos_status_t status = rtos_task_notify_wait(30U, &value);
        const uint32_t delay = TIM5->CNT - begin;
        const uint32_t ticks = s_irq_tick - base;

        if ((status == RTOS_OK) && (s_notify_result == RTOS_OK) && (value == 0x1234U) &&
            (delay >= offset) && (delay < offset + 250U) &&
            (ticks >= offset / 1000U) && (ticks <= (offset / 1000U) + 1U)) {
            ++hits;
        }
    }
    NVIC_DisableIRQ(TIM5_IRQn);
    TIM5->CR1 = 0U;
    TIM5->DIER = 0U;
    __HAL_RCC_TIM5_CLK_DISABLE();
    (void)printf("FEATURE|early|hits=%lu\r\n", (unsigned long)hits);
    feature_check("early_wake", hits == 24U);
}

#if RTOS_CONFIG_USE_TIMERS
static rtos_timer_t s_timer;
static volatile uint32_t s_calls;
static volatile uint32_t s_deadlines[2];
static volatile uint32_t s_guard_ok;

static void timer_callback(void *arg)
{
    (void)arg;
#if RTOS_CONFIG_MPU_STACK_GUARD
    const uintptr_t stack = (uintptr_t)rtos_task_get_current()->stack_base;

    s_guard_ok = ((MPU->RBAR & MPU_RBAR_ADDR_Msk) == ((stack + 31U) & ~31UL));
#else
    s_guard_ok = 1U;
#endif
    if (s_calls < 2U) {
        s_deadlines[s_calls] = s_timer.expire_tick;
    }
    ++s_calls;
}

/** @brief 故意饿住低优先级定时服务。验证绝对首次期限、周期相位和队列屏障。 */
static void check_timers(void)
{
    uint32_t ticket = 0U;
    uint32_t count = 0U;

    feature_check("create", rtos_timer_create(&s_timer, "phase", timer_callback, NULL,
                                             40U, RTOS_TIMER_PERIODIC) == RTOS_OK);
    const uint32_t goal = rtos_sched_get_tick_count() + 5U;

    feature_check("past", rtos_timer_start_at(&s_timer, goal - 10U) == RTOS_ERR_PARAM);
    const rtos_status_t accepted = rtos_timer_start_at(&s_timer, goal);

    while ((rtos_sched_get_tick_count() - (goal - 5U)) < 13U) {
        __NOP();
    }
    rtos_task_delay(3U);
    feature_check("late", (accepted == RTOS_OK) && (s_calls == 1U) &&
                  (s_deadlines[0] == goal) && (s_guard_ok != 0U));
    rtos_task_delay(35U);
    feature_check("anchored", (s_calls == 2U) && (s_deadlines[1] == (goal + 40U)));
    feature_check("delete", rtos_timer_delete(&s_timer) == RTOS_OK);
    feature_check("submit", rtos_timer_fence_submit(&ticket) == RTOS_OK);
    feature_check("pending", rtos_timer_fence_poll(ticket) == RTOS_ERR_BUSY);
    rtos_task_delay(2U);
    feature_check("retire", (rtos_timer_fence_poll(ticket) == RTOS_OK) &&
                  (s_timer.is_initialized == 0U));
    feature_check("invalid", (rtos_timer_fence_submit(NULL) == RTOS_ERR_PARAM) &&
                  (rtos_timer_fence_poll(0U) == RTOS_ERR_PARAM));

    while ((count < 20U) && (rtos_timer_fence_submit(&ticket) == RTOS_OK)) {
        ++count;
    }
    const uint32_t previous = ticket;
    const rtos_status_t full = rtos_timer_fence_submit(&ticket);

    feature_check("full", (count >= 16U) && (count <= 17U) && (ticket == previous) &&
                  (full == RTOS_ERR_TIMEOUT));
    rtos_task_delay(3U);
    feature_check("drain", rtos_timer_fence_poll(ticket) == RTOS_OK);
}
#endif

void audit_regressions_task(void *arg)
{
    (void)arg;
    s_owner = rtos_task_get_current();
    (void)printf("FEATURE|START|profile=%u|guard=%u|sleep=%u|heap=%u|tcb=%u\r\n",
                 (unsigned int)RTOS_CONFIG_PROFILE, (unsigned int)RTOS_CONFIG_MPU_STACK_GUARD,
                 (unsigned int)RTOS_CONFIG_TICKLESS_IDLE, (unsigned int)RTOS_CONFIG_HEAP_SIZE,
                 (unsigned int)sizeof(rtos_tcb_t));
    check_sleep();
#if RTOS_CONFIG_USE_TIMERS
    check_timers();
#endif
    review_watchdog();
#if RTOS_CONFIG_MPU_STACK_GUARD
    const uintptr_t address = ((uintptr_t)s_owner->stack_base + 31U) & ~(uintptr_t)31U;

    feature_check("mpu_conflict", s_mpu_conflict == RTOS_ERR_BUSY);
    feature_check("guard", ((MPU->RBAR & MPU_RBAR_ADDR_Msk) == address) &&
                  ((MPU->RASR & MPU_RASR_ENABLE_Msk) != 0U));
    (void)printf("FEATURE|WRITE|0x%08lX\r\n", (unsigned long)address);
#endif
    (void)printf("FEATURE|DONE|checks=%lu|failures=%lu\r\n", (unsigned long)s_checks,
                 (unsigned long)s_failures);
#if RTOS_CONFIG_MPU_STACK_GUARD
    *(volatile uint32_t *)address = 0xBADU;
    __DSB();
    feature_check("guard_bypass", 0);
#endif
    for (;;) {
        rtos_task_delay(RTOS_WAIT_FOREVER);
    }
}
