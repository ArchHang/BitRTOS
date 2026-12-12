/** @brief FreeRTOS synchronization hooks for the isolated heap_4 benchmark. */
#ifndef INDUSTRY_FREERTOS_TASK_H
#define INDUSTRY_FREERTOS_TASK_H

/* The benchmark allocation and release wrappers hold the RTOS local lock. */
#define vTaskSuspendAll() ((void)0)
#define xTaskResumeAll() 0
#define taskENTER_CRITICAL() \
    const uint32_t freertos_heap_stats_mask = RTOS_PORT_ENTER_LOCAL_CRITICAL()
#define taskEXIT_CRITICAL() RTOS_PORT_EXIT_LOCAL_CRITICAL(freertos_heap_stats_mask)

#endif
