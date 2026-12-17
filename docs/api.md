# BitRTOS API 参考

**简体中文** · [English](en/api.md)

<a id="catalog"></a>
## 按头文件查找符号

端口相关条目默认以 Cortex-M 兼容端口为例。ESP 构建请按[芯片和 ABI](../BitRTOS/Port/README.md#esp)选择实际实现，使用独立中断栈和 [ESP 中断回调](#api-rtos_esp_irq_handler)。SVC、PendSV、SysTick 寄存器、NVIC 优先级、BASEPRI 和 PRIMASK 约定仅适用于 Cortex-M。ESP 上所有允许在 ISR 中调用的接口都要求来自端口分派器，禁止开放中断嵌套。

[开发指南](README.md#overview) · [内核与端口契约](#contracts-kernel) · [IPC 与内存契约](#contracts-ipc-memory) · [服务与 USB 契约](#contracts-services-usb) · [API 索引 JSON](api_index.json)

已知函数名时，可用浏览器搜索完整名称，点击索引中的符号直接查看参数、调用上下文、阻塞条件、返回值和对象寿命。配置会影响同名符号的实现，请同时核对相应头文件中生效的分支。

| 要完成的工作 | 跳到对应的符号表 |
|---|---|
| 启动与调度 | [内核入口](#内核索引) · [任务与通知](#任务与任务通知索引) · [调度与 Tick](#调度tick-和内核协作索引) · [移植与异常](#cpu-端口异常与底层观测索引) |
| 通信与同步 | [队列](#消息队列索引) · [信号量](#信号量索引) · [互斥量](#互斥量索引) · [事件组](#事件组索引) |
| 分配与回收 | [通用堆](#通用堆索引) · [固定块池](#固定块内存池索引) |
| 定时与监控 | [软件定时器](#软件定时器索引) · [业务进度看门狗](#业务进度看门狗索引) · [性能与资源](#性能与资源观测索引) |
| 接入 USB | [设备与回调](#usb-设备适配与回调索引) · [OSAL](#cherryusb-osal-桥接索引) · [MSC](#msc-介质回调索引) · [DWC2](#dwc2-端口参数回调索引) |
| 查配置宏 | [内核](#内核配置函数式宏索引) · [USB](#usb-配置函数式宏索引) |

从仓库根目录运行 `python -B tools/bitrtos.py lookup rtos_timer_delete --json` 可取得本页对应契约、声明、实现与示例位置。索引中的 `requires` 描述可用性，`effective_when` 指出提供实际功能的配置条件。`contract` 收录调用上下文、单位、阻塞、寿命和返回值等适用约束。`storage` 将容量公式绑定到参数名，`bounds` 对应可核对的常量范围。工具返回的 `parameter_limits` 按已知配置展开约束。字段缺失时仍须阅读原文。详见[契约检查与诊断](README.md#contract-checks)和[容量及固件预算](README.md#resource-checks)。

符号右侧的分类标明调用角色。

- `application`、`public` 是应用入口或应用工具，仍受每个符号的上下文限制。
- `weak_hook`、`driver-callback` 按协议由应用或平台实现，回调执行上下文见契约。
- `osal-adapter`、`third-party-bridge` 用于组件适配。
- 其他分类包括内核协作、处理器端口、观测和配置。其契约说明了允许的调用角色。

公共类型和对象式配置常量见 [rtos_types.h](../BitRTOS/Core/Inc/rtos_types.h)、[rtos_config.h](../BitRTOS/Core/Inc/rtos_config.h) 及 [usb_config.h](../BitRTOS/Core/Inc/usb_config.h)。表中 CherryUSB 项目限于与此 RTOS 对接的接口。

### 内核索引

头文件 [rtos.h](../BitRTOS/Core/Inc/rtos.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_get_version`](#api-rtos_get_version) | `application` |
| [`rtos_init`](#api-rtos_init) | `application` |
| [`rtos_start`](#api-rtos_start) | `application` |

### 任务与任务通知索引

头文件 [rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_assert_fail`](#api-rtos_assert_fail) | `weak_hook` |
| [`rtos_idle_hook`](#api-rtos_idle_hook) | `weak_hook` |
| [`rtos_idle_task`](#api-rtos_idle_task) | `internal_export` |
| [`rtos_stack_overflow_hook`](#api-rtos_stack_overflow_hook) | `weak_hook` |
| [`rtos_task_create`](#api-rtos_task_create) | `application` |
| [`rtos_task_get_id`](#api-rtos_task_get_id) | `application` |
| [`rtos_task_check_exit`](#api-rtos_task_check_exit) | `application` |
| [`rtos_task_create_static`](#api-rtos_task_create_static) | `application` |
| [`rtos_task_handle_create`](#api-rtos_task_handle_create) | `application` |
| [`rtos_task_handle_create_static`](#api-rtos_task_handle_create_static) | `application` |
| [`rtos_task_get_handle`](#api-rtos_task_get_handle) | `application` |
| [`rtos_task_handle_get_priority`](#api-rtos_task_handle_get_priority) | `application` |
| [`rtos_task_handle_set_priority`](#api-rtos_task_handle_set_priority) | `application` |
| [`rtos_task_handle_suspend`](#api-rtos_task_handle_suspend) | `application` |
| [`rtos_task_handle_resume`](#api-rtos_task_handle_resume) | `application` |
| [`rtos_task_handle_notify`](#api-rtos_task_handle_notify) | `application` |
| [`rtos_task_handle_delete`](#api-rtos_task_handle_delete) | `application` |
| [`rtos_task_delay`](#api-rtos_task_delay) | `application` |
| [`rtos_task_delay_until`](#api-rtos_task_delay_until) | `application` |
| [`rtos_task_delete`](#api-rtos_task_delete) | `application` |
| [`rtos_task_delete_hook`](#api-rtos_task_delete_hook) | `weak_hook` |
| [`rtos_task_get_current`](#api-rtos_task_get_current) | `application` |
| [`rtos_task_get_priority`](#api-rtos_task_get_priority) | `application` |
| [`rtos_task_notify`](#api-rtos_task_notify) | `application` |
| [`rtos_task_notify_wait`](#api-rtos_task_notify_wait) | `application` |
| [`rtos_task_notify_wait_until`](#api-rtos_task_notify_wait_until) | `application` |
| [`rtos_task_resume`](#api-rtos_task_resume) | `application` |
| [`rtos_task_set_priority`](#api-rtos_task_set_priority) | `application` |
| [`rtos_task_suspend`](#api-rtos_task_suspend) | `application` |
| [`rtos_task_yield`](#api-rtos_task_yield) | `application` |

### 调度、Tick 和内核协作索引

头文件 [rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_kernel`](#api-rtos_kernel) | `variable` |
| [`rtos_sched_add_ready`](#api-rtos_sched_add_ready) | `internal_export` |
| [`rtos_sched_block`](#api-rtos_sched_block) | `internal_export` |
| [`rtos_sched_context_switch`](#api-rtos_sched_context_switch) | `internal_export` |
| [`rtos_sched_get_state`](#api-rtos_sched_get_state) | `application` |
| [`rtos_sched_get_tick_count`](#api-rtos_sched_get_tick_count) | `application` |
| [`rtos_deadline_after`](#api-rtos_deadline_after) | `application` |
| [`rtos_deadline_at`](#api-rtos_deadline_at) | `application` |
| [`rtos_deadline_remaining`](#api-rtos_deadline_remaining) | `application` |
| [`rtos_sched_init`](#api-rtos_sched_init) | `internal_export` |
| [`rtos_sched_remove_delayed`](#api-rtos_sched_remove_delayed) | `internal_export` |
| [`rtos_sched_remove_ready`](#api-rtos_sched_remove_ready) | `internal_export` |
| [`rtos_sched_resume`](#api-rtos_sched_resume) | `application` |
| [`rtos_sched_schedule`](#api-rtos_sched_schedule) | `internal_export` |
| [`rtos_sched_start`](#api-rtos_sched_start) | `internal_export` |
| [`rtos_sched_suspend`](#api-rtos_sched_suspend) | `application` |
| [`rtos_sched_tick`](#api-rtos_sched_tick) | `internal_export` |
| [`rtos_sched_unblock`](#api-rtos_sched_unblock) | `internal_export` |

### CPU 端口、异常与底层观测索引

头文件 [rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

| 符号 | 分类 |
|---|---|
| [`RTOS_PORT_DISABLE_INTERRUPTS`](#api-RTOS_PORT_DISABLE_INTERRUPTS) | `macro` |
| [`RTOS_PORT_ENABLE_INTERRUPTS`](#api-RTOS_PORT_ENABLE_INTERRUPTS) | `macro` |
| [`RTOS_PORT_ENTER_CRITICAL`](#api-RTOS_PORT_ENTER_CRITICAL) | `macro` |
| [`RTOS_PORT_ENTER_LOCAL_CRITICAL`](#api-RTOS_PORT_ENTER_LOCAL_CRITICAL) | `port_internal` |
| [`RTOS_PORT_EXIT_CRITICAL`](#api-RTOS_PORT_EXIT_CRITICAL) | `macro` |
| [`RTOS_PORT_EXIT_LOCAL_CRITICAL`](#api-RTOS_PORT_EXIT_LOCAL_CRITICAL) | `port_internal` |
| [`RTOS_PORT_IN_ISR`](#api-RTOS_PORT_IN_ISR) | `macro` |
| [`SystemCoreClock`](#api-SystemCoreClock) | `variable` |
| [`rtos_esp_irq_handler`](#api-rtos_esp_irq_handler) | `weak_hook` |
| [`rtos_port_context_switch`](#api-rtos_port_context_switch) | `port_internal` |
| [`rtos_port_crit_nest`](#api-rtos_port_crit_nest) | `variable` |
| [`rtos_port_critical_nesting_error`](#api-rtos_port_critical_nesting_error) | `internal_export` |
| [`rtos_port_disable_interrupts`](#api-rtos_port_disable_interrupts) | `port_lowlevel` |
| [`rtos_port_enable_interrupts`](#api-rtos_port_enable_interrupts) | `port_lowlevel` |
| [`rtos_port_enter_critical`](#api-rtos_port_enter_critical) | `inline_port` |
| [`rtos_port_enter_local_critical`](#api-rtos_port_enter_local_critical) | `port_internal` |
| [`rtos_port_exit_critical`](#api-rtos_port_exit_critical) | `inline_port` |
| [`rtos_port_exit_local_critical`](#api-rtos_port_exit_local_critical) | `port_internal` |
| [`rtos_port_get_critical_nesting`](#api-rtos_port_get_critical_nesting) | `port_observation` |
| [`rtos_port_get_interrupt_mask`](#api-rtos_port_get_interrupt_mask) | `port_observation` |
| [`rtos_port_in_isr`](#api-rtos_port_in_isr) | `inline_port` |
| [`rtos_port_init_stack`](#api-rtos_port_init_stack) | `port_internal` |
| [`rtos_port_isr_priority`](#api-rtos_port_isr_priority) | `port_observation` |
| [`rtos_port_pend_sv_handler`](#api-rtos_port_pend_sv_handler) | `exception_entry` |
| [`rtos_port_saved_mask`](#api-rtos_port_saved_mask) | `variable` |
| [`rtos_port_set_interrupt_mask`](#api-rtos_port_set_interrupt_mask) | `port_lowlevel` |
| [`rtos_port_start_first_task`](#api-rtos_port_start_first_task) | `port_internal` |
| [`rtos_port_start_scheduler`](#api-rtos_port_start_scheduler) | `port_internal` |
| [`rtos_port_svc_handler`](#api-rtos_port_svc_handler) | `exception_entry` |
| [`rtos_port_sys_tick_handler`](#api-rtos_port_sys_tick_handler) | `exception_entry` |

### 信号量索引

头文件 [rtos_sem.h](../BitRTOS/Core/Inc/rtos_sem.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_sem_deinit`](#api-rtos_sem_deinit) | `public` |
| [`rtos_sem_get_count`](#api-rtos_sem_get_count) | `public` |
| [`rtos_sem_give`](#api-rtos_sem_give) | `public` |
| [`rtos_sem_init`](#api-rtos_sem_init) | `public` |
| [`rtos_sem_take`](#api-rtos_sem_take) | `public` |
| [`rtos_sem_take_until`](#api-rtos_sem_take_until) | `public` |

### 互斥量索引

头文件 [rtos_mutex.h](../BitRTOS/Core/Inc/rtos_mutex.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_mutex_deinit`](#api-rtos_mutex_deinit) | `public` |
| [`rtos_mutex_give`](#api-rtos_mutex_give) | `public` |
| [`rtos_mutex_init`](#api-rtos_mutex_init) | `public` |
| [`rtos_mutex_take`](#api-rtos_mutex_take) | `public` |
| [`rtos_mutex_take_until`](#api-rtos_mutex_take_until) | `public` |

### 消息队列索引

头文件 [rtos_queue.h](../BitRTOS/Core/Inc/rtos_queue.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_queue_deinit`](#api-rtos_queue_deinit) | `public` |
| [`rtos_queue_get_count`](#api-rtos_queue_get_count) | `public` |
| [`rtos_queue_get_free`](#api-rtos_queue_get_free) | `public` |
| [`rtos_queue_init`](#api-rtos_queue_init) | `public` |
| [`rtos_queue_recv`](#api-rtos_queue_recv) | `public` |
| [`rtos_queue_send`](#api-rtos_queue_send) | `public` |
| [`rtos_queue_send_until`](#api-rtos_queue_send_until) | `public` |
| [`rtos_queue_recv_until`](#api-rtos_queue_recv_until) | `public` |

### 事件组索引

头文件 [rtos_event.h](../BitRTOS/Core/Inc/rtos_event.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_event_clear`](#api-rtos_event_clear) | `public` |
| [`rtos_event_deinit`](#api-rtos_event_deinit) | `public` |
| [`rtos_event_get`](#api-rtos_event_get) | `public` |
| [`rtos_event_init`](#api-rtos_event_init) | `public` |
| [`rtos_event_set`](#api-rtos_event_set) | `public` |
| [`rtos_event_wait`](#api-rtos_event_wait) | `public` |
| [`rtos_event_wait_until`](#api-rtos_event_wait_until) | `public` |

### 通用堆索引

头文件 [rtos_heap.h](../BitRTOS/Core/Inc/rtos_heap.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_heap_alloc`](#api-rtos_heap_alloc) | `public` |
| [`rtos_heap_free`](#api-rtos_heap_free) | `public` |
| [`rtos_heap_get_alloc_count`](#api-rtos_heap_get_alloc_count) | `public` |
| [`rtos_heap_get_free`](#api-rtos_heap_get_free) | `public` |
| [`rtos_heap_get_free_count`](#api-rtos_heap_get_free_count) | `public` |
| [`rtos_heap_get_max_alloc`](#api-rtos_heap_get_max_alloc) | `public` |
| [`rtos_heap_init`](#api-rtos_heap_init) | `public` |

### 固定块内存池索引

头文件 [rtos_mem.h](../BitRTOS/Core/Inc/rtos_mem.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_mempool_alloc`](#api-rtos_mempool_alloc) | `public` |
| [`rtos_mempool_free`](#api-rtos_mempool_free) | `public` |
| [`rtos_mempool_get_free`](#api-rtos_mempool_get_free) | `public` |
| [`rtos_mempool_init`](#api-rtos_mempool_init) | `public` |
| [`rtos_mempool_init_indexed`](#api-rtos_mempool_init_indexed) | `public` |

### 软件定时器索引

头文件 [rtos_timer.h](../BitRTOS/Core/Inc/rtos_timer.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_timer_change_period`](#api-rtos_timer_change_period) | `application` |
| [`rtos_timer_create`](#api-rtos_timer_create) | `application` |
| [`rtos_timer_delete`](#api-rtos_timer_delete) | `application` |
| [`rtos_timer_init`](#api-rtos_timer_init) | `initialization-internal` |
| [`rtos_timer_service_task`](#api-rtos_timer_service_task) | `internal-task-entry` |
| [`rtos_timer_start`](#api-rtos_timer_start) | `application` |
| [`rtos_timer_start_at`](#api-rtos_timer_start_at) | `application` |
| [`rtos_timer_fence_submit`](#api-rtos_timer_fence_submit) | `application` |
| [`rtos_timer_fence_poll`](#api-rtos_timer_fence_poll) | `application` |
| [`rtos_timer_stop`](#api-rtos_timer_stop) | `application` |

### 业务进度看门狗索引

头文件 [rtos_watchdog.h](../BitRTOS/Core/Inc/rtos_watchdog.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_watchdog_init`](#api-rtos_watchdog_init) | `application` |
| [`rtos_watchdog_progress`](#api-rtos_watchdog_progress) | `application` |
| [`rtos_watchdog_check`](#api-rtos_watchdog_check) | `application` |

### 临界区与业务延迟诊断索引

诊断使用 [rtos_diag.h](../BitRTOS/Core/Inc/rtos_diag.h) 和 [rtos_diag.c](../BitRTOS/Services/rtos_diag.c)，屏蔽包装函数由 [rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h) 声明。默认关闭。用法见[分段诊断](README.md#diagnostic-window)。

| 符号 | 分类 |
|---|---|
| [`rtos_diag_start`](#api-rtos_diag_start) | `application` |
| [`rtos_diag_stop`](#api-rtos_diag_stop) | `application` |
| [`rtos_diag_mark`](#api-rtos_diag_mark) | `application` |
| [`rtos_diag_snapshot`](#api-rtos_diag_snapshot) | `application` |
| [`rtos_diag_read`](#api-rtos_diag_read) | `application` |
| [`rtos_diag_counter`](#api-rtos_diag_counter) | `bsp` |
| [`rtos_diag_lock`](#api-rtos_diag_lock) | `port_internal` |
| [`rtos_diag_unlock`](#api-rtos_diag_unlock) | `port_internal` |

### 性能与资源观测索引

头文件 [rtos_perf.h](../BitRTOS/Core/Inc/rtos_perf.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_perf_cycles_to_us`](#api-rtos_perf_cycles_to_us) | `internal-timing` |
| [`rtos_perf_get_all_tasks`](#api-rtos_perf_get_all_tasks) | `application` |
| [`rtos_perf_get_all_tasks_basic`](#api-rtos_perf_get_all_tasks_basic) | `application` |
| [`rtos_perf_get_cpu_usage`](#api-rtos_perf_get_cpu_usage) | `application` |
| [`rtos_perf_get_cycles`](#api-rtos_perf_get_cycles) | `internal-timing` |
| [`rtos_perf_get_memory`](#api-rtos_perf_get_memory) | `application` |
| [`rtos_perf_get_switch_rate`](#api-rtos_perf_get_switch_rate) | `application` |
| [`rtos_perf_get_system`](#api-rtos_perf_get_system) | `application` |
| [`rtos_perf_get_task`](#api-rtos_perf_get_task) | `application` |
| [`rtos_perf_init`](#api-rtos_perf_init) | `initialization-internal` |
| [`rtos_perf_init_cycles`](#api-rtos_perf_init_cycles) | `internal-timing` |
| [`rtos_perf_on_context_switch`](#api-rtos_perf_on_context_switch) | `internal-kernel-hook` |
| [`rtos_perf_on_pend_switch`](#api-rtos_perf_on_pend_switch) | `internal-kernel-hook` |
| [`rtos_perf_on_scheduler_start`](#api-rtos_perf_on_scheduler_start) | `internal-kernel-hook` |
| [`rtos_perf_on_task_created`](#api-rtos_perf_on_task_created) | `internal-kernel-hook` |
| [`rtos_perf_on_task_deleted`](#api-rtos_perf_on_task_deleted) | `internal-kernel-hook` |
| [`rtos_perf_register_pool`](#api-rtos_perf_register_pool) | `internal-observer` |
| [`rtos_perf_reset`](#api-rtos_perf_reset) | `application` |
| [`rtos_perf_scan_stack`](#api-rtos_perf_scan_stack) | `application` |
| [`rtos_perf_task_at`](#api-rtos_perf_task_at) | `internal-observer` |
| [`rtos_perf_task_registry_count`](#api-rtos_perf_task_registry_count) | `internal-observer` |

### USB 设备、适配与回调索引

头文件 [rtos_usb.h](../BitRTOS/Core/Inc/rtos_usb.h)。

| 符号 | 分类 |
|---|---|
| [`rtos_usb_cdc_available`](#api-rtos_usb_cdc_available) | `application` |
| [`rtos_usb_cdc_flush_rx`](#api-rtos_usb_cdc_flush_rx) | `application` |
| [`rtos_usb_cdc_init`](#api-rtos_usb_cdc_init) | `application` |
| [`rtos_usb_cdc_is_connected`](#api-rtos_usb_cdc_is_connected) | `application` |
| [`rtos_usb_cdc_isr`](#api-rtos_usb_cdc_isr) | `application` |
| [`rtos_usb_cdc_read`](#api-rtos_usb_cdc_read) | `application` |
| [`rtos_usb_cdc_write`](#api-rtos_usb_cdc_write) | `application` |
| [`rtos_usb_free`](#api-rtos_usb_free) | `application` |
| [`rtos_usb_hid_read`](#api-rtos_usb_hid_read) | `application` |
| [`rtos_usb_hid_write`](#api-rtos_usb_hid_write) | `application` |
| [`rtos_usb_init`](#api-rtos_usb_init) | `application` |
| [`rtos_usb_irq_dispatch`](#api-rtos_usb_irq_dispatch) | `application` |
| [`rtos_usb_malloc`](#api-rtos_usb_malloc) | `application` |
| [`rtos_usb_mq_create`](#api-rtos_usb_mq_create) | `osal-adapter` |
| [`rtos_usb_mq_delete`](#api-rtos_usb_mq_delete) | `osal-adapter` |
| [`rtos_usb_mq_recv`](#api-rtos_usb_mq_recv) | `osal-adapter` |
| [`rtos_usb_mq_send`](#api-rtos_usb_mq_send) | `osal-adapter` |
| [`rtos_usb_msc_get_stats`](#api-rtos_usb_msc_get_stats) | `application` |
| [`rtos_usb_msleep`](#api-rtos_usb_msleep) | `application` |
| [`rtos_usb_mutex_create`](#api-rtos_usb_mutex_create) | `osal-adapter` |
| [`rtos_usb_mutex_delete`](#api-rtos_usb_mutex_delete) | `osal-adapter` |
| [`rtos_usb_mutex_give`](#api-rtos_usb_mutex_give) | `osal-adapter` |
| [`rtos_usb_mutex_take`](#api-rtos_usb_mutex_take) | `osal-adapter` |
| [`rtos_usb_register_isr`](#api-rtos_usb_register_isr) | `application` |
| [`rtos_usb_sem_create`](#api-rtos_usb_sem_create) | `osal-adapter` |
| [`rtos_usb_sem_delete`](#api-rtos_usb_sem_delete) | `osal-adapter` |
| [`rtos_usb_sem_give`](#api-rtos_usb_sem_give) | `osal-adapter` |
| [`rtos_usb_sem_reset`](#api-rtos_usb_sem_reset) | `osal-adapter` |
| [`rtos_usb_sem_take`](#api-rtos_usb_sem_take) | `osal-adapter` |
| [`rtos_usb_thread_create`](#api-rtos_usb_thread_create) | `osal-adapter` |
| [`rtos_usb_thread_delete`](#api-rtos_usb_thread_delete) | `osal-adapter` |
| [`rtos_usb_thread_schedule_other`](#api-rtos_usb_thread_schedule_other) | `osal-adapter` |
| [`rtos_usb_timeout_ticks`](#api-rtos_usb_timeout_ticks) | `conversion-inline` |
| [`rtos_usb_timer_create`](#api-rtos_usb_timer_create) | `osal-adapter` |
| [`rtos_usb_timer_delete`](#api-rtos_usb_timer_delete) | `osal-adapter` |
| [`rtos_usb_timer_delete_checked`](#api-rtos_usb_timer_delete_checked) | `osal-adapter` |
| [`rtos_usb_timer_start`](#api-rtos_usb_timer_start) | `osal-adapter` |
| [`rtos_usb_timer_stop`](#api-rtos_usb_timer_stop) | `osal-adapter` |

### 内核配置函数式宏索引

头文件 [rtos_config.h](../BitRTOS/Core/Inc/rtos_config.h)。

| 符号 | 分类 |
|---|---|
| [`RTOS_ASSERT`](#api-RTOS_ASSERT) | `macro` |
| [`RTOS_ASSERT_ISR_OK`](#api-RTOS_ASSERT_ISR_OK) | `macro` |
| [`RTOS_ASSERT_ISR_STATE_OK`](#api-RTOS_ASSERT_ISR_STATE_OK) | `macro` |

### USB 配置函数式宏索引

头文件 [usb_config.h](../BitRTOS/Core/Inc/usb_config.h)。

| 符号 | 分类 |
|---|---|
| [`CONFIG_USB_PRINTF`](#api-CONFIG_USB_PRINTF) | `configuration-macro` |

### CherryUSB OSAL 桥接索引

头文件 [usb_osal.h](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)。

| 符号 | 分类 |
|---|---|
| [`usb_osal_enter_critical_section`](#api-usb_osal_enter_critical_section) | `third-party-bridge` |
| [`usb_osal_free`](#api-usb_osal_free) | `third-party-bridge` |
| [`usb_osal_leave_critical_section`](#api-usb_osal_leave_critical_section) | `third-party-bridge` |
| [`usb_osal_malloc`](#api-usb_osal_malloc) | `third-party-bridge` |
| [`usb_osal_mq_create`](#api-usb_osal_mq_create) | `third-party-bridge` |
| [`usb_osal_mq_delete`](#api-usb_osal_mq_delete) | `third-party-bridge` |
| [`usb_osal_mq_recv`](#api-usb_osal_mq_recv) | `third-party-bridge` |
| [`usb_osal_mq_send`](#api-usb_osal_mq_send) | `third-party-bridge` |
| [`usb_osal_msleep`](#api-usb_osal_msleep) | `third-party-bridge` |
| [`usb_osal_mutex_create`](#api-usb_osal_mutex_create) | `third-party-bridge` |
| [`usb_osal_mutex_delete`](#api-usb_osal_mutex_delete) | `third-party-bridge` |
| [`usb_osal_mutex_give`](#api-usb_osal_mutex_give) | `third-party-bridge` |
| [`usb_osal_mutex_take`](#api-usb_osal_mutex_take) | `third-party-bridge` |
| [`usb_osal_sem_create`](#api-usb_osal_sem_create) | `third-party-bridge` |
| [`usb_osal_sem_create_counting`](#api-usb_osal_sem_create_counting) | `third-party-bridge` |
| [`usb_osal_sem_delete`](#api-usb_osal_sem_delete) | `third-party-bridge` |
| [`usb_osal_sem_give`](#api-usb_osal_sem_give) | `third-party-bridge` |
| [`usb_osal_sem_reset`](#api-usb_osal_sem_reset) | `third-party-bridge` |
| [`usb_osal_sem_take`](#api-usb_osal_sem_take) | `third-party-bridge` |
| [`usb_osal_thread_create`](#api-usb_osal_thread_create) | `third-party-bridge` |
| [`usb_osal_thread_delete`](#api-usb_osal_thread_delete) | `third-party-bridge` |
| [`usb_osal_thread_schedule_other`](#api-usb_osal_thread_schedule_other) | `third-party-bridge` |
| [`usb_osal_timer_create`](#api-usb_osal_timer_create) | `third-party-bridge` |
| [`usb_osal_timer_delete`](#api-usb_osal_timer_delete) | `third-party-bridge` |
| [`usb_osal_timer_start`](#api-usb_osal_timer_start) | `third-party-bridge` |
| [`usb_osal_timer_stop`](#api-usb_osal_timer_stop) | `third-party-bridge` |

### MSC 介质回调索引

头文件 [usbd_msc.h](../BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.h)。

| 符号 | 分类 |
|---|---|
| [`usbd_msc_get_cap`](#api-usbd_msc_get_cap) | `driver-callback` |
| [`usbd_msc_sector_read`](#api-usbd_msc_sector_read) | `driver-callback` |
| [`usbd_msc_sector_write`](#api-usbd_msc_sector_write) | `driver-callback` |

### DWC2 端口参数回调索引

头文件 [usb_dwc2_param.h](../BitRTOS/lib/third/CherryUSB/port/dwc2/usb_dwc2_param.h)。

| 符号 | 分类 |
|---|---|
| [`dwc2_get_user_fifo_config`](#api-dwc2_get_user_fifo_config) | `driver-callback` |

<a id="contracts-kernel"></a>
## 内核、任务、调度与移植层契约

本节按公共头和实现记录行为与调用者约束。
公共头既有应用API，也有内核/移植导出，“可见”不等于应用可直接调用。

### 检索与共用前提

移植符号的实现链接以 [M4F/M7F 兼容端口](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c) 为例。根据[端口表](../BitRTOS/Port/README.md)打开目标的 `port.c`，可直接查看启动检查、初始栈、异常入口和切换汇编。例如 [M0](../BitRTOS/Port/GCC/ARM_CM0/port.c) 和 [M4F](../BitRTOS/Port/GCC/ARM_CM4F/port.c) 的首任务启动路径不同。

- 按完整符号名或稳定锚点 `#api-符号名` 检索，机器导航见 [api_index.json](api_index.json)。
- `application`为应用入口，`weak_hook`为可覆盖钩子；`internal_export`/`port_internal`仅内核协议，
  `exception_entry` 仅适用于对应异常，`inline_port` 和 `port_lowlevel` 需遵循端口协议。
- 合法syscall ISR默认指F446四位逻辑优先级5..15，编码值>=0x50。除逐项标明的只读
  寄存器/全局诊断观察外，0..4及NMI/HardFault禁止调用内核对象API。断言关闭不会放宽
  限制，也不保证运行时安全拒绝；诊断观察不授权随后修改内核状态。
- “不阻塞”指不进入任务等待，不保证短耗时、无临界区或无扫描/复制/调度。
- 所有指针须实际可访问、对齐和满足存储寿命；未经说明的API不提供任意地址探测。
- 存活TCB地址登记可拒绝未登记/构造中对象，不能识别旧指针是否指向同址重建的新任务。
- 任务优先级数值越小越高，栈容量为32位字，timeout/delay单位是RTOS tick。
  有限等待使用1..0x7fffffff；调度器对更大值执行永久阻塞，不是报PARAM或截到最大有限值。
- 实际阻塞要求运行任务、调度RUNNING，并且退出API自身的临界区后PendSV可响应。
  调用者已经持有外层临界区或保留中断屏蔽时，等待路径会拒绝，立即完成路径仍可执行。

### 应用入口、任务与钩子

<a id="api-rtos_get_version"></a>
#### `rtos_get_version`

类别：`application`。声明：[rtos.h](../BitRTOS/Core/Inc/rtos.h)；实现：[rtos_kernel.c](../BitRTOS/Core/Src/rtos_kernel.c)。

```c
const char *rtos_get_version(void);
```

- 参数：无参数。
- 上下文：任意上下文只读查询。
- 行为/阻塞：返回版本常量，不阻塞、不分配内存。
- 返回/失败：返回静态字符串"1.0.0"，不是Git提交身份。
- 寿命/所有权：只读静态字符串，不得修改或释放。

<a id="api-rtos_init"></a>
#### `rtos_init`

类别：`application`。声明：[rtos.h](../BitRTOS/Core/Inc/rtos.h)；实现：[rtos_kernel.c](../BitRTOS/Core/Src/rtos_kernel.c)。

```c
rtos_status_t rtos_init(void);
```

- 参数：无参数；BSP先完成时钟、内存和中断基础配置。
- 上下文：仅启动Thread，start之前调用一次；入口无ISR安全拒绝保证。
- 行为/阻塞：依次调用 perf_init、可选 heap_init、sched_init（含静态 Idle）、可选 timer_init；不进入任务等待。
- 返回/失败：idle_tcb已存在返回ALREADY，否则逐项透传错误；成功OK。失败可能已完成前序初始化，不提供全系统事务回滚。
- 寿命/所有权：建立全局内核/服务对象，不作为运行中重置入口。
- 边界：不会自动创建所有应用IPC对象池；应用须显式init各对象。

<a id="api-rtos_start"></a>
#### `rtos_start`

类别：`application`。声明：[rtos.h](../BitRTOS/Core/Inc/rtos.h)；实现：[rtos_kernel.c](../BitRTOS/Core/Src/rtos_kernel.c)。

```c
rtos_status_t rtos_start(void);
```

- 参数：无参数；已init成功、ready集合和BSP异常配置有效。
- 上下文：启动Thread。
- 行为/阻塞：在特权 Thread 的 MSP 上调用 sched_start。主线通过 SVC 进入首任务，基线直接启动。成功不再返回。
- 返回/失败：ISR 返回 `RTOS_ERR_ISR`，状态非 NOT_STARTED 返回 `RTOS_ERR_ALREADY`，
  缺少首任务返回 `RTOS_ERR_SCHED`。无效时钟周期返回 `RTOS_ERR_PARAM`，修正
  `SystemCoreClock` 或 Tick 配置后可重试。开启栈保护但 MPU 不可用时返回
  `RTOS_ERR_PARAM`，与已有 MPU 区域冲突时返回 `RTOS_ERR_BUSY`。优先级或硬件浮点许可不符返回 `RTOS_ERR_PARAM`。临界区未退出、主线 FAULTMASK 或 M33 PSPLIM 非零等冲突返回 `RTOS_ERR_BUSY`。
- 寿命/所有权：成功后使用任务各自PSP，不再继续普通启动调用流程。

<a id="api-rtos_task_create"></a>
#### `rtos_task_create`

仅在 `RTOS_CONFIG_USE_DYNAMIC_TASKS=1` 时提供。禁用后请使用
[`rtos_task_create_static`](#api-rtos_task_create_static)，由调用方提供 TCB 和栈。

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_create(rtos_tcb_t **tcb_out,
    uint32_t stack_size,
    rtos_task_func_t entry,
    void *arg,
    rtos_prio_t priority,
    const char *name);
```

- 参数：tcb_out 为非 NULL 可写输出。stack_size 以 32 位栈字计，Cortex-M 至少 96，开启 MPU 栈保护时至少 112，ESP RV32 至少 128，Xtensa 至少 256。entry 是非 NULL 入口。arg 可空，按借用处理。priority 为 0 到 MAX_PRIORITIES-1。name 可空，否则须为调用期间稳定的 NUL 结尾字符串。
- 上下文：Thread，启动前或运行中；ISR明确拒绝。
- 行为/阻塞：从堆分别分配 TCB 和栈，构造并登记为 READY。每次分配失败时，尝试回收已切出的动态自删任务；有回收才重试该次分配一次。回收以进入时的待回收数量为本轮上限，每次只摘一个任务，并在同一临界区释放其栈和 TCB；项间不额外持有保护，无外层屏蔽且调度运行时可被抢占。抢占配置下，更高优先级任务可能在 API 返回前运行。该调用不登记等待。
- 返回/失败：ISR、NULL、PARAM（优先级非法、栈低于配置对应下限或超过配置堆扣除TCB裸大小后的上界）、NO_MEM（实际堆分配失败）、ALREADY（地址已保留）、BUSY（同一任务重入创建）、OK。分配失败时回收本次已分配空间，保留原tcb_out。 本次启动的身份空间耗尽时返回 `RTOS_ERR_OVERFLOW`，不会复用旧身份。
- 从第一笔分配前起，创建者可被抢占或挂起。内核拒绝在创建者完成发布或回滚之前删除它。若创建者被挂起，管理任务必须恢复它，才能完成构造。
- 寿命/所有权：成功后TCB/栈归任务生命周期；arg内容不复制，name截断复制；删除后不得使用句柄。
- 边界：分配失败后的回收耗时随待回收批次增长；预检最大块只反映查询时刻。该入口仅在 `RTOS_CONFIG_USE_DYNAMIC_TASKS=1` 时声明，依赖通用堆。`MAX_TASKS` 不限制可创建任务数。

<a id="api-rtos_task_create_static"></a>
#### `rtos_task_create_static`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_create_static(rtos_tcb_t *tcb,
    rtos_stack_t *stack_buf,
    uint32_t stack_size,
    rtos_task_func_t entry,
    void *arg,
    rtos_prio_t priority,
    const char *name);
```

- 参数：tcb 为自然对齐控制块。stack_buf 为调用方栈。stack_size 以栈字计，Cortex-M 至少 96，开启 MPU 栈保护时至少 112，ESP RV32 至少 128，Xtensa 至少 256，上限为 0x7fffffff/sizeof(rtos_stack_t)。entry 非 NULL，arg 可空，priority 合法，name 可空否则须为有效字符串。
- 上下文：仅Thread。
- 行为/阻塞：在同一临界区保留TCB与栈范围，初始化后加入READY；无heap分配，抢占模式下可能立即调度。
- 返回/失败：ISR、NULL、PARAM(自然对齐、栈长、优先级、地址范围越界或与自身／另一存活任务重叠)、ALREADY(同一TCB构造中或存活)、BUSY(同一任务重入创建)、OK。参数或登记检查失败时保留原存储。 本次启动的身份空间耗尽时返回 `RTOS_ERR_OVERFLOW`，不会复用旧身份。
- 内核从预留存储之前到发布或失败清理完成为止保护创建者。其他任务仍可抢占创建者，但此时调用 `rtos_task_delete` 删除创建者会返回 `RTOS_ERR_BUSY`。
- 寿命/所有权：调用方保证完整TCB/栈真实容量、互不重叠、栈8字节对齐；存储保持到任务实际切出和所有内核引用结束。
- 边界：实现仅检查stack_buf对齐到_Alignof(rtos_stack_t)，不能声称4字节对齐一定被拒绝；port会向下8字节对齐栈顶。

**安全任务句柄的共用约定**

`rtos_task_handle_t` 在本次系统启动内按值传递。操作时核对桶号、任务编号和代次，不从应用保存的地址推断任务身份。零编号或桶越界返回 `RTOS_ERR_PARAM`，格式合法但无匹配的已发布任务返回 `RTOS_ERR_DELETED`。句柄不能延长任务、消息或外设对象的寿命。发布和替换句柄时要保护整个值，不能假设多字复制原子。

<a id="api-rtos_task_handle_create"></a>
#### `rtos_task_handle_create`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_handle_create(rtos_task_handle_t *handle_out, uint32_t stack_size, rtos_task_func_t entry, void *arg, rtos_prio_t priority, const char *name);
```

要求 `RTOS_CONFIG_USE_DYNAMIC_TASKS=1` 且已启用堆。仅限线程，初始化后可在启动前调用。可写输出 `handle_out` 不能为空，`stack_size` 以栈字计，`entry` 必须有效，`arg` 是借用的参数，`priority` 在配置范围内，`name` 可为空或传入可复制字符串。

动态分配、构造和失败清理同 [rtos_task_create](#api-rtos_task_create)。只有成功时发布身份值。即使子任务立即自删，调用方也无需读取已释放的 TCB。余额不足返回 `RTOS_ERR_NO_MEM`，身份耗尽返回 `RTOS_ERR_OVERFLOW`。

<a id="api-rtos_task_handle_create_static"></a>
#### `rtos_task_handle_create_static`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_handle_create_static(rtos_task_handle_t *handle_out, rtos_tcb_t *tcb, rtos_stack_t *stack_buf, uint32_t stack_size, rtos_task_func_t entry, void *arg, rtos_prio_t priority, const char *name);
```

仅限线程。初始化后提供独立可写的 `handle_out`、静态 `tcb`、对齐的 `stack_buf`，以及以栈字计的 `stack_size`。有效入口 `entry`、借用参数 `arg`、初始优先级 `priority` 和可选名称 `name` 遵循 [rtos_task_create_static](#api-rtos_task_create_static) 的约束。

在同一临界区发布 READY 和句柄。输出与本任务 TCB 或栈重叠返回 `RTOS_ERR_PARAM`，空输出返回 `RTOS_ERR_NULL`，身份耗尽返回 `RTOS_ERR_OVERFLOW`。失败保持输出。静态栈的回收仍需确认实际切出。

<a id="api-rtos_task_get_handle"></a>
#### `rtos_task_get_handle`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_get_handle(const rtos_tcb_t *task, rtos_task_handle_t *handle_out);
```

线程传入已受寿命保护的任务地址 `task`，或用 NULL 选择当前任务。`handle_out` 是独立的可写输出。只在发布状态下签发身份。不阻塞，无当前任务、目标未登记或处于构造期返回 `RTOS_ERR_PARAM`，空输出返回 `RTOS_ERR_NULL`，ISR 返回 `RTOS_ERR_ISR`。失败不写输出。

只在可信交接点转换一次。如果旧地址已经复用，此接口取得的是当前登记的身份。不能靠重新转换失效地址恢复旧任务。

<a id="api-rtos_task_handle_get_priority"></a>
#### `rtos_task_handle_get_priority`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_handle_get_priority(rtos_task_handle_t handle, rtos_prio_t *priority_out);
```

线程或合规 ISR 查询 `handle` 对应的当前有效优先级，包含继承提升。只在 `RTOS_OK` 时写入可写输出 `priority_out`，空输出返回 `RTOS_ERR_NULL`。身份失效返回 `RTOS_ERR_DELETED`，格式无效返回 `RTOS_ERR_PARAM`。快照不延长任务寿命。

<a id="api-rtos_task_handle_set_priority"></a>
#### `rtos_task_handle_set_priority`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_handle_set_priority(rtos_task_handle_t handle, rtos_prio_t priority);
```

线程或合规 ISR 为 `handle` 指定新基础优先级 `priority`。无效范围或改变 Idle 固定优先级返回 `RTOS_ERR_PARAM`。过期身份返回 `RTOS_ERR_DELETED`。成功时按[调级规则](#api-rtos_task_set_priority)处理继承与重排，可能请求调度。

<a id="api-rtos_task_handle_suspend"></a>
#### `rtos_task_handle_suspend`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_handle_suspend(rtos_task_handle_t handle);
```

线程可挂起 `handle` 对应的任务，合规 ISR 只可挂起其他任务。中断中指向当前任务返回 `RTOS_ERR_ISR`，不能切出时自挂起返回 `RTOS_ERR_SCHED`。Idle 不可挂起。旧身份返回 `RTOS_ERR_DELETED`。已登记的对象等待会被取消，持有的锁仍归该任务，详见[挂起契约](#api-rtos_task_suspend)。

<a id="api-rtos_task_handle_resume"></a>
#### `rtos_task_handle_resume`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_handle_resume(rtos_task_handle_t handle);
```

线程或合规 ISR 恢复 `handle` 对应的挂起任务。同一临界区核对身份、状态及就绪入链。活任务未挂起也返回 `RTOS_OK`，过期身份返回 `RTOS_ERR_DELETED`，格式无效返回 `RTOS_ERR_PARAM`。恢复不会恢复已被挂起打断的等待。

<a id="api-rtos_task_handle_notify"></a>
#### `rtos_task_handle_notify`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_handle_notify(rtos_task_handle_t handle, uint32_t value, rtos_notify_type_t type);
```

线程或合规 ISR 将 `value` 发送给 `handle` 对应的任务。`type` 选 VALUE 覆盖、BIT 按位或、INCREMENT 加一。递增模式忽略提供的值，32 位计数可回绕。非法模式或格式返回 `RTOS_ERR_PARAM`，旧身份返回 `RTOS_ERR_DELETED`。成功只表示已提交通知。可能唤醒等待者并请求调度，重复发布可能合并。

<a id="api-rtos_task_handle_delete"></a>
#### `rtos_task_handle_delete`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_handle_delete(rtos_task_handle_t handle);
```

仅线程可删除 `handle` 对应的任务。过期身份返回 `RTOS_ERR_DELETED`，Idle 或无效格式返回 `RTOS_ERR_PARAM`，目标处于创建保护期返回 `RTOS_ERR_BUSY`。ISR 返回 `RTOS_ERR_ISR`。显式指向自身时要求可切出，否则返回 `RTOS_ERR_SCHED`。

成功自删不再返回。注销后身份立即失效。动态任务清理、锁移交与静态存储寿命见 [rtos_task_delete](#api-rtos_task_delete)。句柄失效不能证明栈已经切出。

<a id="api-rtos_task_delete"></a>
#### `rtos_task_delete`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_delete(rtos_tcb_t *tcb);
```

- 参数：tcb：存活任务；NULL或显式current均为自删除。
- 上下文：仅Thread；ISR始终ISR。自删除还要求当前允许切出。
- 行为/阻塞：摘调度/等待链，撤销继承，移交所持mutex，失效next并注销登记；可调度，无等待完成协议。
- 返回/失败：ISR、NULL(无当前)、PARAM(未登记/已删/idle)、BUSY(目标正在创建任务，保留目标状态)、SCHED(自删不能切出)、OK。自删正常切走，不能依赖之后继续业务。
- 寿命/所有权：其他动态任务立即释放 TCB 和栈；动态自删在切出后由 Idle 或低内存下的动态任务创建回收。延期回收的摘链与该项两块存储释放在同一临界区完成，链首仍为 current 时不回收；不会把整批存储藏到已脱链的私有列表。静态任务存储由调用方持有，静态自删后须等待实际切出才可重用。
- 边界：不自动释放普通heap块、外设和业务缓冲。地址句柄无跨同址重建的通用代次保护。

<a id="api-rtos_task_get_id"></a>
#### `rtos_task_get_id`

类别 `application`。声明见 [rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)，实现见 [rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_get_id(const rtos_tcb_t *task, uint32_t *id_out);
```

- 参数为已发布的任务地址 `task` 和可写的独立输出 `id_out`。两者均不可为空。
- 上下文限 Thread。启动阶段或任务运行中均可查询，不阻塞。
- 行为是在临界区内检查登记并复制编号。构造中或已注销的地址返回 `RTOS_ERR_PARAM`，空指针返回 `RTOS_ERR_NULL`，ISR 返回 `RTOS_ERR_ISR`。只有 `RTOS_OK` 写回输出。
- 任务在查询期间须保持有效，返回编号不延长任务寿命。若需要确认静态任务退出，应在允许目标退出前记录编号。
- 低 32 位编号在 `UINT32_MAX` 后从 1 开始。不能跨复位或跨编号回绕依赖其唯一性。要把身份交给异步生产者，请使用 [安全任务句柄](#api-rtos_task_get_handle)。

<a id="api-rtos_task_check_exit"></a>
#### `rtos_task_check_exit`

类别 `application`。声明见 [rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)，实现见 [rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_check_exit(const rtos_tcb_t *task, uint32_t task_id);
```

- 参数为已成功创建且存储仍有效的静态任务 `task`，以及在该代任务存活时读取的 `task_id`。
- 限 Thread，不阻塞。不得在删除钩子中调用。以临界区内的瞬时结果为准。
- 同代任务已标记删除、离开存活登记且既非当前任务也非切换候选时返回 `RTOS_OK`。其余同代状态返回 `RTOS_ERR_BUSY`。其他代次或有效动态任务返回 `RTOS_ERR_PARAM`，空指针返回 `RTOS_ERR_NULL`，ISR 返回 `RTOS_ERR_ISR`。
- 调用者必须持有静态 TCB 和栈，全程串行管理重建、查询与复用。禁止传入已释放的动态地址。该接口不会回收外设、载荷或应用的其他引用。
- 管理任务应发出协作退出请求，等待时让出运行机会并设置截止时间。超时保留原存储并记录异常，不能凭超时或同址新任务的存在重用栈。编号回绕限制同 `rtos_task_get_id`。

<a id="api-rtos_task_yield"></a>
#### `rtos_task_yield`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
void rtos_task_yield(void);
```

- 参数：无参数。
- 上下文：Thread；ISR实际直接return。
- 行为/阻塞：运行且current=RUNNING时把当前任务放到同级队尾，再选择最高优先级就绪任务；有不同候选时挂起PendSV。合作模式仅在实际请求该切换后记录一次主动让出许可，PendSV 提交时据最新就绪位图和队头重选，再消耗许可；期间 IRQ 唤醒更高任务或挂起旧候选都不会固定旧选择。
- 返回/失败：void，无等待/错误码。
- 寿命/所有权：不转移资源。
- 边界：合作模式下可主动把 CPU 交给已就绪的高优先级任务；无不同候选时不保留未来让出许可，调度暂停会清除待提交许可。普通 IRQ/Tick 不因此获得抢占运行中应用任务的权限。最低优先级的应用任务只在同级应用任务间轮转，所有应用均阻塞时才运行 Idle。调度暂停时 yield 无操作。

<a id="api-rtos_task_delay"></a>
#### `rtos_task_delay`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
void rtos_task_delay(rtos_tick_t ticks);
```

- 参数：ticks：tick数量；0等价yield；有限使用1..0x7fffffff；更大值包括WAIT_FOREVER会永久BLOCKED。
- 上下文：运行Thread；ISR空操作。非零值在调度未运行、挂起、无当前或调用者已有外层临界区／中断屏蔽时直接返回。
- 行为/阻塞：离开READY并在有限到期时重回READY；可能阻塞。
- 返回/失败：void；无错误码，返回不证明真正延时过。
- 寿命/所有权：不清理业务资源；持有他人需要的锁时延时会影响业务。
- 边界：单次有限等待上限不是系统运行寿命；超过范围不是截到最大有限值。

<a id="api-rtos_task_delay_until"></a>
#### `rtos_task_delay_until`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
void rtos_task_delay_until(rtos_tick_t *last_wake_tick, rtos_tick_t period);
```

- 参数：last_wake_tick：独占可写周期基准，首次用当前tick初始化；period：非0 tick周期，有限值应在1..0x7fffffff。
- 上下文：运行Thread；NULL/period=0、ISR、不可阻塞时直接返回，后两者不更新基准。
- 行为/阻塞：基准按周期推进，落后时跳过错过的周期对齐到下一未来点，再等待剩余时间。若上次等待因挂起和恢复提前返回，基准仍在未来，则沿用该基准。例如 100 时计划等待到 110，在 103 恢复并再次调用，仍等待 110。相邻调用的间隔须小于半圈，超过时先重新读取当前 Tick 建立基准。
- 返回 void，无独立范围错误码。允许等待时先确定计划基准再阻塞，提前恢复且目标仍在未来时保持基准不变。
- 寿命/所有权：每个周期任务保有自己的基准变量，不允许他人并发改写。
- 边界：实际是双参数周期接口，不能根据旧@param注释误当成单个绝对tick接口；不保证到期即获得CPU。

<a id="api-rtos_task_get_current"></a>
#### `rtos_task_get_current`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_tcb_t *rtos_task_get_current(void);
```

- 参数：无参数。
- 上下文：Thread/ISR只读观察；无ISR守卫。
- 行为/阻塞：直接读current_tcb，无临界区或阻塞。
- 返回/失败：返回当前任务指针，启动前可能NULL。
- 寿命/所有权：借用、不增加引用；不能跨删除长期保存。
- 边界：读取内核已发布的current_tcb；调度已选next而PendSV未提交时current仍是旧任务。
  PendSV提交后到异常返回前CPU仍处于Handler，指针已变也不证明目标任务执行过Thread代码。

<a id="api-rtos_task_get_priority"></a>
#### `rtos_task_get_priority`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_prio_t rtos_task_get_priority(const rtos_tcb_t *tcb);
```

- 参数：tcb：有效存活TCB，NULL表示current。
- 上下文：只读观察，无ISR守卫、无内部临界区或登记验证。
- 行为/阻塞：读有效priority，包括继承提升。
- 返回/失败：有目标返回priority；NULL且无current返回MAX_PRIORITIES非法哨兵。
- 寿命/所有权：非NULL须实际可访问，不能用该函数探测悬空句柄。
- 边界：不是基础优先级查询；跨字段快照和并发删除需调用方合法同步。

<a id="api-rtos_task_set_priority"></a>
#### `rtos_task_set_priority`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_set_priority(rtos_tcb_t *tcb, rtos_prio_t prio);
```

- 参数：tcb：存活任务，NULL=current；prio：0..MAX_PRIORITIES-1。
- 上下文：Thread或合法syscall ISR；默认F446逻辑优先级5..15。RTOS_ASSERT_ISR_OK仅在断言开启时检查优先级，关闭断言不放宽契约。
- 不阻塞。相同基础值直接成功。若旧基础等级受更强捐赠覆盖且新基础等级也未超过当前有效等级，只改基础值。可能影响继承时，沿受影响的锁依赖路径传播，必要时处理环内撤销。有效等级变化时才重挂相应节点，可能请求调度。
- 返回/失败：PARAM：无目标/非法prio/未登记/idle改非最低优先级；成功OK。
- 寿命/所有权：不转移TCB或栈所有权；地址复用不撤销旧裸句柄。
- 边界：有效priority可能因mutex继承保持高于所设基础prio。

<a id="api-rtos_task_suspend"></a>
#### `rtos_task_suspend`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_suspend(rtos_tcb_t *tcb);
```

- 参数：tcb：存活任务；NULL或显式current表示自挂起。
- 上下文：Thread；合法syscall ISR只允许挂起其他任务；自挂起ISR明确拒绝。
- 行为/阻塞：摘ready/delay/对象等待；被中止等待设DELETED，撤销继承，置SUSPENDED并可请求切换。
- 返回/失败：NULL(无current)、PARAM(未登记/idle)、ISR(自挂起)、SCHED(自挂起不能切出)、OK；重复挂起存活非idle仍可OK。
- 寿命/所有权：保留TCB、栈和业务资源；不会释放所持mutex。恢复不重建被中止的原等待。
- 边界：不是业务停止握手，挂起持锁者会影响其他任务。ASSERT开时仍检查合法IRQ门槛。

<a id="api-rtos_task_resume"></a>
#### `rtos_task_resume`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_resume(rtos_tcb_t *tcb);
```

- 参数：tcb：非NULL存活任务。
- 上下文：Thread或合法syscall ISR；默认F446逻辑优先级5..15。RTOS_ASSERT_ISR_OK仅在断言开启时检查优先级，关闭断言不放宽契约。
- 行为/阻塞：只有 SUSPENDED 转为 READY，追加到同级应用队尾。若目标处于最高就绪优先级，则用就绪队头重选；即使 `current_tcb` 仍指向刚阻塞、尚未切出的任务，也会更新候选。合作配置继续遵守当前运行应用主动让出的规则。该调用不登记等待。
- 返回/失败：NULL、PARAM(未登记)、OK；已非SUSPENDED也OK且不重复入链。
- 寿命/所有权：不分配/释放，不重建已取消的IPC或通知等待。
- 边界：恢复后原等待可返回DELETED；resume成功不是原资源等待成功。

<a id="api-rtos_task_notify"></a>
#### `rtos_task_notify`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_notify(rtos_tcb_t *tcb, uint32_t value, rtos_notify_type_t type);
```

- 参数：tcb：非NULL存活目标；value：32位值/位；type：VALUE覆盖、BIT或、INCREMENT加1(忽略value)，NONE非法。
- 上下文：Thread或合法syscall ISR；默认F446逻辑优先级5..15。RTOS_ASSERT_ISR_OK仅在断言开启时检查优先级，关闭断言不放宽契约。
- 行为/阻塞：置PENDING，仅正在等自身通知的BLOCKED/DELAYED任务被唤醒；不阻塞，可请求切换。
- 返回/失败：NULL、PARAM(未登记/非法type)、OK。INCREMENT按uint32_t回绕，不返回OVERFLOW。
- 寿命/所有权：值写在TCB，不能把value中的指针视为自动受管存储。
- 边界：通知可覆盖/合并，不是逐条消息FIFO；普通delay或其他IPC等待不会因通知直接提前结束。

<a id="api-rtos_task_notify_wait_until"></a>
#### `rtos_task_notify_wait_until`

[声明](../BitRTOS/Core/Inc/rtos_task.h) · [实现](../BitRTOS/Core/Src/rtos_task.c)

```c
rtos_status_t rtos_task_notify_wait_until(rtos_deadline_t deadline, uint32_t *recv_value);
```

仅限有当前任务的线程。先消费已有通知，否则按 `deadline` 剩余预算等待。`recv_value` 可为空。只有 `RTOS_OK` 时可消费输出，实际阻塞后的失败路径也可能写入当时的值。超时后到达的新通知保留到下一次等待。返回值还包括 `RTOS_ERR_TIMEOUT`、`RTOS_ERR_DELETED`、`RTOS_ERR_SCHED` 和 `RTOS_ERR_ISR`。

<a id="api-rtos_task_notify_wait"></a>
#### `rtos_task_notify_wait`

类别：`application`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
rtos_status_t rtos_task_notify_wait(rtos_tick_t timeout, uint32_t *recv_value);
```

- 参数：timeout：tick等待，0不等，有限1..0x7fffffff，更大按永久；recv_value：可NULL或有效uint32_t输出。
- 上下文：仅Thread，ISR明确ISR。必须有current；已有PENDING可直接消费，真正阻塞要求调度RUNNING且PendSV可响应。
- 行为/阻塞：已有通知则取出清状态；无通知且0立即返回，否则阻塞。
- 返回/失败：ISR、SCHED(无current/不允许阻塞)、TIMEOUT、DELETED(挂起中止)、OK。无等待失败不写输出；实际阻塞恢复后错误也会写当时notify_value。
- 寿命/所有权：输出全调用有效；仅result=OK清通知。超时后才到达的PENDING保留给下次调用。
- 边界：不能以错误输出非零判断本次成功，或把所有错误都当输出不变。

<a id="api-rtos_idle_hook"></a>
#### `rtos_idle_hook`

类别：`weak_hook`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_kernel.c](../BitRTOS/Core/Src/rtos_kernel.c)。

```c
void rtos_idle_hook(void);
```

- 参数：无参数。
- 上下文：USE_IDLE_HOOK=1时由idle在临界区外Thread调用。
- 行为/阻塞：默认弱定义 WFI。开启 RTOS_CONFIG_TICKLESS_IDLE 后由默认钩子尝试合并空闲 Tick。应用强定义覆盖时替代全部默认逻辑。
- 返回/失败：void；默认等中断，不是RTOS对象阻塞。
- 寿命/所有权：覆盖应快速返回，避免长期阻塞idle并延迟延期回收。
- 边界：idle不得被删除或挂起；USE_IDLE_HOOK=0时不调用，弱符号仍存在。

<a id="api-rtos_idle_task"></a>
#### `rtos_idle_task`

类别：`internal_export`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_task.c](../BitRTOS/Core/Src/rtos_task.c)。

```c
void rtos_idle_task(void *arg);
```

- 参数：arg：忽略，内核传NULL。
- 上下文：只供内核静态idle入口，应用禁止直接调用/创建副本。
- 行为/阻塞：循环处理自删延期回收、idle计数、WFI/idle_hook和每256轮栈巡检。回收逐项在同一临界区摘链并归还两块存储，项间退出该保护。栈巡检按桶进行，每个临界区最多访问 4 个节点，异常时提前结束该批。注销待检节点时推进游标，批次间在桶首插入的任务可能下一轮才受检。
- 返回/失败：正常不返回，栈钩子默认停机。
- 寿命/所有权：idleTCB/栈归内核静态存储。
- 边界：巡检不是每次切换；PERF关闭时只扫ready/delay，不能完整覆盖永久BLOCKED/SUSPENDED。

<a id="api-rtos_stack_overflow_hook"></a>
#### `rtos_stack_overflow_hook`

类别：`weak_hook`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_kernel.c](../BitRTOS/Core/Src/rtos_kernel.c)。

```c
void rtos_stack_overflow_hook(rtos_tcb_t *tcb);
```

- 参数为本次发现栈异常的已发布任务。TCB 仅在回调期间借用。
- 上下文：Idle/Thread，在临界区外且调度暂停时调用；不是故障任务或异常上下文。硬件 IRQ 保持开放，RTOS tick 与到期处理暂停且不补偿墙钟时间。
- 行为/阻塞：遍历活任务登记表时，一旦发现栈异常立即在原临界区内暂停调度，随后退出临界区调用钩子。默认弱定义无限循环；覆盖仅做短小非阻塞记录或受控复位，不得等待其他任务、RTOS tick 或依赖任务消费的日志。
- 返回/失败：void，默认不返回；覆盖返回后由内核恢复调度，可能立即运行已被 IRQ 唤醒的任务。
- 寿命/所有权：借用仅限本次调用，不能删除/释放传入 TCB 及其栈或长期保留指针。不得自行调用调度启动、暂停或恢复接口。合法 ISR 仍可改变任务字段，因此借用不等于一致快照；现场也可能已损坏。
- 边界：巡检跳过构造中的任务。删除时修正巡检游标，避免沿旧地址续扫。方法1检查TCB.stack_magic和保存SP是否低于栈底，方法2还检查实际栈首字；保存SP并非实时PSP。此机制要求 TCB 和栈地址仍可读，不提供任意损坏地址探测或全面越界隔离。IRQ 开放不放宽各 API 的非阻塞与上下文限制。

<a id="api-rtos_task_delete_hook"></a>
#### `rtos_task_delete_hook`

类别：`weak_hook`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_kernel.c](../BitRTOS/Core/Src/rtos_kernel.c)。

```c
void rtos_task_delete_hook(rtos_tcb_t *tcb);
```

- 参数：tcb：已从live/perf登记移除、尚未释放的待删TCB。
- 上下文：仅USE_DELETE_HOOK=1，在delete的内核临界区内执行。
- 行为/阻塞：弱默认空操作；覆盖只能短小非阻塞清理。
- 返回/失败：void；返回后删除继续。
- 寿命/所有权：不得释放内核TCB/栈或保存指针到删除后使用。
- 边界：默认开关0；不要在钩子中等待被屏蔽IRQ、对象或调度。

<a id="api-rtos_assert_fail"></a>
#### `rtos_assert_fail`

类别：`weak_hook`。声明：[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)；实现：[rtos_kernel.c](../BitRTOS/Core/Src/rtos_kernel.c)。

```c
void rtos_assert_fail(const char *cond, const char *file, int line);
```

- 参数：cond/file：静态诊断字符串；line：C int源行号。
- 上下文：可由Thread、ISR、临界区或违约高IRQ触发，不能假定普通任务上下文。
- 行为/阻塞：默认弱定义忽略参数并无限循环，可覆盖受控诊断/复位。
- 返回/失败：void；默认不返回；关闭ASSERT时宏不调用且不求值条件。
- 寿命/所有权：借用诊断参数，不释放或改写。
- 边界：用户覆盖若返回，宏后续代码继续；断言不是始终存在的参数验证。

### 调度器应用观察与内部导出

<a id="api-rtos_sched_init"></a>
#### `rtos_sched_init`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
rtos_status_t rtos_sched_init(void);
```

- 参数：无参数；应用优先使用完整rtos_init编排。
- 上下文：仅启动Thread，无统一入口ISR防护。
- 行为/阻塞：清kernel为NOT_STARTED，静态创建idle，初始化ID起点。
- 返回/失败：ALREADY(idle已建)，否则透传静态创建错误或OK；失败可能已清kernel。
- 寿命/所有权：全局静态内核，不可用作运行中复位。
- 边界：perf应先初始化，否则会漏掉idle观察登记。

<a id="api-rtos_sched_start"></a>
#### `rtos_sched_start`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
rtos_status_t rtos_sched_start(void);
```

- 参数：无参数，初始化与异常/时钟配置正确。
- 上下文：仅启动Thread；ISR明确拒绝。
- 行为/阻塞：端口保护启动窗口，选择首任务，校验并配置可选 FPU 和 SysTick，发布当前任务与
  RUNNING 状态后转交首任务入口。
- 返回/失败：ISR、ALREADY（非 NOT_STARTED）、SCHED（缺少首任务）或 PARAM（优先级、浮点许可或时钟
  周期无效）。可选 MPU 保护开启时，缺少区域返回 PARAM，已有配置返回 BUSY。
  启动上下文冲突返回 BUSY。失败时保留原调度状态与入口屏蔽值。
- 寿命/所有权：当前任务与栈必须有效，不能重复启动第二个内核。
- 边界：主线即使普通临界区使用 PRIMASK，启动仍用 BASEPRI。基线只用 PRIMASK。

<a id="api-rtos_sched_schedule"></a>
#### `rtos_sched_schedule`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_schedule(void);
```

- 参数：无参数；ready位图/环与current一致。
- 上下文：仅内核协议/合法异常路径，调用者已持有内核临界区；应用不可直接调用。无公共存活/上下文保护。
- 行为/阻塞：比较最高ready，按配置与状态选next并pend；非RUNNING或无ready直接返回。
- 返回/失败：void，不直接切CPU上下文。
- 寿命/所有权：调用者保证涉及TCB/栈存活。
- 边界：若仍选current会撤销过期next，并把当前READY恢复为RUNNING。

<a id="api-rtos_sched_add_ready"></a>
#### `rtos_sched_add_ready`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_add_ready(rtos_tcb_t *tcb);
```

- 参数：tcb：非NULL、priority合法且未在ready/delay链接的内核任务。
- 上下文：仅内核协议/合法异常路径，调用者已持有内核临界区；应用不可直接调用。无公共存活/上下文保护。
- 行为/阻塞：尾插ready环并置位图，不改state，不主动schedule。
- 返回/失败：void，NULL只有ASSERT保护，关闭断言不提供空指针安全。
- 寿命/所有权：调用者先建立合法TCB并管理状态。
- 边界：重复入链或同时占用delay会破坏复用链接字段。

<a id="api-rtos_sched_remove_ready"></a>
#### `rtos_sched_remove_ready`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_remove_ready(rtos_tcb_t *tcb);
```

- 参数：tcb：非NULL、按协议位于ready的任务。
- 上下文：仅内核协议/合法异常路径，调用者已持有内核临界区；应用不可直接调用。无公共存活/上下文保护。
- 行为/阻塞：摘ready环、更新head/bitmap、清next/prev；不改state或请求调度。
- 返回/失败：void，NULL只有ASSERT；不提供通用归属错误码。
- 寿命/所有权：不能以任意未链接/悬空TCB试探链。
- 边界：需与后续状态/调度更新组成同一事务。

<a id="api-rtos_sched_block"></a>
#### `rtos_sched_block`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_block(rtos_tcb_t *tcb, rtos_tick_t ticks);
```

- 参数：tcb：待阻塞存活任务；ticks：tick数量，含内部0情形。
- 上下文：仅内核协议/合法异常路径，调用者已持有内核临界区；应用不可直接调用。无公共存活/上下文保护。
- 行为/阻塞：先从ready摘除；>0x7fffffff永久BLOCKED不入delay，其他值设wake_tick=now+ticks并DELAYED入链。
- 返回/失败：void；ticks=0在此不是yield，而是登记到期点。
- 寿命/所有权：调用者先完成阻塞许可和对象等待协议，再schedule并解除外层保护。
- 边界：不得绕过上层NO_WAIT判断而直接用此API模拟非阻塞。

<a id="api-rtos_sched_unblock"></a>
#### `rtos_sched_unblock`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_unblock(rtos_tcb_t *tcb);
```

- 参数：tcb：确实BLOCKED/DELAYED的存活任务。
- 上下文：仅内核协议/合法异常路径，调用者已持有内核临界区；应用不可直接调用。无公共存活/上下文保护。
- 行为/阻塞：摘delay(若有)，置READY并入ready；若成为最高ready且运行可schedule。
- 返回/失败：void；NULL只有ASSERT，非法状态不全面拒绝。
- 寿命/所有权：对象等待结果与摘链由调用方先处理。
- 边界：重复unblock已READY会破坏链结构。

<a id="api-rtos_sched_remove_delayed"></a>
#### `rtos_sched_remove_delayed`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_remove_delayed(rtos_tcb_t *tcb);
```

- 参数：tcb：非NULL存活任务，调用者掌握链归属。
- 上下文：仅内核协议/合法异常路径，调用者已持有内核临界区；应用不可直接调用。无公共存活/上下文保护。
- 行为/阻塞：仅state=DELAYED时摘delay；不置READY、不请求调度。
- 返回/失败：void，NULL只有ASSERT。
- 寿命/所有权：供delete/suspend等继续处理生命周期。
- 边界：不能用unblock代替此步骤，否则可能发布即将释放TCB为next。

<a id="api-rtos_sched_tick"></a>
#### `rtos_sched_tick`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_tick(void);
```

- 参数：无参数；BSP每次真实RTOS tick恰好路由一次。
- 上下文：仅内核协议/合法异常路径，调用者已持有内核临界区；应用不可直接调用。无公共存活/上下文保护。
- 行为/阻塞：仅RUNNING递增32位tick、唤醒到期及选择最高ready/时间片，可能pend切换。
- 返回/失败：void；其他状态直接返回，无丢失tick补偿。
- 寿命/所有权：不要应用手工调用补tick；影响全部任务超时。
- 边界：USE_PREEMPTION=0仍处理到期；运行中的应用任务继续执行，空闲任务可被已就绪任务替换。该模式关闭Tick时间片。

<a id="api-rtos_sched_suspend"></a>
#### `rtos_sched_suspend`

类别：`application`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_suspend(void);
```

- 参数：无参数。
- 上下文：Thread，ISR空操作。
- 行为/阻塞：RUNNING转SUSPENDED/depth1并清next及合作模式待提交的主动让出许可；已挂起则加深。IRQ继续，RTOS tick及到期处理停止。
- 返回/失败：void；深度UINT32_MAX断言，关断言后不再增加；其他状态无操作。
- 寿命/所有权：每次合法挂起匹配resume；仅用于非阻塞工作，不保护ISR共享数据。
- 边界：不是所有带timeout调用必失败：已有资源的立即完成路径仍可成功；无暂停tick补偿。

<a id="api-rtos_sched_resume"></a>
#### `rtos_sched_resume`

类别：`application`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_resume(void);
```

- 参数：无参数。
- 上下文：Thread，ISR空操作。
- 行为/阻塞：嵌套depth>1仅减1，最外层RUNNING并schedule；其他状态无操作。
- 返回/失败：void，不报告多余resume。
- 寿命/所有权：业务发布应在最外层resume前完成，可能在返回前抢占。
- 边界：不补偿挂起期间墙钟时间。

<a id="api-rtos_sched_get_tick_count"></a>
#### `rtos_sched_get_tick_count`

类别：`application`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
rtos_tick_t rtos_sched_get_tick_count(void);
```

- 参数：无参数。
- 上下文：任意上下文只读。
- 行为/阻塞：直接读取volatile tick_count，无临界区或阻塞。
- 返回/失败：返回32位tick，模2^32回绕，调度挂起时停走。
- 寿命/所有权：值副本，不保证与其他字段同一快照。
- 边界：不是独立墙钟；回绕不是系统固定寿命。

**六个等待入口共用的截止时间**

`rtos_deadline_t` 约束的是阻塞时间。六个接受它的等待入口均限线程。已有资源可以立即取得，只有需要登记时才在临界区内重算剩余量。调度暂停、外层临界区等阻止实际阻塞时，状态型接口返回 `RTOS_ERR_SCHED`，事件返回零。禁止将剩余时间当成完成时间保证。与传入周期基准的 `rtos_task_delay_until` 和接受绝对 Tick 的 `rtos_timer_start_at` 区分使用。

<a id="api-rtos_deadline_after"></a>
#### `rtos_deadline_after`

[声明](../BitRTOS/Core/Inc/rtos_sched.h) · [实现](../BitRTOS/Core/Inc/rtos_sched.h)

```c
static inline rtos_deadline_t rtos_deadline_after(rtos_tick_t timeout)
```

把相对时长 `timeout` 变为可复制的等待预算。单位为内核 Tick，范围 0 到 `INT32_MAX`。零表示只尝试，`RTOS_WAIT_FOREVER` 明确表示永久等待。其他越界时长按零预算处理，调用者应事先验证输入。此规则与旧相对等待接口的越界行为不同。

在初始化后可由线程或合规 ISR 构造，不阻塞。按值返回 `rtos_deadline_t`，不登记定时器，也不申请存储。对同一次业务只构造一次，所有阶段传递同一值。

<a id="api-rtos_deadline_at"></a>
#### `rtos_deadline_at`

[声明](../BitRTOS/Core/Inc/rtos_sched.h) · [实现](../BitRTOS/Core/Inc/rtos_sched.h)

```c
static inline rtos_deadline_t rtos_deadline_at(rtos_tick_t tick)
```

把绝对时刻 `tick` 转换为 `rtos_deadline_t`。初始化后可由线程或合规 ISR 调用。采样一次当前 Tick。前向距离在 1 到 `INT32_MAX` 时建立有限预算，其余情况按已到期处理。传入的时刻必须在可区分的半圈内，远过去和远未来无法只凭 32 位判别。

`0` 和 `UINT32_MAX` 都表示普通时刻。需要永久等待时用 `rtos_deadline_after(RTOS_WAIT_FOREVER)`。

<a id="api-rtos_deadline_remaining"></a>
#### `rtos_deadline_remaining`

[声明](../BitRTOS/Core/Inc/rtos_sched.h) · [实现](../BitRTOS/Core/Inc/rtos_sched.h)

```c
static inline rtos_tick_t rtos_deadline_remaining(rtos_deadline_t deadline)
```

读取 `deadline` 的剩余 Tick，初始化后可在线程或合规 ISR 调用，不修改传入值。有限预算用无符号差值扣除从构造开始已经过去的 Tick，到期返回零，永久等待返回 `RTOS_WAIT_FOREVER`。在起点后满 2³² Tick 前丢弃有限预算。调度器停走时该时间基准也会停走。

结果是查询瞬间的快照。直接将 `deadline` 传给相应的 `*_until` 可以让内核在登记等待时再算一次，避免快照到阻塞之间的抢占延长等待。

<a id="api-rtos_sched_get_state"></a>
#### `rtos_sched_get_state`

类别：`application`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
rtos_sched_state_t rtos_sched_get_state(void);
```

- 参数：无参数。
- 上下文：任意上下文只读。
- 行为/阻塞：直接读volatile sched_state，不阻塞。
- 返回/失败：NOT_STARTED/RUNNING/SUSPENDED/STOPPED枚举，当前无正常stop API设置STOPPED。
- 寿命/所有权：瞬时观察，随后可变化。
- 边界：一次RUNNING读取不能替代实际阻塞登记时的受保护许可判断。

<a id="api-rtos_sched_context_switch"></a>
#### `rtos_sched_context_switch`

类别：`internal_export`。声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；实现：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

```c
void rtos_sched_context_switch(void);
```

- 参数：无参数；已经保存旧上下文且屏蔽内核IRQ。
- 上下文：仅内核协议/合法异常路径，调用者已持有内核临界区；应用不可直接调用。无公共存活/上下文保护。
- 行为/阻塞：调用内部commit更新current/next与task.state，清候选，可按配置记perf。合作模式若有已实际请求的主动让出许可，则提交前按最新就绪集合重选并消耗许可；非RUNNING会清候选与许可，保持当前现场。
- 返回/失败：void；不是完整CPU现场切换，不等于yield。
- 寿命/所有权：应用直接调用会使软件current与CPU真实栈不一致。
- 边界：移植层使用返回TCB的内部commit入口；本void兼容入口不得作为业务API。

### 移植层、内联保护与异常入口

<a id="api-rtos_port_critical_nesting_error"></a>
#### `rtos_port_critical_nesting_error`

类别：`internal_export`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_critical_nesting_error(uint32_t nesting);
```

- 参数：nesting：未配对exit的0，或enter溢出的UINT32_MAX。
- 上下文：仅由临界区内联错误路径调用。
- 行为/阻塞：ASSERT检查0<nesting<UINT32_MAX，非法值触发assert_fail。
- 返回/失败：void；关断言后仅忽略参数，原inline已保留/恢复相关状态。
- 寿命/所有权：不修复缺失配对；不能继续假定失败enter已增加深度。

<a id="api-rtos_port_enter_critical"></a>
#### `rtos_port_enter_critical`

类别：`inline_port`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

```c
static inline void rtos_port_enter_critical(void);
```

- 参数：无参数。
- 上下文：Thread或合法syscall IRQ；NMI/HardFault及违约高IRQ禁止。
- 行为/阻塞：Cortex-M 用短 PRIMASK 事务保护计数，保存 BASEPRI 或 PRIMASK。ESP 在本核屏蔽中断并保存最外层的 MIE 反值或 INTLEVEL。
- 返回/失败：void；溢出时恢复进入状态、不加深并报错；关断言不使误用有效。
- 寿命/所有权：必须配对exit，期间不得实际阻塞或等待被屏蔽IRQ；不转移资源。
- 边界：BASEPRI主体仍可被高IRQ抢占；saved_mask/深度是全局，不是每任务独立屏蔽状态。

<a id="api-rtos_port_exit_critical"></a>
#### `rtos_port_exit_critical`

类别：`inline_port`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

```c
static inline void rtos_port_exit_critical(void);
```

- 参数：无参数；已成功enter且按执行流配对。
- 上下文：与enter相同；不能替其他执行者退出。
- 行为/阻塞：深度归零后恢复最外层屏蔽。Cortex-M 用 ISB 同步异常，ESP 退出到可中断的线程时先处理切换请求。
- 返回/失败：void；0 深度不下溢，保留原屏蔽并报错；最外层退出可立即切换。
- 寿命/所有权：共享状态必须在exit前发布，退出后不得读可能已销毁对象来形成返回结果。
- 边界：恢复原值，不是一律BASEPRI=0；值0也不说明其他屏蔽条件消失。

<a id="api-rtos_port_enter_local_critical"></a>
#### `rtos_port_enter_local_critical`

```c
static inline uint32_t rtos_port_enter_local_critical(void);
```

- 内部同步叶子操作使用。调用上下文为任务或允许调用内核的 IRQ。
- BASEPRI 配置用 `BASEPRI_MAX` 保留调用方更严格的屏蔽，短 PRIMASK 事务只覆盖
  寄存器写入。PRIMASK 配置保存旧 PRIMASK 并屏蔽可配置异常。ESP 保存本次进入时的 MIE 反值或 INTLEVEL 并屏蔽本核中断。
- 返回值保存本次调用进入前的屏蔽状态。保护区内只做同步操作，禁止阻塞、
  调度或执行回调。全局临界区深度与保存槽保持原值。
- 由同一执行流持有返回值并按反序交给对应出口。

<a id="api-rtos_port_exit_local_critical"></a>
#### `rtos_port_exit_local_critical`

```c
static inline void rtos_port_exit_local_critical(uint32_t mask);
```

- `mask` 由同一次局部进入返回。出口按端口恢复该值，Cortex-M 还执行 ISB。
- 调用前发布受保护数据。外层屏蔽或嵌套仍由对应的进入和退出原语负责。

<a id="api-rtos_port_in_isr"></a>
#### `rtos_port_in_isr`

类别：`inline_port`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

```c
static inline rtos_bool_t rtos_port_in_isr(void);
```

- 参数：无参数。
- 上下文：Cortex-M 读取 IPSR，ESP 读取当前核的 IRQ 分派状态。
- 行为/阻塞：无状态修改、临界区或阻塞。
- 返回/失败：Cortex-M 在 IPSR 非零时为 TRUE。ESP 在中断分派器内为 TRUE，线程同步陷入不计作 IRQ。
- 寿命/所有权：无资源改变。
- 边界：Cortex-M 的 TRUE 包括 NMI、故障和 SVC。任何端口都要另外检查 API 的调用许可。

<a id="api-rtos_port_init_stack"></a>
#### `rtos_port_init_stack`

类别：`port_internal`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
rtos_stack_t *rtos_port_init_stack(rtos_stack_t *stack_top,
    uint32_t stack_size,
    rtos_task_func_t entry,
    void *arg);
```

- 参数：stack_top：有效栈的一过末端；stack_size：栈字数，当前未用于边界校验；entry：非NULL入口；arg：可NULL初始R0。
- 上下文：仅任务构造协议；应用用create/static。
- 行为/阻塞：Cortex-M 栈顶向下 8 字节对齐，兼容端口写 18 个字。ESP 栈顶向下 16 字节对齐，RV32 和 Xtensa 分别预置 32 和 112 个字。
- 返回/失败：返回初始帧低地址。调用前须验证栈地址、容量及入口函数。
- 寿命/所有权：栈覆盖任务全过程，留足对齐、FPU及调用链真实需求。
- 边界：18字初始帧不是完整栈预算；保存布局必须与汇编一致。

<a id="api-rtos_port_context_switch"></a>
#### `rtos_port_context_switch`

类别：`port_internal`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_context_switch(void);
```

- 参数：无参数；内核已发布一致next/current。
- 上下文：仅受保护的内核调度协议。
- 行为/阻塞：Cortex-M 写 ICSR.PENDSVSET。ESP 合并请求，在外层恢复中断时同步陷入或在 IRQ 结束时提交。
- 返回/失败：void；仅请求，实际切换等待异常/屏蔽条件允许。
- 寿命/所有权：涉及任务和栈保持有效至切换完成。
- 边界：不能以函数已返回推断目标任务已经运行。

<a id="api-rtos_port_start_first_task"></a>
#### `rtos_port_start_first_task`

类别：`port_internal`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_start_first_task(void) __attribute__((noreturn));
```

- 参数：无参数；current和初始栈/向量/优先级有效。
- 上下文：仅启动Thread。
- 行为/阻塞：Cortex-M 主线用 SVC 安装首个 PSP，基线端口在 PRIMASK 下跳入任务。ESP 从初始帧执行 `mret` 或 `rfe`。
- 返回/失败：声明noreturn，无配置错误返回。
- 寿命/所有权：进入首个任务，不恢复原启动调用流程。
- 边界：主线 SVC 须高于门槛。该入口不用于普通屏蔽恢复。

<a id="api-rtos_port_start_scheduler"></a>
#### `rtos_port_start_scheduler`

类别：`port_internal`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_start_scheduler(void);
```

- 参数：无参数。`SystemCoreClock / RTOS_CONFIG_TICK_RATE_HZ` 的整数商须在
  `[2, 0x01000000]` 范围内，对应 SysTick LOAD 的 `[1, 0x00FFFFFF]`。
- 上下文：仅受启动保护的Thread。
- 行为/阻塞：仅浮点入口使能 ASPEN/LSPEN、清临界区计数/保存槽、写SysTick LOAD/VAL/CTRL。
- 返回/失败：void。周期无效时端口配置保持原值，启用断言时触发断言。调度器通过
  内部可返回状态的入口传播错误，应用可检查 `rtos_start()` 的返回值。
- 寿命/所有权：不配BSP时钟树或异常优先级，不可运行中重调。
- 边界：选择与架构及浮点 ABI 匹配的单一入口，参照端口表核对 NVIC 位宽。

<a id="api-rtos_esp_irq_handler"></a>
#### `rtos_esp_irq_handler`

类别：`weak_hook`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。实现见 [ESP RV32](../BitRTOS/Port/GCC/ESP_RV32/port.c) 和 [ESP Xtensa](../BitRTOS/Port/GCC/ESP_XTENSA/port.c)。

```c
void rtos_esp_irq_handler(uint32_t line);
```

- 参数：`line` 为本核中断号，与外设源号、GPIO 编号及 NVIC 编码无关。
- 上下文：仅 ESP 端口在独立中断栈上调用，已屏蔽可屏蔽中断。只调用契约明确允许的 ISR 接口，传入零等待。
- 行为/阻塞：应用提供强定义，读取状态、确认外设中断并通知任务。多个源共用一条线时需检查全部源。禁止阻塞、开放嵌套或手工推进 Tick。
- 返回/失败：无返回值。默认实现记录中断号、调用断言钩子并停机。自定义实现应处理未知中断，避免反复触发。
- 寿命/所有权：配置路由并使能前先创建依赖对象，拆除前停源并确认无在途访问。中断唤醒的任务在分派结束后才可能接管 CPU。
- 边界：保留端口时基中断。Xtensa 只分派一级中断。向量、时钟和 BSP 责任见[端口表](../BitRTOS/Port/README.md#esp)。

<a id="api-rtos_port_sys_tick_handler"></a>
#### `rtos_port_sys_tick_handler`

类别：`exception_entry`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_sys_tick_handler(void);
```

- 参数：无参数。Cortex-M 的 BSP 从 SysTick 向量调用一次。ESP 由端口确认时基后调用。
- 上下文：Cortex-M 的低优先级 SysTick 或 ESP 端口的时基 IRQ。
- 行为/阻塞：RUNNING时enter→sched_tick→exit，其他状态空操作。
- 返回/失败：void，无漏tick补偿。
- 寿命/所有权：BSP可另维护HAL tick，不能重复推进RTOS tick。
- 边界：SysTick/PendSV最低优先级由BSP配置，不在此修正。

<a id="api-rtos_port_pend_sv_handler"></a>
#### `rtos_port_pend_sv_handler`

类别：`exception_entry`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_pend_sv_handler(void) __attribute__((naked));
```

- 参数：无参数；真实PendSV入口，current/PSP/栈有效。
- 上下文：仅最低优先级PendSV；禁止Thread普通调用。
- 行为/阻塞：naked汇编保存核心/条件FPU现场，保护提交current/next，恢复任务及临时屏蔽。
- 返回/失败：通过异常返回，不是普通C返回。
- 寿命/所有权：任一涉及TCB/栈须保持至实际切出完成。
- 边界：禁止套普通C包装后依赖旧r4-r11；向量分支核对最终反汇编。临时屏蔽槽不是跨任务携带任意BASEPRI。

<a id="api-rtos_port_svc_handler"></a>
#### `rtos_port_svc_handler`

类别：`exception_entry`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_svc_handler(void) __attribute__((naked));
```

- 参数：无参数；current是已构造首任务。
- 上下文：仅主线启动 SVC Handler 模式。基线保留入口将误调用转入故障。
- 行为/阻塞：naked恢复首个现场/PSP，清BASEPRI，以EXC_RETURN进入Thread。
- 返回/失败：异常返回进入首任务，不恢复原启动C调用栈。
- 寿命/所有权：首任务TCB/栈保持有效。
- 边界：禁止Thread直接调用或普通BX到EXC_RETURN；向量直接映射/无前后序跳转须核对反汇编。

<a id="api-rtos_port_disable_interrupts"></a>
#### `rtos_port_disable_interrupts`

类别：`port_lowlevel`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_disable_interrupts(void);
```

- 参数：无参数。
- 上下文：掌握全局屏蔽协议的低层/启动代码。
- 行为/阻塞：Cortex-M 置 PRIMASK，RV32 清 MIE，Xtensa 将 INTLEVEL 提到 15。临界区深度不变。
- 返回/失败：void，不返回旧状态。
- 寿命/所有权：调用方安排恢复，不能等待被屏蔽的IRQ/任务。
- 边界：不是嵌套保存/恢复接口。

<a id="api-rtos_port_enable_interrupts"></a>
#### `rtos_port_enable_interrupts`

类别：`port_lowlevel`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_enable_interrupts(void);
```

- 参数：无参数。
- 上下文：掌握全局屏蔽协议的低层/启动代码。
- 行为/阻塞：Cortex-M 清 PRIMASK，保留 BASEPRI。ESP 仅允许在临界区外的线程中恢复中断，可能提交待处理切换。
- 返回/失败：void，无条件开启PRIMASK，不恢复原值。
- 寿命/所有权：可能立即响应IRQ/切换，不能用于配对ENTER_CRITICAL。
- 边界：不能据“与disable配对”的注释推断保留进入前状态。

<a id="api-rtos_port_isr_priority"></a>
#### `rtos_port_isr_priority`

类别：`port_observation`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
uint32_t rtos_port_isr_priority(void);
```

- 参数：无参数。
- 上下文：任意上下文只读异常号与寄存器。
- 行为/阻塞：Cortex-M 读取 IPSR 和优先级寄存器。ESP 只读取 IRQ 分派标志。
- 返回/失败：Cortex-M 返回硬件编码，Thread、NMI、HardFault 返回 0。ESP 分派中返回 1，其他时候返回 0。
- 寿命/所有权：无资源变化，不阻塞。
- 边界：0不区分Thread、固定异常和逻辑IRQ0；结合IPSR解释。

<a id="api-rtos_port_get_interrupt_mask"></a>
#### `rtos_port_get_interrupt_mask`

类别：`port_observation`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
uint32_t rtos_port_get_interrupt_mask(void);
```

- 参数：无参数。
- 上下文：任意上下文只读寄存器。
- 行为/阻塞：Cortex-M 读 BASEPRI 或 PRIMASK。RV32 返回 MIE 的逻辑反值，Xtensa 返回 PS.INTLEVEL。
- 返回/失败：0 表示该端口的屏蔽域开放。API 许可还取决于上下文与功能契约。
- 寿命/所有权：无资源变化。
- 边界：判断IRQ进展还需PRIMASK、当前异常、NVIC等。

<a id="api-rtos_port_set_interrupt_mask"></a>
#### `rtos_port_set_interrupt_mask`

类别：`port_lowlevel`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
void rtos_port_set_interrupt_mask(uint32_t mask);
```

- 参数：`mask` 取同一端口保存的值。Cortex-M 使用 BASEPRI 或 PRIMASK，RV32 用 0/1，Xtensa 用 0 至 15。
- 上下文：掌握端口协议的低层代码。
- 行为/阻塞：Cortex-M 直接写所选寄存器并同步。ESP 在 IRQ 或临界区内保持屏蔽，线程恢复到 0 时可能先完成任务切换。
- 返回/失败：void，无参数校验，无旧值返回。
- 寿命/所有权：自行保存/恢复，不能破坏现有临界区。
- 边界：逻辑优先级5不等于编码0x50；不能据它使高IRQ获得内核调用许可。

<a id="api-rtos_port_get_critical_nesting"></a>
#### `rtos_port_get_critical_nesting`

类别：`port_observation`。声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；实现：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

```c
uint32_t rtos_port_get_critical_nesting(void);
```

- 参数：无参数。
- 上下文：只读全局32位volatile观察。
- 行为/阻塞：直接读rtos_port_crit_nest，无临界区或阻塞。
- 返回/失败：全局深度，不是每任务深度或完整屏蔽状态。
- 寿命/所有权：与其他字段分开读不是一致快照。
- 边界：0不说明应用没有独立设置BASEPRI/PRIMASK。

### 函数式宏

<a id="api-RTOS_ASSERT"></a>
#### `RTOS_ASSERT`

声明/实现：[rtos_config.h](../BitRTOS/Core/Inc/rtos_config.h)。

```text
RTOS_ASSERT(cond)
```

- 参数与展开：cond应无必要业务副作用；开启时求值一次，假时调用assert_fail；关闭时不求值也不调用。
- 上下文/失败：继承调用点上下文；覆盖钩子若返回，后续代码继续。不是always-on参数校验。
- 所有权：不取得业务存储所有权，保护范围和副作用由上述展开决定。

<a id="api-RTOS_ASSERT_ISR_STATE_OK"></a>
#### `RTOS_ASSERT_ISR_STATE_OK`

声明/实现：[rtos_config.h](../BitRTOS/Core/Inc/rtos_config.h)。

```text
RTOS_ASSERT_ISR_STATE_OK(in_isr)
```

- 参数与展开：in_isr传入已求值布尔状态；开启时检查非ISR或编码优先级达到门槛，关闭时不求值。
- 上下文/失败：无错误码，关闭断言不使高IRQ系统调用安全。
- 所有权：不取得业务存储所有权，保护范围和副作用由上述展开决定。

<a id="api-RTOS_ASSERT_ISR_OK"></a>
#### `RTOS_ASSERT_ISR_OK`

声明/实现：[rtos_config.h](../BitRTOS/Core/Inc/rtos_config.h)。

```text
RTOS_ASSERT_ISR_OK()
```

- 参数与展开：开启时读取端口 ISR 状态并委托 STATE_OK，关闭时不执行检查。
- 上下文/失败：API入口的调试检查，不授权NMI/HardFault。
- 所有权：不取得业务存储所有权，保护范围和副作用由上述展开决定。

<a id="api-RTOS_PORT_ENTER_CRITICAL"></a>
#### `RTOS_PORT_ENTER_CRITICAL`

声明/实现：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

```text
RTOS_PORT_ENTER_CRITICAL()
```

- 无参数。诊断关闭时调用 `rtos_port_enter_critical`，开启时由 `rtos_diag_lock` 包装。
- 上下文/失败：完整继承inline的上下文、配对、屏蔽和禁止实际阻塞契约。
- 所有权：不取得业务存储所有权，保护范围和副作用由上述展开决定。

<a id="api-RTOS_PORT_EXIT_CRITICAL"></a>
#### `RTOS_PORT_EXIT_CRITICAL`

声明/实现：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

```text
RTOS_PORT_EXIT_CRITICAL()
```

- 无参数。诊断关闭时调用 `rtos_port_exit_critical`，开启时由 `rtos_diag_unlock` 包装。
- 上下文/失败：完整继承inline契约；最外层退出可能立即切换任务。
- 所有权：不取得业务存储所有权，保护范围和副作用由上述展开决定。

<a id="api-RTOS_PORT_ENTER_LOCAL_CRITICAL"></a>
#### `RTOS_PORT_ENTER_LOCAL_CRITICAL`

```text
RTOS_PORT_ENTER_LOCAL_CRITICAL()
```

- 诊断关闭时调用 `rtos_port_enter_local_critical()`，开启时由 `rtos_diag_lock` 包装。继承同步叶子操作及调用上下文契约。

<a id="api-RTOS_PORT_EXIT_LOCAL_CRITICAL"></a>
#### `RTOS_PORT_EXIT_LOCAL_CRITICAL`

```text
RTOS_PORT_EXIT_LOCAL_CRITICAL(mask)
```

- 诊断关闭时调用 `rtos_port_exit_local_critical(mask)`，开启时由 `rtos_diag_unlock` 包装。用同次进入保存的 `mask` 恢复。

<a id="api-RTOS_PORT_IN_ISR"></a>
#### `RTOS_PORT_IN_ISR`

声明/实现：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

```text
RTOS_PORT_IN_ISR()
```

- 参数与展开：展开rtos_port_in_isr，无参数。
- 上下文/失败：Cortex-M 报告 IPSR 是否非零，ESP 报告是否在 IRQ 分派中。仍需核对接口许可。
- 所有权：不取得业务存储所有权，保护范围和副作用由上述展开决定。

<a id="api-RTOS_PORT_DISABLE_INTERRUPTS"></a>
#### `RTOS_PORT_DISABLE_INTERRUPTS`

声明/实现：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

```text
RTOS_PORT_DISABLE_INTERRUPTS()
```

- 参数与展开：展开rtos_port_disable_interrupts，无参数。
- 上下文/失败：直接置PRIMASK，不保存/返回旧值，也不跟踪嵌套。
- 所有权：不取得业务存储所有权，保护范围和副作用由上述展开决定。

<a id="api-RTOS_PORT_ENABLE_INTERRUPTS"></a>
#### `RTOS_PORT_ENABLE_INTERRUPTS`

声明/实现：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。

```text
RTOS_PORT_ENABLE_INTERRUPTS()
```

- 参数与展开：展开rtos_port_enable_interrupts，无参数。
- 上下文/失败：直接清PRIMASK，不恢复原值，不替代EXIT_CRITICAL。
- 所有权：不取得业务存储所有权，保护范围和副作用由上述展开决定。

### 公开可见的全局变量

<a id="api-SystemCoreClock"></a>
#### `SystemCoreClock`

```c
extern uint32_t SystemCoreClock;
```

声明见 [rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。定义由目标 BSP 提供，使用 CMSIS 时通常位于芯片的系统初始化单元。

BSP维护的内核时钟Hz；端口启动时读取。直接改变量不会自动重配时钟树或SysTick，应通过完整BSP流程更新。

<a id="api-rtos_port_crit_nest"></a>
#### `rtos_port_crit_nest`

```c
extern volatile uint32_t rtos_port_crit_nest;
```

声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；定义：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

全局临界区深度；仅端口更新，诊断只读，应用不得清零来“修复卡死”。不同于kernel.critical_nesting字段。

<a id="api-rtos_port_saved_mask"></a>
#### `rtos_port_saved_mask`

```c
extern volatile uint32_t rtos_port_saved_mask;
```

声明：[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)；定义：[port.c](../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)。

最外层enter保存的BASEPRI或PRIMASK；按嵌套协议解释，不是实时寄存器，也不是每任务保存槽。

<a id="api-rtos_kernel"></a>
#### `rtos_kernel`

```c
extern rtos_kernel_t rtos_kernel;
```

声明：[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)；定义：[rtos_sched.c](../BitRTOS/Core/Src/rtos_sched.c)。

唯一内核状态实例；应用只读诊断，volatile不保证跨字段一致快照，不授权改写链表或current/next。

### 公共类型、枚举与ABI

来源：[rtos_types.h](../BitRTOS/Core/Inc/rtos_types.h)、[rtos_task.h](../BitRTOS/Core/Inc/rtos_task.h)、
[rtos_sched.h](../BitRTOS/Core/Inc/rtos_sched.h)、[rtos_port.h](../BitRTOS/Core/Inc/rtos_port.h)。
公开结构布局用于ABI和调试，不授权应用直接改写内核字段。

| 类型/常量 | 实际约定 |
|---|---|
| `rtos_bool_t`、`RTOS_TRUE/FALSE` | uint8_t，标准真假1/0；不能用它接收负的状态码 |
| `rtos_prio_t` | uint32_t；合法任务优先级0..MAX_PRIORITIES-1，越小越高；不是NVIC编码值 |
| `rtos_tick_t`、`RTOS_NO_WAIT/WAIT_FOREVER` | uint32_t；0不等待、0xffffffff永久；底层sched_block对0不是yield |
| `rtos_stack_t` | uint32_t；栈参数为字数，字节数=stack_size*sizeof(rtos_stack_t) |
| `rtos_task_func_t` | `void (*)(void *arg)`；arg借用；入口应循环或明确自删，直接return走内部exit_handler |
| `rtos_timer_cb_t` | `void (*)(void *arg)`；回调在timer服务任务执行，非硬件IRQ；详见服务契约 |
| `rtos_hook_t` | `void (*)(void)`；类型自身不指定钩子实际上下文 |
| `rtos_status_t` | OK=0，PARAM=-1，NO_MEM=-2，TIMEOUT=-3，ISR=-4，ALREADY=-5，NULL=-6，OVERFLOW=-7，DELETED=-8，SCHED=-9，BUSY=-10。各 API 仅返回其实现子集 |
| `rtos_task_state_t` | READY=0、RUNNING=1、BLOCKED=2、SUSPENDED=3、DELAYED=4、DELETED=5、INITIALIZING=6。有限对象等待通常DELAYED，永久等待BLOCKED；只看state不能判断等待原因 |
| `rtos_notify_type_t` | NONE=0（当前notify不支持）、VALUE=1、BIT=2、INCREMENT=3 |
| `rtos_sched_state_t` | NOT_STARTED=0、RUNNING=1、SUSPENDED=2、STOPPED=3；当前没有正常stop API |
| `RTOS_PORT_STACK_ALIGN_MASK` | STACK_ALIGNMENT-1转换为rtos_stack_t，当前7，用于栈顶向下对齐 |
| `RTOS_PORT_EXC_RETURN_NO_FPU/WITH_FPU` | Armv6/7-M 的基本帧为 0xFFFFFFFD，Armv7E-M 浮点扩展帧为 0xFFFFFFED。Armv8-M 非安全基本帧和浮点扩展帧分别为 0xFFFFFFBC、0xFFFFFFAC |
| `RTOS_VERSION_MAJOR/MINOR/PATCH/STRING` | 1/0/0及"1.0.0"；版本字符串不唯一标识源码/配置 |

`rtos_tcb_t`是struct rtos_tcb的前向声明；sem/mutex/queue/event/timer也在types头前向声明，
各自完整布局位于对应头文件。TCB布局受配置影响，不可跨配置混用存储或手写固定汇编偏移。

| TCB字段组 | 所有者及可观察含义 |
|---|---|
| top_of_stack / stack_base / stack_size | 内核保存的sp、最低地址、栈字数；top_of_stack必须偏移0。运行中保存sp可能落后实时PSP |
| priority / base_priority / state / is_static / is_creating_task | 有效及基础优先级、状态、存储归属和创建者保护标志，应用只通过 API 操作 |
| pi_slot | 求解继承时临界区内使用的临时编号，应用不得写入或用于识别任务 |
| next_ready / prev_ready / next_all | 前两字段被 ready 环、delay 链或延期释放链复用；next_all 属于构造与存活地址登记桶 |
| wait_node / wake_tick / blocked_on / wait_result | 内部等待协议；通知用blocked_on==(void*)tcb哨兵。唤醒/切换存在中间窗口，不能仅凭单字段判错 |
| notify_value / notify_state | 值与内部IDLE/PENDING/RECEIVED状态；通过notify/wait消费，应用不直接改写 |
| name / task_id / switch_count | 名称截断到MAX_TASK_NAME_LEN-1字节；ID是uint32计数，当前无耗尽拒绝，极限会回绕；切换计数也会回绕 |
| stack_magic / perf_* | 按栈检查与热统计选项分别编译。热统计关闭时 TCB 省去运行计数和窗口基准，应用和内核须用相同配置全量重编 |

`rtos_wait_node_t` 嵌入 TCB。内核维护 `tcb`、`wait_obj`、`next/prev`、`list_head`、`queued_priority`、`kind`、`flags` 和 `timed_out`。队列只在阻塞调用期间借用 `payload.queue.buffer` 及长度 `size`，直传仍复制消息。事件在 `payload.event` 中保存 `mask` 和清位前或超时摘链前的 `snapshot`。截止时刻在 TCB 的 `wake_tick` 中。应用不得自行改写内部节点。

**构建兼容性**  等待节点布局影响任务控制块。切换内核版本或 `RTOS_CONFIG_SEM_WAIT_BITMAP` 后，须使用相同头文件与配置重新编译内核、应用和引用控制块的库。禁止混用旧版静态对象和新内核。

`rtos_kernel_t`中的ready_bitmap/ready_heads、delay_head、current_tcb/next_tcb、idle_tcb、
sched_state/tick_count、switch_count、suspend_depth及perf字段均归内核协议所有。current与next
在PendSV提交前可不同，不应根据一次采样强制写成相等。kernel.critical_nesting字段不等同于
实际port维护的rtos_port_crit_nest。volatile不保证多个字段来自同一原子采样。

### 配置的实际作用与一致性

配置源：[rtos_config.h](../BitRTOS/Core/Inc/rtos_config.h)。除ASSERT_ENABLED、USE_BASEPRI等
显式#ifndef项外，多数宏直接#define，命令行-D不能可靠覆盖。应在明确配置副本中统一设置并
记录全部翻译单元的配置；涉及对象布局的改动必须完整重编译。下表默认值以 F446 演示为准。

| 配置（省略RTOS_CONFIG_前缀） | 默认值及实现边界 |
|---|---|
| PROFILE / NVIC_PRIO_BITS | 基线 SMALL / 2，M3 和 M33 为 CONTROL / 4，M4 和 M7 为 DEMO / 4。实际优先级位数由器件决定，全工程统一覆盖。 |
| TICK_RATE_HZ | 1000；不是通用ms单位；BSP须验证时钟除法及SysTick重载范围 |
| MAX_PRIORITIES | 32；单32位位图，配置必须适合1..32，不提供扩成>32的实现 |
| USE_TIME_SLICING | 1；抢占模式下控制Tick同级轮转；显式yield独立执行 |
| USE_PREEMPTION | 1；0为合作模式，运行中的应用任务主动让出或阻塞才切换，idle仍可被唤醒任务替换 |
| MINIMAL_STACK_SIZE | Cortex-M 默认建议 128 字，创建下限 96 字，开启 MPU 栈保护时为 112 字。RV32 和 Xtensa 的创建下限分别为 128 和 256 字 |
| IDLE_TASK_STACK_SIZE | 128字；idle静态栈，须满足真实调用需求 |
| USE_IDLE_HOOK / USE_DELETE_HOOK | 1/0；控制调用点，不删除可覆盖弱符号本身 |
| MAX_TASK_NAME_LEN | 16含NUL；默认最多15字节名称，不是Unicode字符数量 |
| USE_STATIC_ALLOCATION / MAX_TASKS | 1 / 16。静态创建始终可用，MAX_TASKS 影响性能登记容量，不限制实际任务数 |
| USE_HEAP | 1。关闭时移除通用堆接口、堆静态数组和启动初始化 |
| USE_DYNAMIC_TASKS | 默认跟随 USE_HEAP。可单独设为 0。显式开启要求 USE_HEAP=1 |
| HEAP_SIZE | 默认 32768 字节，SMALL 为 2048 字节。无堆时只能为 0 或省略 |
| TASK_REGISTRY_BUCKETS | 默认 16。必须为正的 2 的幂，允许为 1 |
| TIMER_QUEUE_LENGTH | 默认 16。服务命令和屏障共享至少 1 个槽位 |
| SEM_WAIT_BITMAP | 1。仅接受 0 或 1。关闭时不保留 `rtos_sem_t.wait_bitmap`，唤醒仍按有序链首交付 |
| MAX_SEMAPHORES / MAX_MUTEXES / MAX_QUEUES / MAX_EVENT_GROUPS | 各8；不是用户存储init接口的统一容量保证，实际限制须按各IPC实现核对；USB有独立OSAL容量 |
| USE_TIMERS | 默认 1，SMALL 为 0。控制 `rtos_init()` 是否建立定时器服务，关闭后仍可显式初始化 |
| TIMER_TASK_STACK_SIZE / TIMER_TASK_PRIORITY | 256字/30；回调在服务任务执行，长耗时会影响其他软件定时器 |
| GENERATE_RUN_TIME_STATS | 1，控制内核 Idle 计数。任务运行时间使用独立的热路径统计配置 |
| CHECK_FOR_STACK_OVERFLOW | 2；0关闭，1巡检TCB魔数及保存SP下界，2同时检查实际栈首字 |
| ASSERT_ENABLED | 1；0使条件不求值，优先级违约不再由此捕获，调用限制仍有效 |
| USE_PERF_MONITOR / PERF_USE_DWT | F446 默认 1/1。M3、Armv8-M 与基线默认 DWT 为 0，基线禁止启用 DWT |
| PERF_TASK_REGISTRY_SIZE / PERF_POOL_REGISTRY_SIZE | MAX_TASKS+2=18 / 8；观察登记容量，不是任务构造统一上限 |
| PERF_STACK_WATERMARK | 1；创建时未用栈水印，历史观测不是最大栈严格证明 |
| PERF_HOTPATH_STATS | 0；控制pend/commit的统计钩子；相关时长/CPU/延迟为0先检查配置 |
| USE_USB / USB_DEVICE_MODE / USB_HOST_MODE | 1/1/0；具体函数/关闭存根见USB契约 |
| USB_OSAL_SEM_COUNT / USB_OSAL_MUTEX_COUNT / USB_OSAL_MQ_COUNT / USB_OSAL_THREAD_COUNT / USB_OSAL_TIMER_COUNT | 8/8/4/4/8；USB封装对象池，非应用IPC全局上限 |
| USB_THREAD_STACK_SIZE / USB_THREAD_PRIORITY / USB_MQ_DEPTH | 512字 / 16 / 16条；USB默认线程/队列属性，priority仍是任务逻辑值 |
| USB_ISR_TABLE_SIZE | 2；USB映射表容量，非NVIC总IRQ数 |
| USB_USE_MSC / USB_USE_HID | 1/1；F446复合设备集成，编译存在不证明物理主机互操作 |
| USB_MSC_RAM_DISK_SIZE / USB_MSC_READONLY | 32768字节 / 0；RAM盘及写保护，不跨复位持久化 |
| USB_HEAP_SIZE | 8192字节配置；实际分档布局和分配限制见USB契约，不推断等于通用heap可用字节，也不与libc malloc/rtos_heap混用 |
| STACK_ALIGNMENT | 8字节；port向下对齐栈顶，调用者保证有效容量与对齐 |
| USE_BASEPRI / MAX_SYSCALL_INTERRUPT_PRIORITY | 主线默认使用 BASEPRI，基线只使用 PRIMASK。系统调用阈值默认按 NVIC 位宽取 0x40（2、3 位）或 0x50（4 至 8 位） |

### 当前实现的核对重点

- 静态栈对齐守卫、USE_STATIC_ALLOCATION等存在实现边界，应用应使用上面的逐项契约。
- 需要登记等待时，block_permitted同时要求调度运行、API占有最外层临界区和调用前的中断屏蔽允许PendSV。已有资源可走立即成功路径。调用方仍应在等待前主动退出临界区。
- ID及多项统计不饱和、会回绕；裸TCB地址不提供跨同址重建的代次句柄。
- 某翻译单元独立改配置会造成ABI不一致；核对全部编译输入，而非只看当前头。
- 本节为静态源码契约核对，不宣称新增实板覆盖；示例编译结果由AI总入口记录。

<a id="contracts-ipc-memory"></a>
## IPC 与内存契约

本节涵盖 IPC 对象、通用堆、固定块池及其等待与生命周期约束。
按 `api-函数名` 锚点检索各项契约。涉及位宽与优先级编码时以 32 位 Cortex-M4F 为例。
通用约定见 [开发指南中的调用约定](README.md#确认调用上下文和数据归属)。

### 公共调用约定

- **生存期和同步**：控制块自然对齐、可访问，缓存实际容量充足，覆盖全部并发使用期；控制块与缓存不互相覆盖。IPC初始化标志不是地址有效性注册表，函数可能在进入临界区前读取它；不能用API探测已释放对象。应用不直接改等待链、计数或owner。
- **ISR**：“合法ISR”指系统调用级中断。F446默认逻辑优先级5–15，编码门槛0x50；0–4及NMI/HardFault不属于允许范围。ISR优先级断言只在RTOS_CONFIG_ASSERT_ENABLED开启时检查；关闭断言不放宽契约，也不保证违约时返回错误。mutex take/give另有独立ISR拒绝，其他接口不能类推。
- **阻塞与tick**。timeout单位为tick，0为RTOS_NO_WAIT，1..0x7FFFFFFF为有限等待，0xFFFFFFFF为RTOS_WAIT_FOREVER。调度器也把0x80000000..0xFFFFFFFE作为永久阻塞处理。登记等待要求已有当前任务、调度器处于RTOS_SCHED_RUNNING，且退出API自身的临界区后PendSV能够响应。调用者持有外层临界区或中断屏蔽时，状态型API返回RTOS_ERR_SCHED，事件组返回0。已有资源可立即完成。
- **初始化/销毁**：init允许未初始化存储，不代表deinit能接受垃圾字节。sem/queue/event通过任务登记状态阻止仍有等待者时重建；无等待者时允许重置，可能丢弃原状态。deinit不证明所有已开始调用和裸指针都已停止；先停止新访问并协调旧用户退出，才可释放或复用存储。
- **观察查询**：无锁getter不预留资源，不验证初始化。任务/合法ISR中的返回值只是观察；额外上下文与并发释放安全不由getter保证。不能由“无锁”推导NMI/高优先级ISR可任意访问正在变化或销毁的对象。
- **失败边界**：普通拒绝在合法对象状态下不转移资源归属；对象损坏、越界/重叠缓冲或并发释放等违约输入不具有必然报错或事务回滚保证。任务自身被删除后不会返回原阻塞调用。
- **完成与取消的先后**：队列直传、信号量授予和事件快照在唤醒时已经完成。随后deinit或挂起会取消仍登记的等待，已完成的操作保留原结果。互斥锁的授权与对象寿命相连，deinit还会撤回已交接但尚未由take确认的所有权。
- **配置**：这些 IPC 函数直接操作调用方提供的对象，不依赖通用堆。RTOS_CONFIG_MAX_SEMAPHORES/RTOS_CONFIG_MAX_QUEUES/RTOS_CONFIG_MAX_EVENT_GROUPS不是相应自备控制块init中的强制总量限制；RTOS_CONFIG_MAX_MUTEXES实际限制登记表。动态任务创建受 RTOS_CONFIG_USE_HEAP 和 RTOS_CONFIG_USE_DYNAMIC_TASKS 配置约束，静态任务由调用者提供 TCB 与栈。

### 数据结构及事件模式

`rtos_sem_t` 保存令牌计数、上限、有序等待链及可选观测位图；`rtos_mutex_t` 保存 owner、递归计数和等待链；
`rtos_queue_t`保存用户缓存、固定item_size、capacity、环形索引及两条等待链；
`rtos_event_t`保存事件位和等待链。`rtos_mempool_t`保存块范围、块长、空闲链、计数和可选占用位图指针。
这些字段可供受控调试解释，不是应用可自由写入的扩展协议。

| 宏/类型 | 当前含义 |
|---|---|
| `rtos_event_bits_t` | uint32_t；公开说明保留高8位，应用使用低24位；实现并未屏蔽/拒绝高8位，不能宣称已执行24位验证 |
| `RTOS_EVENT_WAIT_ANY` | 0，任一等待位已置位即满足 |
| `RTOS_EVENT_WAIT_ALL` | 1，全部等待位已置位才满足 |
| `RTOS_EVENT_CLEAR_ON_EXIT` | 1U<<24，属于mode参数；满足时清除整个等待掩码，返回清位前快照；不是所有返回路径都清位 |

mode只接受bit0和bit24。事件数据与mode是不同字段，不把RTOS_EVENT_CLEAR_ON_EXIT的模式位当作业务事件位。

### 信号量

来源：[rtos_sem.h](../BitRTOS/Core/Inc/rtos_sem.h)、[rtos_sem.c](../BitRTOS/IPC/rtos_sem.c)。

<a id="api-rtos_sem_init"></a>

#### rtos_sem_init

```c
rtos_status_t rtos_sem_init(rtos_sem_t *sem, uint32_t init_cnt, uint32_t max_cnt);
```

- **参数**：sem为可写自然对齐控制块，首次允许未初始化内容；init_cnt为初始令牌数；max_cnt>0且init_cnt<=max_cnt。
- **上下文/阻塞**：启动、任务或合法ISR；不阻塞，有ISR优先级断言。
- **返回**：RTOS_OK；NULL、零上限或初值超限为RTOS_ERR_PARAM；有登记等待者为RTOS_ERR_ALREADY。
- **状态/失败**：成功清零对象、建立计数与可选位图；无等待者时重init会重置现有计数，非保持状态的幂等操作。拒绝路径不改对象。
- **寿命/配置**：不分配堆，RTOS_CONFIG_MAX_SEMAPHORES不在此处限制数量。重建前排除旧调用者，不会撤销旧指针。

<a id="api-rtos_sem_take"></a>

#### rtos_sem_take

```c
rtos_status_t rtos_sem_take(rtos_sem_t *sem, rtos_tick_t timeout);
```

- **参数**：sem已初始化且有效；timeout为tick，遵守本节公共取值范围。
- **上下文/阻塞**：任务；启动仅立即路径；合法ISR必须RTOS_NO_WAIT。无令牌且非零timeout时可能阻塞，不得持外层临界区。
- **返回**：RTOS_OK；NULL为RTOS_ERR_NULL；未初始化为RTOS_ERR_PARAM；ISR非零timeout为RTOS_ERR_ISR；RTOS_NO_WAIT无令牌/实际超时为RTOS_ERR_TIMEOUT；需阻塞但条件不允许为RTOS_ERR_SCHED；deinit或任务挂起中止等待为RTOS_ERR_DELETED。
- **状态/所有权**：count>0时减一；等待时登记TCB节点。give直接授予等待者，此后take成功不再额外减count。优先级小者先，同优先级依等待次序。
- **寿命/限制**：正常阻塞返回只读取TCB结果，不再访问已脱离的sem。没有令牌拥有者记录，删除任务不会自动补回它已经取得的令牌。

<a id="api-rtos_sem_take_until"></a>
#### `rtos_sem_take_until`

[声明](../BitRTOS/Core/Inc/rtos_sem.h) · [实现](../BitRTOS/IPC/rtos_sem.c)

```c
rtos_status_t rtos_sem_take_until(rtos_sem_t *sem, rtos_deadline_t deadline);
```

仅限线程。先尝试从已初始化的 `sem` 扣除一个令牌，资源不足时才按 `deadline` 计算剩余等待。无预算且无令牌返回 `RTOS_ERR_TIMEOUT`。阻塞中被关闭或挂起返回 `RTOS_ERR_DELETED`。空指针、初始化状态、调度限制与[相对等待](#api-rtos_sem_take)相同。ISR 即使传零预算也返回 `RTOS_ERR_ISR`。

<a id="api-rtos_sem_give"></a>

#### rtos_sem_give

```c
rtos_status_t rtos_sem_give(rtos_sem_t *sem);
```

- **参数**：sem为已初始化有效对象。
- **上下文/阻塞**：启动、任务或合法ISR；不等待，有优先级断言；可能唤醒任务并请求切换。
- **返回**：RTOS_OK；NULL为RTOS_ERR_NULL；未初始化为RTOS_ERR_PARAM；无等待者且count>=max_count为RTOS_ERR_OVERFLOW。
- **状态/失败**：有等待者时授予最高优先级等待者，count不增；无等待者时count加一。溢出保持count。
- **限制**：不验证give者曾take，不提供互斥所有权或继承。按有序链首交付，启用观测时查看原后继的优先级即可决定是否清除位图中的对应位。

<a id="api-rtos_sem_get_count"></a>

#### rtos_sem_get_count

```c
uint32_t rtos_sem_get_count(const rtos_sem_t *sem);
```

- **参数**：sem为NULL或仍有效的控制块地址。
- **上下文/阻塞**：无锁、无ISR检查、不阻塞；按公共观察查询约定使用。
- **返回**：NULL为0，否则读取count；不检查初始化，deinit后可能仍返回旧计数。
- **状态/限制**：不改对象、不预留令牌。0不能区分NULL与无令牌；count>0不能代替take或证明对象可释放。

<a id="api-rtos_sem_deinit"></a>

#### rtos_sem_deinit

```c
rtos_status_t rtos_sem_deinit(rtos_sem_t *sem);
```

- **参数**：sem曾成功init、等待链仍完整且存储有效；不能销毁未初始化垃圾字节。
- **上下文/阻塞**：启动、任务或合法ISR；有优先级断言，不等待，可唤醒全部等待者。
- **返回**：NULL为RTOS_ERR_NULL；满足前置条件返回RTOS_OK，没有单独未初始化/重复销毁错误码。
- **状态**：以RTOS_ERR_DELETED唤醒等待者，清可选 wait_bitmap 与初始化标志；保留count/max_count，不释放控制块。
- **寿命/限制**：先停止新用户并协调旧调用退出。重复销毁仅能用于第一次销毁后尚未释放/重用、等待链仍完整的对象，不是任意地址有效性检测。

### 互斥锁

来源：[rtos_mutex.h](../BitRTOS/Core/Inc/rtos_mutex.h)、[rtos_mutex.c](../BitRTOS/IPC/rtos_mutex.c)。

<a id="api-rtos_mutex_init"></a>

#### rtos_mutex_init

```c
rtos_status_t rtos_mutex_init(rtos_mutex_t *mutex);
```

- **参数**：mutex为可写自然对齐控制块，首次允许未初始化内容。
- **上下文/阻塞**：启动、任务或合法ISR；不等待，有优先级断言。
- **返回**：NULL为RTOS_ERR_NULL；同地址已登记且仍有owner/等待者/非零递归数为RTOS_ERR_ALREADY；登记表满为RTOS_ERR_NO_MEM；成功RTOS_OK。
- **状态/失败**：首次清零、设置初始化标志并登记。同地址已登记且空闲时直接RTOS_OK，不再次清零或占新登记槽；拒绝保持对象。
- **寿命/配置**：RTOS_CONFIG_MAX_MUTEXES 须小于 255，实际限制活跃登记数，deinit释放名额。应用不改owner/等待链；对象保持有效至协调注销结束。

<a id="api-rtos_mutex_take"></a>

#### rtos_mutex_take

```c
rtos_status_t rtos_mutex_take(rtos_mutex_t *mutex, rtos_tick_t timeout);
```

- **参数**：mutex已初始化且有效；timeout为tick。
- 仅有当前 TCB 的任务可取锁。已初始化对象在 ISR 中返回 `RTOS_ERR_ISR`，即使零等待也如此。启动阶段无当前任务时返回 `RTOS_ERR_SCHED`，不写 owner 和递归计数。竞争且非零等待时可阻塞。
- **返回**：RTOS_OK；NULL为RTOS_ERR_NULL；未初始化为RTOS_ERR_PARAM；ISR为RTOS_ERR_ISR；递归数UINT32_MAX时再次take为RTOS_ERR_OVERFLOW；他人持锁且RTOS_NO_WAIT/超时为RTOS_ERR_TIMEOUT；需阻塞但条件不允许为RTOS_ERR_SCHED；销毁撤销等待或未确认交接、挂起中止仍登记的等待时为RTOS_ERR_DELETED。
- **状态/失败**：空闲时owner设当前任务、递归数1；自身持有时递归数加一。允许阻塞的竞争者先登记等待关系，只有捐赠强于持锁者当前有效等级时才传播提升。give在唤醒的任务可运行前保留owner，阻塞的take恢复后在内核临界区确认交接。成功确认后任务可以访问受保护资源。溢出保持原所有权/计数。
- **限制**：继承不解除锁顺序死锁。删除持有任务可触发锁转交，但不保证被保护业务数据已经恢复一致；需业务设计恢复协议。

<a id="api-rtos_mutex_take_until"></a>
#### `rtos_mutex_take_until`

[声明](../BitRTOS/Core/Inc/rtos_mutex.h) · [实现](../BitRTOS/IPC/rtos_mutex.c)

```c
rtos_status_t rtos_mutex_take_until(rtos_mutex_t *mutex, rtos_deadline_t deadline);
```

仅限有当前任务的线程。先尝试获得已初始化的 `mutex` 或递归加锁。若被他人占用且 `deadline` 已到期，返回 `RTOS_ERR_TIMEOUT`，不会登记捐赠。实际等待时使用剩余 Tick。递归溢出、交接、关闭、调度限制与[取锁](#api-rtos_mutex_take)一致。只有 `RTOS_OK` 增加持锁层数。

<a id="api-rtos_mutex_give"></a>

#### rtos_mutex_give

```c
rtos_status_t rtos_mutex_give(rtos_mutex_t *mutex);
```

- **参数**：mutex已初始化，当前任务是owner且递归数>0。
- **上下文/阻塞**：仅实际任务；任何ISR运行时返回RTOS_ERR_ISR，不等待。
- 成功返回 `RTOS_OK`。NULL、未初始化对象分别返回 `RTOS_ERR_NULL`、`RTOS_ERR_PARAM`。对已初始化对象，ISR 返回 `RTOS_ERR_ISR`，无当前任务返回 `RTOS_ERR_SCHED`，非 owner 或递归数为零返回 `RTOS_ERR_PARAM`。
- **状态/失败**：递归数减一；大于0继续持锁。归零且无等待者时直接清除owner和交接标记，保持其他锁带来的继承。归零且有等待者时，在同一临界区转交owner、设递归数1、标记交接待确认，并重算继承及调度候选。普通拒绝不改变锁。
- **限制**：最后一次give可使高优先级任务先运行；调用方不能把give之后的数据访问仍当作受该锁保护。

<a id="api-rtos_mutex_deinit"></a>

#### rtos_mutex_deinit

```c
rtos_status_t rtos_mutex_deinit(rtos_mutex_t *mutex);
```

- **参数**：mutex曾成功init，结构完整、存储有效；销毁前协调持有者及其他用户。
- **上下文/阻塞**：启动、任务或合法ISR；使用ISR优先级断言，与take/give的运行时ISR拒绝不同；不等待。
- **返回**：NULL为RTOS_ERR_NULL，其余满足前置条件时RTOS_OK；不要求调用者为owner，无独立重复销毁错误码。
- **状态**：清owner，以RTOS_ERR_DELETED唤醒所有仍登记的等待者。若交接尚待确认，已就绪或被挂起的新owner也以RTOS_ERR_DELETED结束原take。同址重建后，已取消的take从原任务控制块读取结果。销毁清初始化标志和交接标志、移除登记槽并重算旧owner优先级，保留recursion_count和调用者提供的存储。
- **寿命/限制**：应用仍需协调已经取得锁的持有者及所有对象用户，等他们停止访问后再销毁、重建或释放对象存储。传入对象须有有效的结构和生命周期。

### 消息队列

来源：[rtos_queue.h](../BitRTOS/Core/Inc/rtos_queue.h)、[rtos_queue.c](../BitRTOS/IPC/rtos_queue.c)。

<a id="api-rtos_queue_init"></a>

#### rtos_queue_init

```c
rtos_status_t rtos_queue_init(rtos_queue_t *queue, void *storage, uint32_t item_size, uint32_t capacity);
```

- **参数**：queue为可写控制块，首次可未初始化；storage为独立可读写缓存，至少item_size*capacity字节。item_size>0，单位字节；capacity>0，单位条，乘积<=UINT32_MAX。
- **上下文/阻塞**：启动、任务或合法ISR；有优先级断言，不阻塞。
- **返回**：NULL、零大小/容量、乘积溢出、存储地址回绕或存储区与控制块重叠为RTOS_ERR_PARAM；存在登记发送/接收等待者为RTOS_ERR_ALREADY；成功RTOS_OK。
- **状态/失败**：成功清零控制块、绑定缓存、count/head/tail归零。不清零storage。无等待者时重建会丢弃原排队内容，不逐条处理其中业务资源；拒绝不改对象。
- **寿命/配置**：接口无实际容量参数，不能验证虚报范围；控制块与storage允许相邻。RTOS_CONFIG_MAX_QUEUES不在此处限制自备队列数，无通用旧句柄代次校验。

<a id="api-rtos_queue_send"></a>

#### rtos_queue_send

```c
rtos_status_t rtos_queue_send(rtos_queue_t *queue, const void *item, rtos_tick_t timeout, rtos_bool_t to_front);
```

- **参数**：queue已初始化且缓存有效；item至少有item_size可读字节，整个调用返回前有效、内容稳定，不与控制块、队列缓存或接收目标重叠；timeout为tick；to_front使用RTOS_FALSE尾插、RTOS_TRUE头插，不覆盖旧消息。
- **上下文/阻塞**：任务；启动仅立即路径；合法ISR必须RTOS_NO_WAIT。高优先级ISR仍禁止，关断言不保证拒绝。满且非零等待时可能阻塞。
- **返回**：RTOS_OK；NULL queue/item为RTOS_ERR_NULL；未初始化或检测到错误等待缓冲为RTOS_ERR_PARAM；ISR非零timeout为RTOS_ERR_ISR；RTOS_NO_WAIT且满/实际超时为RTOS_ERR_TIMEOUT；需阻塞但不允许为RTOS_ERR_SCHED；销毁/挂起中止等待为RTOS_ERR_DELETED。
- **状态/所有权**：有接收等待者时直接复制到其缓冲并唤醒，否则复制进环形缓存。阻塞时保存item指针，接收者可能代为复制入队。RTOS_OK表示已接纳，业务完成由应用另行确认。
- **限制**：按固定字节数复制。直传执行一次复制，单字节通过字符读写完成，其余宽度使用 `memcpy`。指针消息只复制指针值，业务内存寿命由应用管理。防御性重试沿用第一次登记时确定的预算。

<a id="api-rtos_queue_recv"></a>

#### rtos_queue_recv

```c
rtos_status_t rtos_queue_recv(rtos_queue_t *queue, void *item, rtos_tick_t timeout);
```

- **参数**：queue已初始化、缓存有效；item至少有item_size可写字节，直到返回均有效且不被并发访问，不与控制块/队列缓存或发送源重叠；timeout为tick。
- **上下文/阻塞**：任务；启动仅立即路径；合法ISR必须RTOS_NO_WAIT。空且非零等待时可阻塞，不能持有外层临界区。
- **返回**：RTOS_OK；NULL为RTOS_ERR_NULL；未初始化或等待缓冲不匹配为RTOS_ERR_PARAM；ISR非零timeout为RTOS_ERR_ISR；RTOS_NO_WAIT且空/超时为RTOS_ERR_TIMEOUT；不允许阻塞为RTOS_ERR_SCHED；销毁/挂起中止等待为RTOS_ERR_DELETED。
- **状态/输出**：有数据时复制出一条，必要时代阻塞发送者填补空位并保留其头插意图。等待时保存输出指针，发送者可直写后唤醒。正常RTOS_ERR_TIMEOUT/RTOS_ERR_DELETED路径不写业务输出。
- **限制**：仅在RTOS_OK时将输出当作新消息；错误时不能消费旧哨兵值。损坏对象不提供事务回滚保证。防御性重试只等待首次预算中的剩余部分。

<a id="api-rtos_queue_send_until"></a>
#### `rtos_queue_send_until`

[声明](../BitRTOS/Core/Inc/rtos_queue.h) · [实现](../BitRTOS/IPC/rtos_queue.c)

```c
rtos_status_t rtos_queue_send_until(rtos_queue_t *queue, const void *item, rtos_deadline_t deadline, rtos_bool_t to_front);
```

仅限线程。`queue` 已初始化，`item` 覆盖完整消息且在返回前保持可读、稳定。`to_front` 为真时优先入队首。直传与有空槽的路径可立即成功。队满时按 `deadline` 的剩余预算登记或返回 `RTOS_ERR_TIMEOUT`。阻塞发送者可由接收者代办复制。失败码、存储寿命及指针消息归属同[队列发送](#api-rtos_queue_send)。ISR 请使用相对接口并传零等待。

<a id="api-rtos_queue_recv_until"></a>
#### `rtos_queue_recv_until`

[声明](../BitRTOS/Core/Inc/rtos_queue.h) · [实现](../BitRTOS/IPC/rtos_queue.c)

```c
rtos_status_t rtos_queue_recv_until(rtos_queue_t *queue, void *item, rtos_deadline_t deadline);
```

仅限线程。`queue` 已初始化，`item` 指向接收完整消息所需的独占可写区域。优先接收已排队消息。队空时按 `deadline` 的剩余预算登记或返回 `RTOS_ERR_TIMEOUT`。正常超时与取消不改写业务输出。缓冲区不可与发送源、队列缓存或控制块重叠，其他规则见[队列接收](#api-rtos_queue_recv)。

<a id="api-rtos_queue_get_count"></a>

#### rtos_queue_get_count

```c
uint32_t rtos_queue_get_count(const rtos_queue_t *queue);
```

- **参数**：queue为NULL或仍有效的控制块。
- **上下文/阻塞**：无锁、无ISR/初始化检查，不阻塞，按公共观察约定使用。
- **返回/状态**：NULL为0，否则返回count，包括deinit后保留的旧count。不修改或预留消息。
- **限制**：不能用count>0替代recv返回值，查询后队列可以立即改变；不能证明对象有效或可释放。

<a id="api-rtos_queue_get_free"></a>

#### rtos_queue_get_free

```c
uint32_t rtos_queue_get_free(const rtos_queue_t *queue);
```

- **参数**：queue为NULL或仍有效的控制块。
- **上下文/阻塞**：无锁、无ISR/初始化检查，不阻塞，按公共观察约定使用。
- **返回/状态**：NULL为0；capacity>count时为capacity-count，否则0。不预留空位；实现可能多次读取count。
- **限制**：返回空位不保证后续send成功，与另一次get_count不是同一原子快照。deinit旧字段仍可被读出。

<a id="api-rtos_queue_deinit"></a>

#### rtos_queue_deinit

```c
rtos_status_t rtos_queue_deinit(rtos_queue_t *queue);
```

- **参数**：queue曾成功初始化，等待链仍完整，存储有效。
- **上下文/阻塞**：启动、任务或合法ISR；有优先级断言，不等待，可唤醒全部等待者。
- **返回**：NULL为RTOS_ERR_NULL；满足前置条件返回RTOS_OK，无独立重复销毁错误码。
- **状态**：以RTOS_ERR_DELETED唤醒发送/接收等待者，清初始化标志；保留storage、count及索引，不释放或清零缓存，不释放指针消息所指资源。
- **寿命/限制**：先协调停止新访问及旧调用，再销毁和清理业务资源。旧裸指针在同址重建后没有通用代次识别，不能把deinit当垃圾对象检测。

### 事件组

来源：[rtos_event.h](../BitRTOS/Core/Inc/rtos_event.h)、[rtos_event.c](../BitRTOS/IPC/rtos_event.c)。

<a id="api-rtos_event_init"></a>

#### rtos_event_init

```c
rtos_status_t rtos_event_init(rtos_event_t *event);
```

- **参数**：event为可写自然对齐控制块，首次可未初始化。
- **上下文/阻塞**：启动、任务或合法ISR；有优先级断言，不等待。
- **返回**：NULL为RTOS_ERR_NULL；有登记等待者为RTOS_ERR_ALREADY；成功RTOS_OK。
- **状态/失败**：成功清零对象和所有事件位；无等待者时重建会丢弃旧状态，拒绝保持对象。
- **寿命/配置**：RTOS_CONFIG_MAX_EVENT_GROUPS不在此处强制总量；重建前协调旧用户，不能撤销旧指针。

<a id="api-rtos_event_set"></a>

#### rtos_event_set

```c
rtos_event_bits_t rtos_event_set(rtos_event_t *event, rtos_event_bits_t bits);
```

- **参数**：event已初始化且有效；bits为置位掩码，0不新增位；应用使用低24位。
- 可在启动阶段、任务或合规 ISR 中调用，有中断优先级断言。调用不等待，临界区内最坏仍可检查并唤醒整条等待链。
- 返回消费后的完整剩余位集合。空指针或对象未初始化时返回 0，含临界区内二次检查发现关闭的情况。
- 单个等待者直接检查。多个等待者的完整掩码和模式相同时可共用判定。清位请求只允许首位消费相同条件。混合等待按有效优先级与同级登记顺序处理，先给每位命中者保存当时的完整快照，再按其请求清位。没有新增的相关位时可以跳过后续判定。`wait_interest` 与 `is_uniform` 由内核维护，应用不得读写这些字段来预测唤醒结果。
- **限制**：不是无条件广播。返回最终剩余位，可不同于被唤醒者的快照。实现未屏蔽/拒绝高8位，不据此宣称公开接口已扩展为32位事件。

<a id="api-rtos_event_clear"></a>

#### rtos_event_clear

```c
rtos_event_bits_t rtos_event_clear(rtos_event_t *event, rtos_event_bits_t bits);
```

- **参数**：event已初始化且有效；bits为清除掩码，应用用低24位。
- **上下文/阻塞**：启动、任务或合法ISR；有优先级断言，不等待。
- **返回**：完整清除后位值；NULL/未初始化返回0，0也可能是合法清空结果。
- **状态/限制**：执行bits &= ~mask，不唤醒任务。实现未屏蔽高8位，生命周期仍由外部协调。

<a id="api-rtos_event_wait"></a>

#### rtos_event_wait

```c
rtos_event_bits_t rtos_event_wait(rtos_event_t *event, rtos_event_bits_t bits, uint32_t mode, rtos_tick_t timeout);
```

- **参数**：event已初始化且有效；bits非零，应用用低24位；mode为RTOS_EVENT_WAIT_ANY/RTOS_EVENT_WAIT_ALL，可OR RTOS_EVENT_CLEAR_ON_EXIT，其余模式位非法；timeout为tick。
- **上下文/阻塞**：任务；启动仅立即路径；合法ISR仅RTOS_NO_WAIT。需要阻塞时检查调度状态，但无独立状态输出。
- **返回**：满足时为清位前完整快照；RTOS_NO_WAIT未满足时为当时完整快照；超时为超时发生时的完整快照。NULL/未初始化、bits=0、非法mode、ISR非零等待、不可阻塞、deinit/挂起取消均返回0。
- **状态/输出**：满足且要求RTOS_EVENT_CLEAR_ON_EXIT时清整个等待掩码；RTOS_EVENT_WAIT_ANY检查任一位，RTOS_EVENT_WAIT_ALL检查全部位。等待参数与结果存TCB节点；超时在对象仍受保护时抓快照，阻塞返回不再读取event。
- **限制**：非零结果不等于满足，必须按原bits/mode判断；0不能区分合法零、错误、超时或取消。返回类型不是rtos_status_t。

<a id="api-rtos_event_wait_until"></a>
#### `rtos_event_wait_until`

[声明](../BitRTOS/Core/Inc/rtos_event.h) · [实现](../BitRTOS/IPC/rtos_event.c)

```c
rtos_event_bits_t rtos_event_wait_until(rtos_event_t *event, rtos_event_bits_t bits, uint32_t mode, rtos_deadline_t deadline);
```

仅限线程。对已初始化的 `event` 使用非零掩码 `bits` 和 `mode` 指定的 ANY、ALL 和可选 CLEAR 条件。资源已满足时即使 `deadline` 到期也返回清位前快照。未满足时只登记剩余时间。无等待预算或真实超时返回裁定时的位快照，可能非零。对象关闭、非法调用、ISR 或拒绝阻塞可返回零。必须按原掩码和模式判断成功，见[事件等待](#api-rtos_event_wait)。

<a id="api-rtos_event_get"></a>

#### rtos_event_get

```c
rtos_event_bits_t rtos_event_get(const rtos_event_t *event);
```

- **参数**：event为NULL或仍有效的控制块。
- **上下文/阻塞**：无锁、无ISR/初始化检查、不阻塞，按公共观察查询约定使用。
- **返回/状态**：NULL为0，否则返回完整bits；deinit后可能保留旧位。无清位、无等待、不预留条件。
- **限制**：不能用单次get判断别的任务已经完成，不能当作对象有效性或可释放证明。

<a id="api-rtos_event_deinit"></a>

#### rtos_event_deinit

```c
rtos_status_t rtos_event_deinit(rtos_event_t *event);
```

- **参数**：event曾成功初始化，结构完整、存储有效。
- **上下文/阻塞**：启动、任务或合法ISR；有优先级断言，不等待，可唤醒全部等待者。
- **返回**：NULL为RTOS_ERR_NULL；满足前置条件返回RTOS_OK。
- **状态**：以RTOS_ERR_DELETED中止等待，清初始化标志；等待者按当前接口得到0。保留bits，不释放控制块。
- **寿命/限制**：RTOS_OK不证明所有并发执行者已退出；垃圾对象和释放后指针不受保护，无通用代次撤销机制。

### 固定块池

来源：[rtos_mem.h](../BitRTOS/Core/Inc/rtos_mem.h)、[rtos_mempool.c](../BitRTOS/Memory/rtos_mempool.c)。

<a id="api-rtos_mempool_init"></a>

#### rtos_mempool_init

```c
rtos_status_t rtos_mempool_init(rtos_mempool_t *pool, void *base, uint32_t block_size, uint32_t block_count);
```

- **参数**：pool可写；base为独立缓存起点，按空闲节点所含指针自然对齐，F446为4字节；block_size为单块字节数>0；block_count为块数>0。实际缓存至少容纳block_count个舍入后的块。
- **上下文/阻塞**：启动、任务或合法ISR；有优先级断言，不等待，但在临界区遍历并写入所有块。
- **返回**：NULL、零参数、尺寸/乘积/地址范围溢出、起点未对齐、缓存实际写入范围与pool重叠为RTOS_ERR_PARAM；拒绝时不改写pool或缓存。成功RTOS_OK。
- **状态**：先取block_size与节点大小的较大值，再向上舍入至节点对齐边界，确保每块均可写入空闲链指针。初始化建立空闲链，不清所有payload。随后尝试登记性能表，登记满仍返回RTOS_OK。
- **寿命/限制**：不验证调用方实际提供的容量。可把描述符和缓存放在同一结构体的不同成员中，确保舍入后的写入范围不重叠。活跃池重init无BUSY守卫，不安全。没有deinit/unregister；启用性能监视时，pool控制块须存活至相关登记已清除，例如受控重新初始化perf。不能在函数栈上临时创建后遗留登记。

<a id="api-rtos_mempool_init_indexed"></a>

#### rtos_mempool_init_indexed

```c
rtos_status_t rtos_mempool_init_indexed(rtos_mempool_t *pool, void *base, uint32_t block_size, uint32_t block_count, const rtos_mempool_index_t *index);
```

- 前四个参数、使用上下文和块存储规则同 [普通池](#api-rtos_mempool_init)。初始化在临界区中清位图并建链，复杂度为 O(块数)，建议在启动时完成。
- `index->bitmap` 是可写、自然对齐的 `uint32_t` 数组。`index->word_count` 单位为字，最少为 `(block_count - 1U) / 32U + 1U`。例如 65 块需要 3 个字。只清零实际需要的字，额外空间不写入。
- 成功返回 `RTOS_OK`。普通池参数无效、index 或 bitmap 为空、位图容量不足、未对齐、所需地址回绕或与控制块、块存储重叠时返回 `RTOS_ERR_PARAM`，不改写这些区域。
- 只借用位图指针，配置结构可在初始化返回后释放。位图和块存储由池独占，控制块仍遵守性能登记寿命。重建前需先停用、回收全部块。普通初始化会清除索引关联。
- 同一临界区维护位图、计数和空闲链。第 i 块使用第 `i / 32` 字中从低位起第 `i % 32` 位，1 表示已分配。可参考[传递小描述符的收发示例](../examples/memory.c)。

<a id="api-rtos_mempool_alloc"></a>

#### rtos_mempool_alloc

```c
void *rtos_mempool_alloc(rtos_mempool_t *pool);
```

- **参数**：pool已正确初始化，结构及缓存均有效。
- **上下文/阻塞**：启动、任务或合法ISR；有优先级断言，不等待，取空闲链首。
- **返回**：NULL pool或池空为NULL；成功返回一块起点，可用容量为pool->block_size。
- 摘链首、free_count 减一，索引池同步置位。payload 可能保留旧 next 字节。业务获得一块的归还责任。若索引池发现空闲链首不在块边界或已占用，返回 NULL 并保留状态。
- **限制**：无初始化标志或地址登记校验，随机非NULL对象可被解引用；不记录多个读者、引用或旧借用代次。

<a id="api-rtos_mempool_free"></a>

#### rtos_mempool_free

```c
rtos_status_t rtos_mempool_free(rtos_mempool_t *pool, void *block);
```

- **参数**：pool为有效已初始化池；block为同池仍在借出的完整块起点，所有用户已停止访问。
- 启动、任务或合法 ISR 均可调用。范围检查后执行优先级断言。普通池临界区内扫描空闲链，索引池检查对应占用位，无阻塞等待。
- **返回**：任一NULL为RTOS_ERR_NULL；范围外、非块首、池尺寸/容量边界或空闲链状态非法为RTOS_ERR_PARAM；当前空闲链已有此块为RTOS_ERR_ALREADY；成功RTOS_OK。
- **状态/失败**：成功用该块首部写next并入链，free_count加一；之后不得再访问旧内容。普通拒绝不加入链。
- 普通池释放最坏 O(block_count)。索引池释放 O(1)，位已清零时返回 `RTOS_ERR_ALREADY`，成功时清除占用位。地址复用后两种池均无法区分旧指针与新借用，需要业务层协调所有权。

<a id="api-rtos_mempool_get_free"></a>

#### rtos_mempool_get_free

```c
uint32_t rtos_mempool_get_free(const rtos_mempool_t *pool);
```

- **参数**：pool为NULL或仍有效的控制块。
- **上下文/阻塞**：无锁、无ISR检查，不阻塞，按公共观察查询约定使用。
- **返回/状态**：NULL为0，否则读取free_count，不校验初始化，不预留块。
- **限制**：>0不保证之后alloc成功；不能证明控制块可释放，性能表仍可能保存pool地址。

### 通用堆

本节所有 `rtos_heap_*` 函数都要求 `RTOS_CONFIG_USE_HEAP=1`。关闭后无声明、实现或
运行时替代入口。`rtos_mempool_*` 函数独立可用。启用堆且关闭动态任务时应用仍能调用本节 API。

通用堆按地址 first-fit 分配，块头和用户地址均按 8 字节对齐，块头占 8 字节。堆对齐后的
最小容量为 24 字节。只有剩余物理空间至少为 24 字节才拆出尾块，较小余量计入本次分配。
[公共声明](../BitRTOS/Core/Inc/rtos_heap.h) · [实现](../BitRTOS/Memory/rtos_heap.c)

<a id="api-rtos_heap_init"></a>

#### rtos_heap_init

```c
rtos_status_t rtos_heap_init(void);
```

- **参数/上下文**：无参数，仅受控启动阶段独占初始化，通常由rtos_init编排。无并发初始化或ISR守卫，不在运行中拿它重置堆。
- **返回**：已初始化或首次构造成功为RTOS_OK；对齐后容量小于24字节或超出31位块长时为RTOS_ERR_PARAM。
- 首次在内部静态 `RTOS_CONFIG_HEAP_SIZE` 缓冲区建立首块，可用容量向下对齐到
  8 字节，分配和释放计数从零开始。再次调用返回 `RTOS_OK`，保留现存分配和累计值。
- **配置/限制**：仅在 `RTOS_CONFIG_USE_HEAP=1` 时可用。独立于 C 库 malloc。没有整体销毁或一键回收接口。

<a id="api-rtos_heap_alloc"></a>

#### rtos_heap_alloc

```c
void *rtos_heap_alloc(uint32_t size);
```

- **参数**：size为请求字节数>0；实现按8向上对齐，另加8字节header，最小总块16字节。
- **上下文/阻塞**：已init后的启动/任务或合法ISR；有优先级断言，不作调度等待，但在临界区扫描，推荐任务上下文。
- 堆未初始化、`size == 0`、请求超过堆最大理论容量或连续空间不足时返回 `NULL`。
  成功返回至少 `size` 字节的 8 字节对齐存储，调用方负责初始化并在全部用户停止访问后归还。
- 分配按地址 first-fit 扫描物理块，最坏为 O(N)，N 为物理块总数。若一次成功申请
  记录的前缀最大连续段严格小于本次含头需求，可从该位置继续。成功释放更低地址的块会
  使检查点失效。空闲段不足且已校验后继在用时，搜索从后继之后继续。
- 需要回到低地址搜索时，可跳过已确认全在用的低地址前缀。前缀内的有效释放会把
  该边界回退到被释放块的块头。
- 若完整失败扫描或最大块查询已缓存全堆最大连续段，含头需求大于该段物理长度时直接返回
  `NULL`，需求小于或等于该长度时从全在用前缀末尾搜索。有效释放会清除这条全堆记录。
- 申请失败保持块布局和成功计数。到达堆尾后，若没有内部检查点，或全堆最大段不超过
  已有前缀上限，则缓存结果供随后的最大容量查询使用。否则保留仍有用的内部检查点，
  随后的查询会从有效内部检查点续扫后缀。检测到无效块头或不完整堆尾时清除检查点。
- 选中连续空闲段后，在同一临界区内按需合并、拆分并更新空闲账目与成功分配计数。
  检测到无效元数据时可拒绝申请。耗时随搜索范围及实际堆布局变化。
- Cortex-M 的申请、释放及最大容量查询使用调用局部的屏蔽保存与恢复。接口退出时
  恢复进入前的屏蔽值，已有外层临界区仍由调用方管理。

<a id="api-rtos_heap_free"></a>

#### rtos_heap_free

```c
void rtos_heap_free(void *ptr);
```

- **参数**：ptr为NULL，或本heap仍在占用的原始返回指针，全部用户已停止访问。不得传其他分配器地址、内部地址或过期别名。
- **上下文/阻塞**：NULL直接返回；其余为启动/任务或合法ISR，有优先级断言；不等待。
- 返回类型为 `void`。`NULL`、未初始化、范围外、未对齐、块头不符或已标空闲时直接返回。
- 释放由原地址直接定位块头。成功释放归还当前块，至多合并紧邻的高地址空闲块。
  合并时清除被吸收的块头标记，
  将回收的 8 字节计入空闲账目。每次成功释放使释放累计值加一，耗时为 O(1)。
- 传入本次分配的有效原始指针。块头检查无法鉴别所有对齐的内部指针或同址重新分配之前的旧指针。

<a id="api-rtos_heap_get_free"></a>

#### rtos_heap_get_free

```c
uint32_t rtos_heap_get_free(void);
```

- **参数/上下文**：无参数；以 relaxed 原子读采样单个 32 位值。无锁、无 ISR 检查，按公共观察查询约定使用。
- **返回**：当前空闲payload账目总和，不含现存块头；初始化前0。
- 拆分产生新块头会从空闲账目扣除其开销，合并则将吸收的块头计回可用空间。
  相邻空闲块可暂时保留多个块头，空闲总量随布局和合并时机变化。查询返回当前账目的快照。

<a id="api-rtos_heap_get_max_alloc"></a>

#### rtos_heap_get_max_alloc

```c
uint32_t rtos_heap_get_max_alloc(void);
```

- 无参数。启动阶段、任务或合法 ISR 可调用，受优先级断言约束。查询在临界区内执行，推荐用于任务的非热路径。
- 未初始化返回 0。正常情况下返回最大连续空闲段可容纳的用户容量，该段只扣一个 8 字节块头。
  查询可在 O(1) 时间内复用有效的全堆结果。有有效内部检查点时，只遍历后缀并合并已记录的
  精确前缀最大值。没有检查点时从堆首开始，最坏为 O(N)。
- 查询到达堆尾后，若没有内部检查点，或后缀未增大全堆最大连续段，则记录全堆结果。
  遇到无效块头时清除检查点，返回已知部分的最大值。复用的前缀不会再次校验块头。
- 查询保持块布局并返回快照。与后续 `rtos_heap_alloc` 之间允许其他调用改变堆形状。
  在用块分隔的空闲空间各自计算连续容量。

<a id="api-rtos_heap_get_alloc_count"></a>

#### rtos_heap_get_alloc_count

```c
uint32_t rtos_heap_get_alloc_count(void);
```

- **参数/上下文**：无参数；以 relaxed 原子读采样单个 32 位值。无锁、无 ISR 检查，按公共观察查询约定使用。
- **返回**：首次heap初始化以来成功分配次数，初始0；uint32_t自然回绕，非饱和计数。
- **状态/限制**：不修改状态，重复heap_init不清零。不是在用块数，不含其他分配器或失败申请，与另一查询不构成一致快照。

<a id="api-rtos_heap_get_free_count"></a>

#### rtos_heap_get_free_count

```c
uint32_t rtos_heap_get_free_count(void);
```

- **参数/上下文**：无参数；以 relaxed 原子读采样单个 32 位值。无锁、无 ISR 检查，按公共观察查询约定使用。
- **返回**：成功释放次数，初始0；uint32_t自然回绕。被检查拒绝的free不增加。
- **状态/限制**：不修改状态，重复heap_init不清零。与alloc_count之差不能直接当作长期精确泄漏证明，需处理回绕及一致采样。

### 状态码及实现边界

函数返回值使用头文件中的完整状态名。只有函数实际返回`rtos_status_t`时才适用；
事件位、计数和指针返回不借用这套错误码。

- 直传仍拷贝数据；完整queue调用还包含校验、复制、等待链及调度成本。
- 通用堆的块头、空闲链与边界标签由分配器管理。切换后端会改变选块和合并时机，调用方应以 API 的容量和所有权规则为准。
- 固定池空闲块首部按指针节点读写。基址与步长均随目标节点对齐调整，应用须按目标ABI提供足够的存储。
- 普通heap/mempool的范围及当前重复释放防护，不具备旧借用代次鉴别、多任务引用跟踪或任务删除自动释放。

共用路径：[等待与唤醒](../BitRTOS/Core/Src/rtos_wait.c)、[阻塞允许条件](../BitRTOS/Core/Private/rtos_internal.h)、
[任务登记及中止等待](../BitRTOS/Core/Src/rtos_task.c)、[有限等待实现](../BitRTOS/Core/Src/rtos_sched.c)、
[ISR断言配置](../BitRTOS/Core/Inc/rtos_config.h)、[性能池登记](../BitRTOS/Services/rtos_perf.c)。

<a id="contracts-services-usb"></a>
## 服务、性能与 USB 契约

本节说明软件定时器、性能观测、看门狗及 USB 的接口职责和使用限制。公共调用约定见 [开发指南中的调用约定](README.md#确认调用上下文和数据归属)。
原型对应声明；内联函数展示定义头。NULL错误指RTOS_ERR_NULL，其他大写状态加RTOS_ERR_前缀，OK指RTOS_OK。

### 数据类型与共同边界

#### 定时器对象

rtos_timer_t是调用方提供的结构存储，callback类型rtos_timer_cb_t为void(*)(void*)；
rtos_timer_mode_t仅接受ONE_SHOT=0、PERIODIC=1。对象字段由实现维护，不能应用直接改写。

| 字段 | 单位与语义 |
|---|---|
| is_initialized / is_active | 已创建/在活跃链；不表示异步删除已被调用者确认 |
| deactivated | 回调摘链窗口的stop/delete痕迹，防止周期重插；内部字段 |
| generation | 32位创建代次，队列命令附带副本；回绕跳过0，不是不可耗尽的身份 |
| mode / period / expire_tick | 模式、1..0x7fffffff tick周期、32位到期tick |
| callback / arg / name | 回调、借用参数、借用名字指针；arg/name不复制 |
| next / prev | 由服务维护的活跃链链接，应用不得遍历后并发改写 |

软件服务共用一个任务，精度/延迟受tick、IRQ、调度优先级、回调耗时影响。
回调可以执行任务API，但阻塞会延迟所有后续回调及控制命令；不能等待仅本服务能够完成的操作。
普通Thread提交控制命令的100是tick，不是固定100ms；ISR投递不等待。
命令队列深度由 `RTOS_CONFIG_TIMER_QUEUE_LENGTH` 指定，默认 16。所有在途命令都借用timer指针，代次检查要求地址仍可解引用。

控制命令遵守以下消费顺序，不能把“回调内同步执行”理解为跳过先前已接纳的命令：

- 普通Thread/合法ISR通过FIFO投递；回调中调用控制API时，先在短临界区内取得队列中
  已接纳命令的数量快照，再按FIFO消费这个有界前缀，最后同步应用本次命令。
  消费前缀只执行控制命令，不嵌套派发定时器回调；快照后到达的命令留给后续批次。
- 每次出队和每条命令的应用分别使用各自临界区，不持有覆盖整个批次的外层临界区；
  两条命令之间允许合法 IRQ 及更高优先级任务运行。活跃链首插、尾插和已知节点摘除为 O(1)，
  同期限按插入先后排列。中间插入最坏 O(N)，N 为活跃定时器数，需纳入屏蔽时间预算。
- 命令应用时重检is_initialized与generation。若前缀中的DELETE已删除目标，随后本次
  回调控制API返回PARAM；同址重建后的旧代次命令不影响新对象。异步投递返回OK仍只是
  接纳成功，不向原投递者追报消费时的代次失效；这也不允许提前释放对象存储。
- 服务循环在一个快照前缀后重新检查到期节点，后续入队及队列空位释放后由等待发送者
  补入的命令在后续循环继续消费；持续有新命令不扩展本次前缀。

#### 性能对象与统计解释

rtos_perf_system_t、rtos_perf_task_t、rtos_perf_memory_t是调用方输出结构，没有内部动态分配。
以下字段均为当前实现字段；不能依据头注释把32位累计值解释为无限运行记录。

| 类型 | 字段 | 实际含义 |
|---|---|---|
| system | cpu_usage_x100 / idle_usage_x100 | 0..10000表示0.00..100.00%，get_system推进窗口并更新缓存 |
| system | valid_flags | `RTOS_PERF_VALID_CPU` 表示 CPU 和空闲率可用。`RTOS_PERF_COMPLETE_TASKS` 表示当前没有因观察槽不足而遗漏的任务 |
| system | uptime_ticks / uptime_ms | 当前32位tick及其毫秒换算；tick回绕会使uptime重起 |
| system | total_switches / switch_rate | 热路径累计切换数/窗口次每秒；默认HOTPATH_STATS=0不采集 |
| system | sched_latency_avg_us / sched_latency_count | 窗口内派发延迟平均微秒及采样数 |
| system | sched_latency_max_us | 累计latency_max换算，不是仅本窗口最大值，reset不清它 |
| system | task_count / tick_rate_hz / cpu_freq_hz | 性能登记数、配置tick率、SystemCoreClock快照 |
| task | task_id / name / priority / state | TCB身份、固定容量名字、当前有效优先级和状态快照 |
| task | valid_flags | `RTOS_PERF_VALID_CPU` 表示窗口 CPU 占比可用。`RTOS_PERF_VALID_STACK` 表示采集了栈用量估计 |
| task | cpu_usage_x100 / run_cycles / run_time_us | 窗口占比、32位累计计数、据当前计时模式换算的32位微秒 |
| task | switch_count | TCB调度提交次数，HOTPATH_STATS关闭仍会更新 |
| task | stack_total_bytes / stack_used_bytes / stack_free_bytes | 字节；used按水印扫描或保存top_of_stack估算，并非内存保护 |
| memory | task_pool_capacity / task_pool_used | 配置MAX_TASKS/性能登记数；不是动态heap容量 |
| memory | pool_total_bytes / pool_used_bytes / pool_free_bytes | 已登记固定池总/用/空闲字节，不含未登记池和通用heap |
| memory | pool_usage_x100 / registered_pools | 汇总池占比0..10000及参与汇总的登记数量 |

读取百分比前先检查 `valid_flags & RTOS_PERF_VALID_CPU`。未启用热点统计、采样差值为零、
DWT 窗口可能过长时，CPU 和空闲占比都填零且有效位清零。系统快照还拒绝空闲增量超过
总增量的比例计算。关闭热点统计时，累计周期和派发延迟不可用，TCB 的 switch_count、
栈和内存观察仍可用。快速查询只返回上次缓存的数值，不携带有效位。

32 位 DWT 在 168 MHz 约 25.57 秒回绕，在 480 MHz 约 8.95 秒回绕。
实现根据窗口 Tick 差加一拍、当前主频与 Tick 频率保守判断窗口是否可能超过一圈。
这依赖时钟连续、主频稳定和 Tick 正常推进。停表、变频、长时间挂起调度器或多圈 Tick
须由应用丢弃对应窗口。即便频繁查询，累计 run_cycles 仍为 32 位，run_time_us 由它换算。

开启热统计时，get_system 会推进已登记任务的窗口基准。随后立即 get_task 读取的是新窗口。
表外任务的累计计数和身份仍可读，但没有对应窗口基准，CPU 值为零且有效位清零。
删除已登记的任务只释放相应观察槽，表外任务不会因此自动补登。
输出指针只检查NULL，不验证可访问性/实际数组大小/与内核对象别名。

#### 性能关闭宏

USE_PERF_MONITOR=0时，公共查询与内部钩子由头文件同名函数式宏替代，不存在性能实现状态。
init返回OK；reset为空；get_system/get_memory/get_task/get_all_tasks/get_all_tasks_basic返回PARAM且不写输出，
但其显式参数各求值一次。get_cpu_usage/get_switch_rate/get_cycles/registry_count为0，
task_at为NULL，cycles_to_us为0；这些后者宏不求值被忽略的实参。
内部init_cycles/on_* /register_pool宏为空，不求值实参；不要在宏参数中放必须执行的副作用。

#### USB对象与裁剪

USB句柄封装主要供CherryUSB OSAL适配器，应用优先使用已核对的设备读写接口。
所有句柄的in_use及内部对象由实现管理；只验证NULL不等于会检查池成员/旧代次，用户不得伪造或复用已删除句柄。

| 类型 | 字段/所有权 |
|---|---|
| rtos_usb_sem_t | sem为内嵌计数信号量，in_use为静态槽使用标记 |
| rtos_usb_mutex_t | mutex为内嵌递归互斥对象，in_use由池管理 |
| rtos_usb_mq_t | queue、uintptr_t storage[USB_MQ_DEPTH]、in_use；元素只复制值 |
| rtos_usb_thread_t | 内嵌tcb、对齐的stack[USB_THREAD_STACK_SIZE]、in_use(0空闲/1有效/2保留) |
| rtos_usb_timer_t | 内嵌timer及in_use；删除命令接纳后的槽可能仍被活跃定时器占用 |
| rtos_usb_isr_handler_t | void(*)(void*)，arg原样借用；处理函数在实际分发者上下文执行 |

USE_USB=0时，句柄类型及其sem/mutex/mq/thread/timer封装和timeout_ticks均不声明。
只保留头中列出的init/register_isr/cdc_init成功宏、malloc=NULL、读写/available=0、connected=false，
以及irq_dispatch/free/msleep/cdc_isr/flush_rx空宏；这些宏不求值实参。
关闭 USB 时可以独立包含 `rtos_usb.h`。其中 `rtos_usb_msc_get_stats()` 是同签名的内联函数，
每个实参求值一次，对非 NULL 的 reads、writes 写 0，允许任一输出指针为 NULL。
USB开启而HID或MSC关闭时，HID read/write仍有返回0的真实函数，MSC stats真实函数写0。

`RTOS_CONFIG_USE_USB`、`RTOS_CONFIG_USB_USE_HID`、`RTOS_CONFIG_USB_USE_MSC` 可通过构建宏覆盖。
更改配置后全量重编。关闭 USB 时，三个 USB 适配实现及六个内置 CherryUSB 实现同时裁剪，
应用也应跳过设备初始化和 USB 任务。USB_DEVICE_MODE/HOST_MODE 不能替代总开关。
当前适配提供 USB 设备路径，主机模式需要另行集成。
USB_NOCACHE_RAM_SECTION默认空、对齐默认4字节，不能泛化成已经解决其他目标的D-cache/总线可访问性。

### 定时器与性能逐项契约

<a id="api-rtos_timer_create"></a>

#### rtos_timer_create

```c
rtos_status_t rtos_timer_create(rtos_timer_t *timer, const char *name, rtos_timer_cb_t callback, void *arg, rtos_tick_t period, rtos_timer_mode_t mode);
```

- 分类：application。
- 参数：timer：自然对齐、可写rtos_timer_t存储；name：可NULL的名字指针；callback：非NULL的void(*)(void*)；arg：原样回调参数；period：1..0x7fffffff tick；mode：ONE_SHOT或PERIODIC。
- 上下文：Thread/启动阶段或合法syscall ISR；优先级由断言守卫检查，关断言不授权高优先级IRQ。
- 阻塞：不等待，临界区扫描活跃链以按地址查重。
- 返回/副作用：NULL timer/callback、周期0/越界、模式非法均PARAM；同址仍在活跃链或正在执行回调为ALREADY；否则清零对象并构造停止状态，返回OK。
- 生命周期/边界：首次存储可未初始化；停止/到期且不在回调中的同址对象可重建；name/arg只借用不复制。generation为32位递增、跳过0但会回绕，不能宣传无限代次防护。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

以下启动、绝对启动、停止、改周期、删除操作都需要已完成初始化的服务。有效对象通过参数检查后，
若服务任务尚未创建或上一次初始化失败，返回 `RTOS_ERR_SCHED`，不会向无人消费的队列投递。

<a id="api-rtos_timer_start"></a>

#### rtos_timer_start

```c
rtos_status_t rtos_timer_start(rtos_timer_t *timer);
```

- 分类：application。
- 参数：timer：已创建且存储仍有效的对象。
- 上下文：Thread或合法syscall ISR；服务任务自身调用先消费已接纳FIFO前缀，再同步执行本次命令。
- 阻塞：普通Thread可能等待命令队列空位最多100 tick；ISR不等待；服务回调内不等待队列空位，但同步消费前缀有执行开销。
- 返回/副作用：NULL/未初始化PARAM；普通Thread/ISR返回底层queue_send的OK/TIMEOUT/SCHED/ISR等实际结果，OK仅代表命令已接纳。服务回调返回同步应用结果，前缀已删除目标或代次失配时为PARAM。处理命令时以当时tick重新设置到期时刻，已活跃则先摘链再重启。
- 生命周期/边界：对象存储须覆盖命令消费及回调窗口；队列命令保存generation，重建后旧代次命令丢弃。不得在外层临界区执行可能等待命令队列的路径。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_timer_start_at"></a>

#### rtos_timer_start_at

```c
rtos_status_t rtos_timer_start_at(rtos_timer_t *timer, rtos_tick_t deadline);
```

- 分类：application。
- 参数：timer 为已创建对象，deadline 为绝对 Tick，可为零。
- 上下文：Thread 或合法系统调用 ISR，定时器回调中同步执行。
- 阻塞：普通任务最多等待 100 Tick 入队。ISR 不等待。回调会先执行已接纳前缀。
- 返回/副作用：对象为空、未创建或提交检查时距离超过 INT32_MAX 返回 RTOS_ERR_PARAM。普通路径透传队列状态，RTOS_OK 表示接纳。回调路径返回应用结果。
- 生命周期/边界：目标可等于当前 Tick。服务迟到仍保留原目标，逾期只触发一次并跳到未来周期。提交和派发须满足半圈约束。对象和参数须活到命令与回调处理完毕。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_timer_fence_submit"></a>

#### rtos_timer_fence_submit

```c
rtos_status_t rtos_timer_fence_submit(uint32_t *ticket);
```

- 分类：application。
- 参数：ticket 指向可写输出，仅成功写入一个非零票号。
- 上下文：Thread 或合法系统调用 ISR。
- 阻塞：零等待。队列满时调用方需稍后另行提交。
- 返回/副作用：空指针返回 RTOS_ERR_PARAM，服务未初始化返回 RTOS_ERR_SCHED，否则透传非阻塞入队结果。RTOS_OK 表示已接纳。
- 生命周期/边界：屏障只覆盖排在它前面的命令。关停时要先阻止新提交，等待在途生产者退出，然后成功提交删除和屏障。屏障不借用输出指针。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_timer_fence_poll"></a>

#### rtos_timer_fence_poll

```c
rtos_status_t rtos_timer_fence_poll(uint32_t ticket);
```

- 分类：application。
- 参数：ticket 为本次启动中 submit 成功取得的票号。
- 上下文：Thread 或合法系统调用 ISR。
- 阻塞：不等待。不要在回调内或高优先级忙轮询，应让出处理器给服务任务。
- 返回/副作用：零值、未出票或检测到越界返回 RTOS_ERR_PARAM。未完成返回 RTOS_ERR_BUSY。RTOS_OK 表示前缀已处理，消费屏障时正在执行的回调已完成收尾。后续无关回调不撤销完成状态。
- 生命周期/边界：仅可使用本次启动实际取得的票号，且须在票号前进半圈前消费。接口无法辨认所有伪造值。没有协调并发生产者、在途调用和回调衍生的异步工作时，单独一个票号不能证明可释放内存。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_timer_stop"></a>

#### rtos_timer_stop

```c
rtos_status_t rtos_timer_stop(rtos_timer_t *timer);
```

- 分类：application。
- 参数：timer：已创建且存储有效的对象。
- 上下文：Thread或合法syscall ISR；回调中先消费已接纳FIFO前缀，再同步执行，包含自停。
- 阻塞：普通Thread命令投递最多100 tick；ISR0；服务任务不等队列空位，同步处理前缀及本次命令。
- 返回/副作用：NULL/未初始化PARAM；普通Thread/ISR返回queue_send实际状态，OK不保证stop已执行；服务回调返回同步应用结果，前缀删除或代次失配为PARAM。执行时摘除活跃定时器；回调窗口设置deactivated阻止周期重插。
- 生命周期/边界：停止不等于删除；外部停止命令排队时可能仍有回调。对象/arg继续存活直到执行者不再访问。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_timer_change_period"></a>

#### rtos_timer_change_period

```c
rtos_status_t rtos_timer_change_period(rtos_timer_t *timer, rtos_tick_t period);
```

- 分类：application。
- 参数：timer：有效已创建对象；period：1..0x7fffffff tick。
- 上下文：Thread或合法syscall ISR；服务任务先消费已接纳FIFO前缀，再同步执行。
- 阻塞：普通Thread投递最多100 tick；ISR0；服务任务不等队列空位，同步处理前缀及本次命令。
- 返回/副作用：NULL/未初始化/周期0或>=0x80000000为PARAM；普通Thread/ISR返回queue_send状态，服务回调返回同步应用结果，前缀删除或代次失配为PARAM。活跃对象执行命令后按新周期从处理时刻重启；停止对象仅改period，保持停止。
- 生命周期/边界：回调时本对象已摘链，改周期不等价于无条件start；命令及对象的寿命同start。不能照头注释泛化为所有状态都停止后重启。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_timer_delete"></a>

#### rtos_timer_delete

```c
rtos_status_t rtos_timer_delete(rtos_timer_t *timer);
```

- 分类：application。
- 参数：timer：有效已创建对象。
- 上下文：Thread或合法syscall ISR；服务回调中可以自删，先消费已接纳FIFO前缀。
- 阻塞：普通Thread投递最多100 tick；ISR0；服务任务不等队列空位，同步处理前缀及本次命令。
- 返回/副作用：NULL/未初始化PARAM；普通Thread/ISR返回queue_send状态，OK代表删除命令已接受；服务回调返回同步应用结果，前缀已删除目标或代次失配为PARAM。执行时摘链、is_initialized=0并设置deactivated。
- 生命周期/边界：不能在OK返回后立即释放storage。须保证命令已消费且正在执行的回调已经结束；自删回调返回后服务仍会读取对象。无公共同步删除确认API，不以is_active==0代替完整生命周期确认。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_timer_service_task"></a>

#### rtos_timer_service_task

```c
void rtos_timer_service_task(void *arg);
```

- 分类：internal-task-entry。
- 参数：arg：忽略，可NULL。
- 上下文：仅由timer_init创建的唯一服务任务入口，不供应用再建第二个服务任务。
- 阻塞：无活跃定时器时无限等待命令；否则用链首的绝对到期 tick 等待命令或超时。队列为空时在登记阻塞的同一临界区计算剩余 tick，服务任务在登记前被抢占不会延长原到期时间。回调在临界区外的同一服务任务执行，回调阻塞会延后其他定时器与命令。
- 返回/副作用：无返回；到期节点逐个摘链、回调、周期重插，每次回调后消费当前已接纳命令的有界FIFO前缀。收到首条命令后同样处理一个前缀，再回到到期检查；前缀后新增命令留待后续循环。每条命令单独应用和校验，不在整批消费期间连续屏蔽IRQ。周期按原到期相位递推，跳过已错过周期。
- 生命周期/边界：不得手工调用/删除服务TCB或修改内部活跃链；callback及arg必须在实际执行期间有效。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_timer_init"></a>

#### rtos_timer_init

```c
rtos_status_t rtos_timer_init(void);
```

- 分类：initialization-internal。
- 参数：无参数。
- 上下文：Thread/启动阶段；运行时检查ISR，ISR返回RTOS_ERR_ISR，不依赖断言。由rtos_init按配置调用。
- 阻塞：不等待；在临界区内按配置初始化命令队列和静态服务任务。
- 返回/副作用：首次成功OK；已成功初始化返回ALREADY且保留状态；失败透传queue_init/task_create_static状态，s_inited保持0，允许重试。
- 生命周期/边界：初始化不能用于运行中重置服务；调用方不拥有服务TCB/栈。USE_TIMERS=0仅跳过kernel自动调用，timer.c本身未裁剪。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_timer.h)；[实现](../BitRTOS/Services/rtos_timer.c)。

<a id="api-rtos_diag_start"></a>
#### rtos_diag_start

```c
rtos_status_t rtos_diag_start(uint32_t limit);
```

开启一个新诊断窗口。仅在 `RTOS_CONFIG_USE_DIAG=1` 时可用。只供调度已经运行的任务在未屏蔽的普通上下文调用。`limit` 是当前诊断计数源的原始计数，范围 0 至 INT32_MAX，0 关闭超限计数。只有 Tick 时必须为 0。成功返回 RTOS_OK，清空统计并递增窗口编号，旧记录随即失效。ISR 返回 RTOS_ERR_ISR，调度未运行、已进入临界区或入口屏蔽不合约返回 RTOS_ERR_SCHED。重复开启返回 RTOS_ERR_ALREADY，频率无效、DWT 未使能或阈值非法返回 RTOS_ERR_PARAM，窗口号用尽返回 RTOS_ERR_OVERFLOW。失败保留原窗口，函数不会等待资源。

<a id="api-rtos_diag_stop"></a>
#### rtos_diag_stop

```c
rtos_status_t rtos_diag_stop(void);
```

冻结一个窗口。仅在 `RTOS_CONFIG_USE_DIAG=1` 时可用。无参数。任务在外层临界区之外停止记录，保存末端时基，之后允许反复读取。成功返回 RTOS_OK。ISR 返回 RTOS_ERR_ISR，未运行、重复停止或窗口内的临界区尚未结束返回 RTOS_ERR_SCHED。无等待。冻结不停止外设、任务和调度，也不会把数据持久化。

<a id="api-rtos_diag_mark"></a>
#### rtos_diag_mark

```c
rtos_status_t rtos_diag_mark(uint16_t flow, uint32_t sequence,
                             rtos_diag_stage_t stage, rtos_status_t status);
```

在业务边界写一条记录。仅在 `RTOS_CONFIG_USE_DIAG=1` 时可用。任务和允许系统调用的 ISR 可用，禁止更高优先级 ISR。`flow` 是非零的 16 位业务编号，`sequence` 是该路请求的 32 位编号，可为零。`stage` 依次可取 BEGIN、IRQ、PUBLISH、TAKE、DONE，均带 RTOS_DIAG_ 前缀。IRQ 标记只允许在 ISR 中写。`status` 用该阶段的真实 BitRTOS 返回码（−10 到 0）。无等待，不保留业务对象。成功返回 RTOS_OK，满环覆盖最早一条并递增 overwritten。窗口未开返回 RTOS_ERR_SCHED，参数错误返回 RTOS_ERR_PARAM。记录编号耗尽后拒绝新记录并饱和累加 rejected，返回 RTOS_ERR_OVERFLOW。诊断失败不能替代业务操作自身的错误处理。

<a id="api-rtos_diag_snapshot"></a>
#### rtos_diag_snapshot

```c
rtos_status_t rtos_diag_snapshot(rtos_diag_report_t *report);
```

复制报告并校验时钟窗口。仅在 `RTOS_CONFIG_USE_DIAG=1` 时可用。任务传入可写、独占的 `report`。一次短暂屏蔽拷贝计数与两个最长区间，锁外判定时钟一致性。运行中只统计已结束区间，冻结后重复读取不消费事件。成功返回 RTOS_OK，仍须检查 clock_state。首次启动前返回 RTOS_ERR_SCHED，空输出返回 RTOS_ERR_NULL，ISR 返回 RTOS_ERR_ISR。失败保持输出不变。file 指向固件常量，不能释放，无记录或仅 Tick 时为 NULL。

<a id="api-rtos_diag_read"></a>
#### rtos_diag_read

```c
rtos_status_t rtos_diag_read(uint32_t session, uint32_t index, rtos_diag_event_t *event);
```

按窗口编号读取事件。仅在 `RTOS_CONFIG_USE_DIAG=1` 时可用。任务传入快照的 `session`，从 overwritten + 1 至 total 的绝对记录号 `index`，以及独占的可写 `event`。每次只拷贝一条，无等待。成功返回 RTOS_OK。空输出返回 RTOS_ERR_NULL，ISR 返回 RTOS_ERR_ISR。参数为零或超出本窗口末尾返回 RTOS_ERR_PARAM，换窗返回 RTOS_ERR_DELETED，记录被覆盖返回 RTOS_ERR_OVERFLOW。失败保持输出不变。需要一致批次时先冻结，并让单一任务负责换窗。

<a id="api-rtos_diag_counter"></a>
#### rtos_diag_counter

```c
uint32_t rtos_diag_counter(void);
```

BSP 原始时钟。仅在 `RTOS_CONFIG_USE_DIAG=1` 时可用。仅在 `RTOS_CONFIG_DIAG_CLOCK=RTOS_DIAG_CLOCK_BSP` 时由 BSP 实现，无参数，返回单调递增、自然回绕的 32 位原始计数。`RTOS_CONFIG_DIAG_HZ` 声明每秒计数，要求 1 至 UINT32_MAX。允许在任务、中断和屏蔽窗口调用。必须有界、无锁、无阻塞、无读清副作用，不调用 RTOS、不等待软件溢出中断。必须在开启窗口前使能，整个会话频率保持不变。缺少实现时链接应失败。

<a id="api-rtos_diag_lock"></a>
#### rtos_diag_lock

```c
uint32_t rtos_diag_lock(const char *file, uint32_t line, rtos_bool_t local);
```

临界区进入的诊断实现。仅在 `RTOS_CONFIG_USE_DIAG=1` 时可用。仅供端口宏。`file` 是静态文件名，`line` 是入口行号，`local` 选择局部或全局屏蔽。先执行原始进入操作，窗口打开时按最外层入口归类。返回保存的屏蔽值，局部调用必须配对传回。禁止直接从应用调用或混用原语与宏。

<a id="api-rtos_diag_unlock"></a>
#### rtos_diag_unlock

```c
void rtos_diag_unlock(uint32_t saved, rtos_bool_t local);
```

临界区退出的诊断实现。仅在 `RTOS_CONFIG_USE_DIAG=1` 时可用。仅供端口宏。`local` 必须与进入时相同，局部模式的 `saved` 是同次进入的返回值，全局模式使用端口保存槽。先结束统计，再由原始退出操作恢复中断状态，可能发生任务切换。无返回值。

<a id="api-rtos_perf_init"></a>

#### rtos_perf_init

```c
rtos_status_t rtos_perf_init(void);
```

- 分类：initialization-internal。
- 参数：无参数。
- 上下文：只供rtos_init的启动阶段，不能与运行中的钩子/查询并发；没有运行时Thread拒绝机制。
- 阻塞：不等待；可能访问DWT/DEMCR寄存器并清空注册表。
- 返回/副作用：开启时固定返回OK，清零监视器及内核统计基准，不保留先前注册信息。
- 生命周期/边界：重复手工调用会丢失已有任务/池观测登记；仅清监视账本，不创建或删除业务对象。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_reset"></a>

#### rtos_perf_reset

```c
void rtos_perf_reset(void);
```

- 分类：application。
- 参数：无参数。
- 上下文：公共契约为Thread；入口RTOS_ASSERT_ISR_OK仅检查允许的ISR优先级，未强制拒绝所有ISR。
- 不阻塞。热统计关闭时不遍历任务或维护窗口。
- 无返回值。热统计开启时，在临界区内按同一采样时刻推进系统和已登记任务的基准，包含当前运行片段。保留累计值、DWT 计数和已发布的快速缓存，阻止正在换算的旧快照稍后覆盖缓存。
- 生命周期/边界：与查询共享窗口，多个诊断调用者需协调测量周期；不能把reset理解为重新初始化注册表。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_get_system"></a>

#### rtos_perf_get_system

```c
rtos_status_t rtos_perf_get_system(rtos_perf_system_t *stats);
```

- 分类：application。
- 参数：stats：外部可写rtos_perf_system_t，非NULL，避免与内部对象别名。
- 上下文：Thread；入口只有syscall优先级断言，不提供ISR错误码。
- 不阻塞。热统计关闭时不遍历登记表，计时统计字段填零，CPU 有效位清零。任务登记数、完整性、运行 tick 和时钟仍可读。
- 空指针返回 `RTOS_ERR_NULL`。成功填满快照并返回 `RTOS_OK`。热统计开启时，在临界区采样并按同一时刻推进整个窗口和任务基准，包含尚未结算的运行片段。在临界区外换算，仅当窗口未再推进才发布快速缓存。调用返回前由调用方独占输出区。
- 生命周期/边界：uptime_ticks为32位tick；uptime_ms由其换算，不是64位长运行计时。latency_max来自累计最大值，平均/count来自窗口；详见字段表。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_get_memory"></a>

#### rtos_perf_get_memory

```c
rtos_status_t rtos_perf_get_memory(rtos_perf_memory_t *stats);
```

- 分类：application。
- 参数：stats：外部可写rtos_perf_memory_t，非NULL。
- 上下文：Thread；RTOS_ASSERT_ISR_OK断言守卫；不允许高优先级IRQ。
- 阻塞：不等待，遍历已注册内存池，临界区外先清输出。
- 返回/副作用：NULL返回NULL错误且不写；成功输出聚合统计和OK。总量仅包含显式注册池，不等于整个SRAM或通用heap使用量。
- 生命周期/边界：注册池控制块须一直有效；记录没有注销API。task_pool_used是性能注册任务数，可能包含应用静态任务，不是底层任务池槽位的独立精确读数。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_get_task"></a>

#### rtos_perf_get_task

```c
rtos_status_t rtos_perf_get_task(rtos_tcb_t *tcb, rtos_perf_task_t *stats);
```

- 分类：application。
- 参数：tcb：有效存活TCB，NULL选当前任务；stats：可写输出，非NULL。
- 上下文：Thread；syscall优先级断言。
- 阻塞：不等待；临界区读TCB并可能线性扫描栈水印。
- 返回/副作用：stats=NULL返回NULL错误；当前任务不存在或给定地址不在活任务登记表中返回PARAM，均不写输出。有效对象成功写满并OK，保存SP越界或未按栈字对齐时用尽栈容量上报。开启热统计时，CPU占比、run_cycles及run_time_us包含当前任务截至查询采样点的运行片段。
- 生命周期/边界：按地址校验活任务，与性能登记表容量无关。同址重建后的旧裸指针仍指到新任务，调用方维护句柄寿命。运行任务top_of_stack是保存现场位置。累计周期/微秒为32位，按有限观测窗口解释。
- 有效位与栈预算。性能表外任务缺少窗口基准，CPU 填 0 并清除 `RTOS_PERF_VALID_CPU`。本接口与完整批量接口均设置 `RTOS_PERF_VALID_STACK`。MPU 栈保护启用时，栈底对齐空隙和 32 字节保护区已计入占用，空闲字节最小为 0。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_task_registry_count"></a>

#### rtos_perf_task_registry_count

```c
uint32_t rtos_perf_task_registry_count(void);
```

- 分类：internal-observer。
- 参数：无参数。
- 上下文：内核观测原语，原始volatile计数可在任意上下文读；应用不得据此宣称一组原子快照。
- 阻塞：不等待，无临界区。
- 返回/副作用：返回当前性能注册条目数。
- 生命周期/边界：不固定随后task_at的对象寿命；需要稳定遍历时用get_all_tasks。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_task_at"></a>

#### rtos_perf_task_at

```c
rtos_tcb_t *rtos_perf_task_at(uint32_t index);
```

- 分类：internal-observer。
- 参数：index：零起始性能注册索引。
- 上下文：性能登记表的底层观测原语；查询与使用须遵循注册表/任务生命周期同步。Idle栈巡检使用独立的活任务登记表。
- 阻塞：不等待，无临界区。
- 返回/副作用：index>=当前登记数返回NULL，否则返回内部TCB指针。
- 生命周期/边界：返回值不复制也不增加引用，不阻止删除/重排；不能把该指针缓存为永久应用句柄。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_get_all_tasks"></a>

#### rtos_perf_get_all_tasks

```c
rtos_status_t rtos_perf_get_all_tasks(rtos_perf_task_t *stats_array, uint32_t max_count, uint32_t *actual_count);
```

- 分类：application。
- 参数：stats_array：可写数组，至少max_count项；max_count：>0容量；actual_count：可NULL，否则可写uint32_t输出。
- 上下文：Thread；syscall优先级断言。
- 不等待。一次外层临界区覆盖整个遍历和栈扫描，同批记录使用同一采样时刻。离开临界区后只访问调用方独占的输出行，完成微秒与 CPU 百分比换算，调用返回后方可使用输出。
- 返回/副作用：array=NULL返回NULL错误；max_count=0返回PARAM，失败不写array/count。成功最多写min(登记数,max_count)项，actual_count可选，返回OK；空槽清零，未写尾部保持原值。
- 生命周期/边界：max_count仅限制输出容量，调用方保证真实数组大小。截断不报错，也不返回所需总容量；注册表删除会swap-with-last，索引顺序不稳定。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_get_all_tasks_basic"></a>

#### rtos_perf_get_all_tasks_basic

```c
rtos_status_t rtos_perf_get_all_tasks_basic(rtos_perf_task_t *stats_array, uint32_t max_count, uint32_t *actual_count);
```

- 应用接口，限任务上下文。参数、错误、截断、观察表顺序及共同采样时刻同[完整快照](#api-rtos_perf_get_all_tasks)。输出数组由调用方独占，实际容量必须足够，actual_count 允许 NULL。
- 不阻塞。临界区内逐项复制任务字段，完全跳过栈扫描。退出后只根据值拷贝换算百分比和微秒。不会推进全局窗口。
- 成功返回 OK。仅提供栈总字节数，栈已用、空闲值和 `RTOS_PERF_VALID_STACK` 均为零。窗口 CPU 仍需单独检查有效位。
- 输出数组为空返回 NULL 错误，容量为零返回 PARAM，失败不改写数组和条数。监控关闭时宏求值各参数一次，返回 PARAM。
- [声明](../BitRTOS/Core/Inc/rtos_perf.h)和[实现](../BitRTOS/Services/rtos_perf.c)，用法见[观察示例](../examples/observation.c)。

<a id="api-rtos_perf_scan_stack"></a>

#### rtos_perf_scan_stack

```c
rtos_status_t rtos_perf_scan_stack(uint32_t index, uint32_t task_id, uint32_t budget_words, uint32_t *cursor_words, uint32_t *free_bytes);
```

- 应用接口，限任务上下文。非阻塞。先用 [基础批量查询](#api-rtos_perf_get_all_tasks_basic) 取得登记行，以其零基行号 `index` 和同一行的 `task_id` 开始。每次最多检查 `budget_words` 个 32 位字。
- `cursor_words` 和 `free_bytes` 指向独占且互不重叠的可写变量。游标初值 0，仅在同一任务的后续步骤原样传回。成功返回 `RTOS_OK`，写入已扣除 MPU 预留区的剩余字节估计并清零游标。
- `RTOS_ERR_BUSY` 表示仍有未检查的范围，仅推进游标，下一次继续。任务运行可能改变已检查部分，跨段结果可能高估剩余空间。需要单次完整测量时用 [单任务查询](#api-rtos_perf_get_task)。
- 其他错误保留两个变量。槽空、未发布或任务编号不匹配返回 `RTOS_ERR_DELETED`，包括登记表换位，丢弃进度后重新取表。不得跨任务编号回绕复用游标。
- 任一输出指针为空返回 `RTOS_ERR_NULL`。零预算、同址输出、索引超出登记表配置容量或游标超过栈长返回 `RTOS_ERR_PARAM`。合法参数从 ISR 调用返回 `RTOS_ERR_ISR`。关闭监视器时宏对各参数求值一次，返回 `RTOS_ERR_PARAM`。
- [声明](../BitRTOS/Core/Inc/rtos_perf.h)和[实现](../BitRTOS/Services/rtos_perf.c)，用法见[观察示例](../examples/observation.c)。

<a id="api-rtos_perf_get_cpu_usage"></a>

#### rtos_perf_get_cpu_usage

```c
uint32_t rtos_perf_get_cpu_usage(void);
```

- 分类：application。
- 参数：无参数。
- 上下文：只读缓存，Thread或ISR可用；不进入内核临界区。
- 阻塞：不等待。
- 返回/副作用：返回上次get_system更新的cpu_usage_x100，单位0.01%；初始化/默认关闭热路径统计时为0。
- 生命周期/边界：不主动采样；没有执行get_system时缓存可能长期不变。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_get_switch_rate"></a>

#### rtos_perf_get_switch_rate

```c
uint32_t rtos_perf_get_switch_rate(void);
```

- 分类：application。
- 参数：无参数。
- 上下文：只读缓存，Thread或ISR可用。
- 阻塞：不等待，无临界区。
- 返回/副作用：返回上次get_system更新的每秒切换次数缓存。
- 生命周期/边界：0不能单独证明没有调度，默认HOTPATH_STATS=0就没有完整切换统计。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_get_cycles"></a>

#### rtos_perf_get_cycles

```c
uint32_t rtos_perf_get_cycles(void);
```

- 分类：internal-timing。
- 参数：无参数。
- 上下文：内部计时原语，读取DWT或tick，不保护复合业务操作；调用前计时器须初始化。
- 阻塞：不等待。
- 返回/副作用：DWT模式返回CYCCNT原始32位周期；否则返回32位tick。
- 生命周期/边界：单位取决于PERF_USE_DWT；差值只能在未遗漏回绕的采样间隔解释，不能用一个32位值计算无限运行时间。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_init_cycles"></a>

#### rtos_perf_init_cycles

```c
void rtos_perf_init_cycles(void);
```

- 分类：internal-timing。
- 参数：无参数。
- 上下文：内部启动初始化；DWT模式直接修改DEMCR、CYCCNT及CTRL。
- 阻塞：不等待。
- 返回/副作用：void；DWT模式启用跟踪并将CYCCNT清0；tick回退模式无操作。
- 生命周期/边界：会影响共享同一DWT的其他测量，不在运行中随意重置。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_cycles_to_us"></a>

#### rtos_perf_cycles_to_us

```c
uint32_t rtos_perf_cycles_to_us(uint32_t cycles);
```

- 分类：internal-timing。
- 参数：cycles：与当前PERF_USE_DWT一致的32位计数差值。
- 上下文：纯换算，不取对象，Thread/ISR均可。
- 阻塞：不等待。
- 返回/副作用：DWT 模式按 `floor(cycles × 1000000 / SystemCoreClock)` 换算。整 MHz 使用 32 位除法，其余主频使用 64 位中间值。零频返回 0。Tick 模式按相同公式使用 Tick 频率。
- 生命周期/边界：输入区间须使用相同且正确的时基。最终结果为 `uint32_t`，超出范围时按模 2³² 回绕。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_on_context_switch"></a>

#### rtos_perf_on_context_switch

```c
void rtos_perf_on_context_switch(rtos_tcb_t *prev, rtos_tcb_t *next);
```

- 分类：internal-kernel-hook。
- 参数：prev：前任务TCB，可NULL；next：后任务TCB，当前实现忽略。
- 上下文：仅调度器在受保护的实际切换提交点调用，不是应用扩展回调。
- 阻塞：不阻塞，不自行取临界区。
- 返回/副作用：void；累加prev运行周期、idle/total周期、派发延迟和切换计数。
- 生命周期/边界：调用方保证TCB有效及保护域。默认HOTPATH_STATS=0时生产调度器不调用此钩子；不能由应用手工调用来伪造观测。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_on_pend_switch"></a>

#### rtos_perf_on_pend_switch

```c
void rtos_perf_on_pend_switch(void);
```

- 分类：internal-kernel-hook。
- 参数：无参数。
- 上下文：仅移植层发起PendSV前调用；可位于合法内核ISR路径。
- 阻塞：不阻塞，无临界区。
- 返回/副作用：void；将当前计数写入perf_pend_cycle。
- 生命周期/边界：多次请求会覆盖时间基准；默认HOTPATH_STATS=0时移植层不调用。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_on_task_created"></a>

#### rtos_perf_on_task_created

```c
void rtos_perf_on_task_created(rtos_tcb_t *tcb);
```

- 分类：internal-kernel-hook。
- 参数：tcb：新构造且存储有效TCB；NULL无操作。
- 上下文：仅任务创建内部协议，调用方确保构造/生命周期；不能对活跃对象重新调用。
- 阻塞：不等待；可能填栈水印并登记静态表。
- 返回/副作用：void；清任务性能字段，按配置填充未用栈区，表未满才登记；表满没有错误返回。
- 生命周期/边界：会写栈，错误调用可破坏现场；注册表容量与应用创建总量分别约束。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_on_task_deleted"></a>

#### rtos_perf_on_task_deleted

```c
void rtos_perf_on_task_deleted(rtos_tcb_t *tcb);
```

- 分类：internal-kernel-hook。
- 参数：tcb：将删除的有效TCB；NULL无操作。
- 上下文：仅任务删除内部协议。
- 阻塞：不等待，临界区线性搜索。
- 返回/副作用：void；找到后swap-with-last移除性能登记，不释放TCB/栈。
- 生命周期/边界：必须在对应存储回收之前完成；不能将它当task_delete的替代。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_register_pool"></a>

#### rtos_perf_register_pool

```c
void rtos_perf_register_pool(rtos_mempool_t *pool);
```

- 分类：internal-observer。
- 参数：pool：持续有效的rtos_mempool_t；NULL无操作。
- 上下文：mempool_init自动调用；允许任务/合法syscall ISR，优先级检查只在断言开启时执行。
- 阻塞：不等待，临界区查重。
- 返回/副作用：void；表未满且未重复时登记；满表静默忽略，没有错误码。
- 生命周期/边界：无注销API；池控制块必须覆盖之后所有get_memory查询，不能把短寿命局部池登记后返回。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

<a id="api-rtos_perf_on_scheduler_start"></a>

#### rtos_perf_on_scheduler_start

```c
void rtos_perf_on_scheduler_start(void);
```

- 分类：internal-kernel-hook。
- 参数：无参数。
- 上下文：仅调度器首次启动协议。
- 阻塞：不阻塞。
- 返回/副作用：void；初始化计时窗口、累计系统计数与快速缓存，不清任务注册表。
- 生命周期/边界：不能在运行中用作通用reset。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_perf.h)；[实现](../BitRTOS/Services/rtos_perf.c)。

### USB逐项契约

<a id="api-rtos_usb_timeout_ticks"></a>

#### rtos_usb_timeout_ticks

```c
static inline rtos_tick_t rtos_usb_timeout_ticks(uint32_t ms)
```

- 分类：conversion-inline。
- 参数：ms：uint32毫秒，0不等待，0xffffffff永久。
- 上下文：纯整数换算，任意上下文；仅USB开启时声明。
- 阻塞：不等待。
- 返回/副作用：永久值原样返回；其他值用64位乘法向上取整为tick，有限结果钳位到0x7fffffff。
- 生命周期/边界：返回值用于内核tick API；它不会等待或操作硬件。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/Core/Inc/rtos_usb.h)。

<a id="api-rtos_usb_sem_create"></a>

#### rtos_usb_sem_create

```c
rtos_usb_sem_t *rtos_usb_sem_create(uint32_t init_count, uint32_t max_count);
```

- 分类：osal-adapter。
- 参数：init_count：初始计数；max_count：请求上限。
- 上下文：OSAL资源封装；启动/Thread或合法syscall ISR，池分配路径仅断言检查IRQ门槛。
- 阻塞：不等待，扫描固定sem池。
- 返回/副作用：max_count先提高至至少1且至少init_count；池满/底层初始化失败返回NULL，成功返回池内句柄。
- 生命周期/边界：先usb_init；返回值借用静态池槽，不可heap_free。没有句柄代次，不得跨delete保留旧指针。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_sem_delete"></a>

#### rtos_usb_sem_delete

```c
void rtos_usb_sem_delete(rtos_usb_sem_t *sem);
```

- 分类：osal-adapter。
- 参数：sem：本USB池中有效句柄，可NULL。
- 上下文：启动/Thread或合法syscall ISR，依赖底层sem_deinit契约。
- 阻塞：不等待，唤醒底层等待者。
- 返回/副作用：void；NULL无操作；否则调用sem_deinit并将in_use清0，丢弃底层返回值。
- 生命周期/边界：须停止新访问并保证旧调用不再使用同址句柄后复用；没有池成员/代次校验。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_sem_take"></a>

#### rtos_usb_sem_take

```c
rtos_status_t rtos_usb_sem_take(rtos_usb_sem_t *sem, rtos_tick_t timeout);
```

- 分类：osal-adapter。
- 参数：sem：有效句柄；timeout：tick，含NO_WAIT/WAIT_FOREVER。
- 上下文：Thread或合法syscall ISR；ISR必须timeout=0。
- 阻塞：可等待底层sem；阻塞条件与限制继承sem_take。
- 返回/副作用：sem=NULL为NULL错误；否则原样返回sem_take状态，不映射CherryUSB错误。
- 生命周期/边界：句柄及内部sem覆盖整个调用；删除会中止等待，不能先归还槽再继续用旧指针。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_sem_give"></a>

#### rtos_usb_sem_give

```c
rtos_status_t rtos_usb_sem_give(rtos_usb_sem_t *sem);
```

- 分类：osal-adapter。
- 参数：sem：有效句柄。
- 上下文：Thread或合法syscall ISR。
- 阻塞：不等待。
- 返回/副作用：sem=NULL为NULL错误；其他为sem_give状态，包含饱和/未初始化等拒绝。
- 生命周期/边界：不负责管理调用者的data或任务生命周期。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_sem_reset"></a>

#### rtos_usb_sem_reset

```c
void rtos_usb_sem_reset(rtos_usb_sem_t *sem);
```

- 分类：osal-adapter。
- 参数：sem：有效句柄，可NULL。
- 上下文：Thread或合法syscall ISR，断言守卫。
- 阻塞：不等待，临界区只清内部count。
- 返回/副作用：void；NULL无操作；不唤醒、不摘除现有等待者，也不重初始化对象。
- 生命周期/边界：已授予等待者的令牌不由此撤销；不能把它解释为广播取消。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_mutex_create"></a>

#### rtos_usb_mutex_create

```c
rtos_usb_mutex_t *rtos_usb_mutex_create(void);
```

- 分类：osal-adapter。
- 参数：无参数。
- 上下文：Thread/启动阶段或合法syscall ISR；池分配和底层mutex_init只有ISR优先级断言，没有运行时ISR拒绝分支，断言关闭后不替用户过滤非法IRQ。生命周期管理建议由Thread协调；创建可在合法ISR调用不表示take/give也可在ISR调用。
- 阻塞：不等待，扫描静态mutex池。
- 返回/副作用：池满或mutex_init非OK返回NULL，失败释放预留槽，成功返回句柄。
- 生命周期/边界：需usb_init；不得直接free或修改in_use。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_mutex_delete"></a>

#### rtos_usb_mutex_delete

```c
void rtos_usb_mutex_delete(rtos_usb_mutex_t *mutex);
```

- 分类：osal-adapter。
- 参数：mutex：有效池句柄，可NULL。
- 上下文：Thread/合法syscall ISR；底层mutex_deinit仅执行RTOS_ASSERT_ISR_OK，没有运行时ISR拒绝分支。断言关闭后不替用户过滤非法IRQ优先级。生命周期管理建议由Thread协调。
- 阻塞：不等待。
- 返回/副作用：NULL无操作；否则调用mutex_deinit、清in_use，忽略底层错误。
- 生命周期/边界：销毁须由生命周期管理者协调；即使在合法ISR中调用，此void包装也不报告失败或确认所有并发使用者已结束。归还静态池槽前必须结束旧句柄的并发访问。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_mutex_take"></a>

#### rtos_usb_mutex_take

```c
rtos_status_t rtos_usb_mutex_take(rtos_usb_mutex_t *mutex);
```

- 分类：osal-adapter。
- 参数：mutex：有效池句柄。
- 上下文：Thread，ISR由底层mutex_take拒绝。
- 阻塞：永久等待RTOS_WAIT_FOREVER，不能在外层临界区或服务依赖环中调用。
- 返回/副作用：NULL为NULL错误；其他原样返回底层mutex_take结果。
- 生命周期/边界：递归、继承、删除中止语义同内核mutex；取得成功后由所有者give。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_mutex_give"></a>

#### rtos_usb_mutex_give

```c
rtos_status_t rtos_usb_mutex_give(rtos_usb_mutex_t *mutex);
```

- 分类：osal-adapter。
- 参数：mutex：有效池句柄，当前任务应为所有者。
- 上下文：Thread；ISR由底层拒绝。
- 阻塞：不等待。
- 返回/副作用：NULL为NULL错误；其他原样返回mutex_give状态。
- 生命周期/边界：释放一次递归层级；并不注销对象。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_mq_create"></a>

#### rtos_usb_mq_create

```c
rtos_usb_mq_t *rtos_usb_mq_create(uint32_t max_msgs);
```

- 分类：osal-adapter。
- 参数：max_msgs：1..RTOS_CONFIG_USB_MQ_DEPTH条。
- 上下文：启动/Thread或合法syscall ISR，受底层queue_init契约约束。
- 阻塞：不等待，扫描固定mq池。
- 返回/副作用：0/超过内嵌深度/池满/queue_init失败返回NULL；成功返回句柄。
- 生命周期/边界：元素固定为uintptr_t，内嵌storage；存的是事件值/指针数值，不拥有指向的数据。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_mq_delete"></a>

#### rtos_usb_mq_delete

```c
void rtos_usb_mq_delete(rtos_usb_mq_t *mq);
```

- 分类：osal-adapter。
- 参数：mq：有效池句柄，可NULL。
- 上下文：启动/Thread或合法syscall ISR，继承queue_deinit契约。
- 阻塞：不等待。
- 返回/副作用：NULL无操作；否则queue_deinit后清in_use，丢弃底层状态。
- 生命周期/边界：先停止访问；排队指针值不会被自动free，槽复用不识别旧裸句柄。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_mq_send"></a>

#### rtos_usb_mq_send

```c
rtos_status_t rtos_usb_mq_send(rtos_usb_mq_t *mq, uintptr_t addr, rtos_tick_t timeout);
```

- 分类：osal-adapter。
- 参数：mq：有效句柄；addr：按值复制的uintptr_t；timeout：tick。
- 上下文：Thread或合法syscall ISR；ISR必须timeout=0。
- 阻塞：满队列且非0 timeout可等待；继承queue_send。
- 返回/副作用：NULL句柄为NULL错误；其他原样返回底层queue_send状态。
- 生命周期/边界：函数把addr局部值交给同步queue_send，整个调用期间有效；addr指向的外部数据寿命仍由业务管理。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_mq_recv"></a>

#### rtos_usb_mq_recv

```c
rtos_status_t rtos_usb_mq_recv(rtos_usb_mq_t *mq, uintptr_t *addr, rtos_tick_t timeout);
```

- 分类：osal-adapter。
- 参数：mq：有效句柄；addr：可写uintptr_t输出，非NULL；timeout：tick。
- 上下文：Thread或合法syscall ISR；ISR必须timeout=0。
- 阻塞：空队列且非0 timeout可等待。
- 返回/副作用：mq/addr任一NULL为NULL错误；其他原样返回queue_recv结果。
- 生命周期/边界：成功只复制一个uintptr_t；失败不应使用未完成输出，指针数值不带所有权协议。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_thread_create"></a>

#### rtos_usb_thread_create

```c
rtos_usb_thread_t *rtos_usb_thread_create(const char *name, uint32_t stack_size, rtos_prio_t prio, rtos_task_func_t entry, void *arg);
```

- 分类：osal-adapter。
- 参数：name：可NULL名字，底层复制到TCB；stack_size：32位字数；prio：小值优先；entry：非NULL void(*)(void*)；arg：借用入口参数。
- 上下文：仅Thread/启动，底层task_create_static运行时拒绝ISR；优先级过大被钳位至最低。
- 阻塞：不等待，扫描线程池；可能回收已DELETED且不是current的旧静态槽。
- 返回/副作用：entry=NULL/池满/底层创建失败返回NULL；stack_size为0或过大用内嵌上限，再抬到MINIMAL；成功返回池内TCB/栈句柄。
- 生命周期/边界：使用静态 TCB 和栈，arg 必须覆盖任务使用期。启用 USB 时，若 `RTOS_CONFIG_USB_THREAD_STACK_SIZE` 小于 `RTOS_CONFIG_MINIMAL_STACK_SIZE`，编译会报错。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_thread_delete"></a>

#### rtos_usb_thread_delete

```c
void rtos_usb_thread_delete(rtos_usb_thread_t *thread);
```

- 分类：osal-adapter。
- 参数：thread：有效句柄；NULL表示删除当前任务。
- 上下文：仅Thread；运行时ISR调用直接无操作。
- 阻塞：不等待；自删除会切换且通常不返回到调用点。
- 返回/副作用：void；外部删除预留in_use=2，底层OK才清槽，失败恢复1；自删槽延迟到不再为current时由分配者回收。
- 生命周期/边界：不能立刻复用自删任务的栈；返回入口也走内核删除。无状态返回的包装不能当删除成功确认。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_thread_schedule_other"></a>

#### rtos_usb_thread_schedule_other

```c
void rtos_usb_thread_schedule_other(void);
```

- 分类：osal-adapter。
- 参数：无参数。
- 上下文：运行中的Thread；依赖当前有效任务、task_set_priority/yield；不用于ISR。
- 阻塞：会主动让出CPU，其他任务可运行。
- 返回/副作用：无当前任务时无操作；否则保存当前基础优先级，将基础值设到最低，yield 后再恢复保存值，忽略各返回状态。
- 生命周期/边界：互斥锁继承仍决定让步期间的有效优先级，低优先级任务能否运行取决于当前继承与就绪状态。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_timer_create"></a>

#### rtos_usb_timer_create

```c
rtos_usb_timer_t *rtos_usb_timer_create(const char *name, uint32_t ms, rtos_timer_cb_t cb, void *arg, bool is_periodic);
```

- 分类：osal-adapter。
- 参数：name：借用名字；ms：周期毫秒，转换后须1..0x7fffffff tick；cb：非NULL回调；arg：借用参数；is_periodic：true周期/false单次。
- 上下文：Thread/启动或合法syscall ISR，继承timer_create；先有可用timer服务。
- 阻塞：不等待；扫描USB timer池，碰到仍活跃/回调的异步删除槽会尝试后续槽。
- 返回/副作用：NULL cb/无槽/转换后周期非法/其他创建失败为NULL；成功返回内部timer句柄。ms=0或永久值不是合法周期。
- 生命周期/边界：内部timer占静态槽；参数及对象遵守异步timer生命周期，无普通heap释放。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_timer_delete"></a>

#### rtos_usb_timer_delete

```c
void rtos_usb_timer_delete(rtos_usb_timer_t *timer);
```

- 分类：osal-adapter。
- 参数：timer：有效句柄，可NULL。
- 上下文：同delete_checked。
- 阻塞：同delete_checked。
- 返回/副作用：void，丢弃delete_checked结果；NULL无操作。
- 生命周期/边界：void返回不能判断删除是否接纳，需检查结果时用checked。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_timer_delete_checked"></a>

#### rtos_usb_timer_delete_checked

```c
rtos_status_t rtos_usb_timer_delete_checked(rtos_usb_timer_t *timer);
```

- 分类：osal-adapter。
- 参数：timer：有效USB timer句柄，非NULL。
- 上下文：Thread或合法syscall ISR；服务回调中就地。
- 阻塞：普通Thread命令投递最多100 tick，ISR0。
- 返回/副作用：NULL为NULL错误；透传timer_delete状态，仅OK时清in_use，投递失败保留槽。
- 生命周期/边界：OK仍是异步接受；旧timer对象存储永久在静态池，下一次create有活跃/回调查重和代次检查。旧业务句柄仍不可复用。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_timer_start"></a>

#### rtos_usb_timer_start

```c
void rtos_usb_timer_start(rtos_usb_timer_t *timer);
```

- 分类：osal-adapter。
- 参数：timer：有效句柄，可NULL。
- 上下文：同内核timer_start。
- 阻塞：普通Thread最多100 tick投递；ISR0；服务就地。
- 返回/副作用：NULL无操作，其他忽略timer_start状态。
- 生命周期/边界：无法由void返回判断命令是否接纳，不能以此作为开始计时确认。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_timer_stop"></a>

#### rtos_usb_timer_stop

```c
void rtos_usb_timer_stop(rtos_usb_timer_t *timer);
```

- 分类：osal-adapter。
- 参数：timer：有效句柄，可NULL。
- 上下文：同内核timer_stop。
- 阻塞：普通Thread最多100 tick投递；ISR0；服务就地。
- 返回/副作用：NULL无操作，其他忽略timer_stop状态。
- 生命周期/边界：不表示回调已结束，不能凭返回释放arg。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_init"></a>

#### rtos_usb_init

```c
rtos_status_t rtos_usb_init(void);
```

- 分类：application。
- 参数：无参数；调用前已完成rtos_init。
- 上下文：Thread；建议在启动调度器和启用USB中断之前初始化。ISR返回ISR错误。
- 阻塞：不等待；首次调用在临界区内清理对象池和ISR映射，并初始化小/大块池。
- 返回/副作用：首次成功返回OK，内存池初始化错误按原状态返回。成功后再次调用返回ALREADY，保留既有句柄、分配和IRQ映射。
- 生命周期/边界：初始化成功后才可发布USB对象、启动协议和启用对应IRQ。初始化不创建协议任务，也不代表设备枚举成功。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_register_isr"></a>

#### rtos_usb_register_isr

```c
rtos_status_t rtos_usb_register_isr(uint32_t irqn, rtos_usb_isr_handler_t handler, void *arg);
```

- 分类：application。
- 参数：irqn：映射键，通常CMSIS外部IRQ编号；handler：非NULL void(*)(void*)；arg：原样借用参数。
- 上下文：启动/Thread或合法syscall ISR；断言守卫。
- 阻塞：不等待，临界区扫描固定表。
- 返回/副作用：handler=NULL为NULL错误；同irqn替换handler/arg为OK；新键有槽OK、表满NO_MEM，不改NVIC。
- 生命周期/边界：handler/arg在映射使用期间及已取快照的分发结束前有效。应用自己配置并使能NVIC，不能将编码阈值0x50当HAL逻辑优先级参数。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_irq_dispatch"></a>

#### rtos_usb_irq_dispatch

```c
void rtos_usb_irq_dispatch(uint32_t irqn);
```

- 分类：application。
- 参数：irqn：与register_isr相同映射键。
- 上下文：用于合法syscall USB IRQ入口，断言守卫；不在高优先级IRQ/NMI/HardFault调用。
- 阻塞：不等待。在短临界区扫描固定表并读取同一条记录的handler/arg，恢复进入前的中断屏蔽后执行回调。
- 返回/副作用：找到匹配项则调用快照中的handler(arg)，未注册为空操作；更高优先级的合法ISR可替换下一次分发使用的映射。
- 生命周期/边界：映射无公共注销API；运行期更新须和实际IRQ调用协调，不能让arg先销毁。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_malloc"></a>

#### rtos_usb_malloc

```c
void *rtos_usb_malloc(size_t size);
```

- 分类：application。
- 参数：size：size_t字节数。
- 上下文：启动/Thread或合法syscall ISR，继承mempool分配的临界区/断言约束。
- 阻塞：不等待。
- 返回/副作用：0或>512返回NULL；1..64只尝试64B小池，65..512只尝试512B大池；目标池满NULL，无跨池回退。
- 生命周期/边界：先usb_init；返回只保证本池当前对齐(4B配置)，不要推断任意DMA/缓存属性。USB堆与rtos_heap/libc malloc独立，必须配对usb_free。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_free"></a>

#### rtos_usb_free

```c
void rtos_usb_free(void *ptr);
```

- 分类：application。
- 参数：ptr：usb_malloc返回的仍有效块，可NULL。
- 上下文：Thread或合法syscall ISR；实际落入mempool_free后检查优先级契约。
- 阻塞：不等待；mempool_free可能扫描空闲链检查重复归还。
- 返回/副作用：void；NULL/不在两个USB堆范围内无操作；范围内调用mempool_free但忽略其错误。
- 生命周期/边界：不擦除内容，不撤销旧裸指针；切勿将任意地址或已复用旧指针交给此接口。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_msleep"></a>

#### rtos_usb_msleep

```c
void rtos_usb_msleep(uint32_t ms);
```

- 分类：application。
- 参数：ms：毫秒，0与永久值由timeout_ticks转换。
- 上下文：仅Thread；函数自身没有显式ISR拒绝，依赖task_delay的上下文处理。
- 阻塞：通过task_delay等待tick，0为让步语义。
- 返回/副作用：void，不提供睡眠实际时长或失败状态。
- 生命周期/边界：不用于硬实时微秒延时；不在外层临界区或调度挂起中请求阻塞。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-rtos_usb_cdc_init"></a>

#### rtos_usb_cdc_init

```c
rtos_status_t rtos_usb_cdc_init(uint8_t busid, uintptr_t reg_base);
```

- 分类：application。
- 参数：busid：0..CONFIG_USBDEV_MAX_BUS-1；reg_base：真实DWC2控制器寄存器基址。
- 上下文：启动Thread，usb_init之后、rtos_start之前；不是纯软件构造，初始化可能立即触发USB IRQ。
- 阻塞：不等待业务数据。初始化可创建 MSC 等服务资源。DWC2 复位、模式切换和 FIFO 清空有轮询次数上限，模式切换最多调用 10 次板级延时。实际耗时依赖板级实现。
- 返回/副作用：总线越界返回 PARAM，已初始化返回 ALREADY。CDC/HID 同步对象或 MSC 队列、线程不足时，回收本次资源并在控制器启动前返回 NO_MEM。控制器初始化失败时执行反初始化及回收并返回 PARAM。成功返回 OK。
- 生命周期/边界：默认 CDC、MSC、HID 组合消耗 4 个信号量、2 个互斥锁、1 个 MSC 队列和 1 个 MSC 线程。MSC 先创建队列，后创建线程。控制器启动失败时先停止类线程，再归还其队列及设备同步对象。分配失败后释放池容量即可重试。外设供电、时钟、GPIO、NVIC 和寄存器基址有效性由板级负责。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-rtos_usb_cdc_isr"></a>

#### rtos_usb_cdc_isr

```c
void rtos_usb_cdc_isr(uint8_t busid);
```

- 分类：application。
- 参数：busid：有效总线ID。
- 上下文：合法syscall USB IRQ入口；越界直接返回，正常路径断言检查优先级。
- 阻塞：不等待，转发USBD_IRQHandler。
- 返回/副作用：void；与ST glue提供的IRQ入口/注册分发方案择一接入，不能重复派发一次IRQ。
- 生命周期/边界：控制器已初始化且寄存器可访问；函数调用不证明真实USB线缆/主机互通。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-rtos_usb_cdc_is_connected"></a>

#### rtos_usb_cdc_is_connected

```c
bool rtos_usb_cdc_is_connected(uint8_t busid);
```

- 分类：application。
- 参数：busid：总线ID。
- 上下文：只读软件标志，Thread/ISR可读；不等待，无锁。
- 阻塞：不等待。
- 返回/副作用：busid越界false；否则返回connected。该标志在CONFIGURED事件设true，RESET、DISCONNECTED、DECONFIGURED设false。
- 生命周期/边界：不是主机已打开串口/DTR断言的保证，也不证明下一次传输必成功；它是瞬时状态。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-rtos_usb_cdc_write"></a>

#### rtos_usb_cdc_write

```c
int rtos_usb_cdc_write(uint8_t busid, const uint8_t *data, uint32_t len, uint32_t timeout_ms);
```

- 分类：application。
- 参数：busid：已初始化总线；data：len字节稳定只读输入；len：>0字节数，实际范围建议<=INT_MAX以匹配int结果；timeout_ms：毫秒，0不等待、0xffffffff永久。
- 上下文：仅Thread；运行时检测ISR并返回0。
- 阻塞：一个总tick预算覆盖TX互斥锁、旧传输完成和全部分块；0预算仍可启动一次空闲传输，但不能保证同步完成。
- 返回/副作用：越界/NULL/len0/ISR/未连接为0；其他返回已完成块的总字节数，可短写。驱动拒绝补发ZLP时，写任务立即结束当前块的等待，仅统计此前已完成的块。
- 生命周期/边界：每块先复制进独立内部 TX 缓存，返回后不会继续读取用户 data。超时已提交的当前块可能仍发送，且不计入返回的已完成字节。发送者在等待互斥锁前绑定会话，断开、总线复位、取消配置和重新配置后旧写者不能向新会话提交数据。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-rtos_usb_cdc_read"></a>

#### rtos_usb_cdc_read

```c
int rtos_usb_cdc_read(uint8_t busid, uint8_t *buf, uint32_t len, uint32_t timeout_ms);
```

- 分类：application。
- 参数：busid：已初始化总线；buf：至少len字节可写；len：>0最大接收字节；timeout_ms：毫秒，0不等待、0xffffffff永久。
- 上下文：公共使用契约为Thread；实现仅断言检查syscall优先级，没有统一ISR拒绝，不能据偶然有数据路径推断可在ISR等待。
- 阻塞：RX 为空且连接时，在信号量临界区内核对读操作的会话号后登记等待，使用总预算。临界区内最多两次 `memcpy` 读取环形数据。接收通知使用二值信号量，读后若仍有字节，通知下一位等待读者。没有字节预留、包边界或读者公平性保证。
- 返回/副作用：非法 busid、NULL、len 为 0、未连接且无数据、超时或会话改变均返回 0，且保持 buf。成功会消费最多 len 字节。
- 生命周期/边界：断开、总线复位、取消配置和重新配置取消全部当前读等待，包括永久等待。旧调用不能读取新会话数据。物理断开后新发起的 CDC 读仍可取走尚存的入环字节，取消配置则清空接收环。多个读者竞争消费数据。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-rtos_usb_cdc_available"></a>

#### rtos_usb_cdc_available

```c
uint32_t rtos_usb_cdc_available(uint8_t busid);
```

- 分类：application。
- 参数：busid：总线ID。
- 上下文：Thread或合法syscall ISR，断言守卫。
- 阻塞：不等待，临界区快照head/tail。
- 返回/副作用：越界返回0；否则返回当前RX已缓存字节数。
- 生命周期/边界：只是观察，不预留字节；并发读者可能先消费，不能按先前数量保证下一次read。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-rtos_usb_cdc_flush_rx"></a>

#### rtos_usb_cdc_flush_rx

```c
void rtos_usb_cdc_flush_rx(uint8_t busid);
```

- 分类：application。
- 参数：busid：总线ID。
- 上下文：Thread或合法syscall ISR，断言守卫。
- 阻塞：不等待，临界区将tail推进到head。
- 返回/副作用：越界无操作。丢弃尚未读取的 RX 字节，同一临界区内清除未消费的接收通知，保留等待者和 OUT 接收。
- 生命周期/边界：不是发送flush、不是断开连接，也不影响将来收到的数据。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-rtos_usb_msc_get_stats"></a>

#### rtos_usb_msc_get_stats

```c
void rtos_usb_msc_get_stats(uint8_t busid, uint32_t *reads, uint32_t *writes);
```

- 分类：application。
- 参数：busid：当前被忽略，实际后端为一份全局RAM盘；reads/writes：可NULL，否则可写uint32_t输出。
- 上下文：仅普通观测；只读32位volatile累计值，不取临界区，任务/ISR读取不是双字段原子快照。
- 阻塞：不等待。
- 返回/副作用：void；MSC启用时分别写累计读/写扇区数；MSC关闭时非NULL输出写0。
- 生命周期/边界：单位是512字节扇区，累计uint32会回绕；不表示主机文件系统提交或物理持久化成功。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_msc.c)。

<a id="api-rtos_usb_hid_write"></a>

#### rtos_usb_hid_write

```c
int rtos_usb_hid_write(uint8_t busid, const uint8_t *data, uint32_t len, uint32_t timeout_ms);
```

- 分类：application。
- 参数：busid：已初始化总线；data：至少min(len,64)字节只读输入；len：>0字节，最大截断64；timeout_ms：毫秒，0或永久同CDC。
- 上下文：HID开启时仅Thread，ISR运行时返回0。
- 阻塞：总预算覆盖TX互斥、旧传输等待与本次完成等待。
- 返回/副作用：非法输入/未连接/超时/底层失败为0，成功返回截断后的实际长度；HID关闭时固定0，不读data。
- 生命周期/边界：数据复制到内部 HID TX 缓存后提交。超时已提交的数据可能仍在途，用户 data 在返回后可复用。发送者在等待互斥锁前绑定会话，断开、总线复位、取消配置和重新配置后旧写者不能向新会话提交报告。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-rtos_usb_hid_read"></a>

#### rtos_usb_hid_read

```c
int rtos_usb_hid_read(uint8_t busid, uint8_t *buf, uint32_t len, uint32_t timeout_ms);
```

- 分类：application。
- 参数：busid：已初始化总线；buf：至少len字节可写；len：>0最大读取量；timeout_ms：毫秒。
- 上下文：公共使用契约为Thread；实现为syscall优先级断言，不保证一律拒绝ISR。
- 阻塞：无报告且连接时，在信号量临界区内核对读操作的会话号后登记等待，使用总预算。有报告时临界区复制。
- 返回/副作用：非法输入、未连接且无数据、超时或会话改变均返回 0，且保持 buf。成功复制最多 len 字节并清空报告槽。HID 关闭固定返回 0。
- 生命周期/边界：单报告槽，新报告在旧报告待读期间会丢弃。断开、总线复位、取消配置和重新配置清空待收报告并取消全部当前读等待，包括永久等待。旧调用不能读取新会话报告。
- 源码：[声明](../BitRTOS/Core/Inc/rtos_usb.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。


### CherryUSB配置宏

[usb_config.h](../BitRTOS/Core/Inc/usb_config.h)是编译配置，不是额外运行时API。
以下数值是本基线默认值，除显式固定定义外均使用ifndef，可由先前定义覆盖；头文件不会完成板级时钟/引脚/缓存配置。

| 宏 | 默认与实际约束 |
|---|---|
| USB_OSAL_WAITING_FOREVER | 0xffffffff，CherryUSB等待参数的永久值，单位体系为毫秒 |
| RTOS_CONFIG_USB_VID / RTOS_CONFIG_USB_PID | 0x0483 / 0x5740，设备描述符标识，不保证主机驱动安装 |
| RTOS_CONFIG_USB_CDC_RX_BUF_SIZE | 默认512字节，至少为EP_OUT缓冲大小。保留一个空位。二次幂使用计数和掩码，其他容量使用环内位置和环形距离 |
| RTOS_CONFIG_USB_CDC_EP_OUT_BUF_SIZE | 64字节端点OUT缓存，调用者移植须与控制器/MPS匹配 |
| RTOS_CONFIG_USB_CDC_TX_BUF_SIZE | 512字节内部TX分块缓存；目标需正值且适配端点，头部仅对RX/OUT大小关系执行#error |
| CONFIG_USB_DBG_LEVEL | USB_DBG_INFO，CherryUSB日志级别，由其日志头解释 |
| CONFIG_USB_ALIGN_SIZE | 4字节，仅对齐，不能推出CPU缓存一致性 |
| USB_NOCACHE_RAM_SECTION | 空属性，默认没有专用非缓存段/MPU配置 |
| CONFIG_USB_MEMPOOL_MAX_BLOCK_COUNT | 16，CherryUSB自身内存池约束，区别于rtos_mempool |
| CONFIG_USBDEV_MAX_BUS | 1，设备数组容量；当前F446端点/FIFO实现仍按单控制器集成 |
| CONFIG_USBDEV_REQUEST_BUFFER_LEN | 512字节，EP0请求缓存 |
| CONFIG_USBDEV_EP0_PRIO | RTOS_CONFIG_USB_THREAD_PRIORITY；实际EP0_THREAD未默认定义 |
| CONFIG_USBDEV_EP0_STACKSIZE | USB_THREAD_STACK_SIZE*4字节，CherryUSB侧单位 |
| CONFIG_USBDEV_EP_NUM | 8，协议栈端点数组参数，不代表F446有8个硬件端点 |
| CONFIG_USBDEV_MSC_MAX_LUN | 1，仅USB及MSC开启时默认定义 |
| CONFIG_USBDEV_MSC_MAX_BUFSIZE | 512字节MSC缓存，USB及MSC开启时 |
| CONFIG_USBDEV_MSC_THREAD | USB及MSC开启时直接定义为存在宏，MSC工作在线程上下文 |
| CONFIG_USBDEV_MSC_STACKSIZE | USB_THREAD_STACK_SIZE*4字节 |
| CONFIG_USBDEV_MSC_PRIO | USB_THREAD_PRIORITY |
| CONFIG_USBDEV_MSC_MANUFACTURER_STRING | RTOS；SCSI字段最多8字符 |
| CONFIG_USBDEV_MSC_PRODUCT_STRING | RAM Disk；字段最多16字符 |
| CONFIG_USBDEV_MSC_VERSION_STRING | 1.00；字段最多4字符 |
| CONFIG_USB_DWC2_CUSTOM_FIFO | USB开启时定义为存在宏，绑定本文F446的FIFO回调 |
| CONFIG_USB_HS | 本头仅注释建议，没有默认定义；不能把它视作当前已启用/已验证高速 |
| CONFIG_USBHOST_MAX_RHPORTS | HOST_MODE开启时默认1 |
| CONFIG_USBHOST_MAX_EXTHUBS | HOST_MODE开启时默认1 |
| CONFIG_USBHOST_MAX_EHPORTS | HOST_MODE开启时默认4 |
| CONFIG_USBHOST_MAX_INTERFACES | HOST_MODE开启时默认8 |
| CONFIG_USBHOST_MAX_INTF_ALTSETTINGS | HOST_MODE开启时默认2 |
| CONFIG_USBHOST_MAX_ENDPOINTS | HOST_MODE开启时默认4 |
| CONFIG_USBHOST_PSC_PRIO | HOST_MODE开启时默认USB_THREAD_PRIORITY |
| CONFIG_USBHOST_PSC_STACKSIZE | HOST_MODE开启时默认USB_THREAD_STACK_SIZE*4字节 |
| CONFIG_USBHOST_REQUEST_BUFFER_LEN | HOST_MODE开启时默认2048字节 |
| CONFIG_USBHOST_MAX_BUS | HOST_MODE开启时默认1；这些宏不构成当前项目完整host实现 |

<a id="api-CONFIG_USB_PRINTF"></a>

#### CONFIG_USB_PRINTF

~~~c
#define CONFIG_USB_PRINTF(...) printf(__VA_ARGS__)
~~~

- 分类：configuration-macro；ifndef允许覆盖，默认依赖stdio.h声明的printf。
- 参数：可变参数遵守printf格式与实参类型契约，不能把外部数据直接作为格式字符串。
- 上下文/阻塞：取决于项目stdio重定向，默认USART HAL输出可能阻塞；宏本身没有ISR、重入或时延保护。
- 返回/副作用：默认就是printf的int结果与输出副作用；不是RTOS错误码。配置覆盖后以替代实现为准。
- 生命周期/边界：调用期间格式字符串及指向的实参有效；不保证日志与其他任务输出原子交错。
- 源码：[定义](../BitRTOS/Core/Inc/usb_config.h)。

### CherryUSB OSAL桥接补充契约

以下接口由第三方[usb_osal.h](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)声明，
本RTOS在[rtos_usb_osal.c](../BitRTOS/USB/rtos_usb_osal.c)实现。它们是协议栈适配边界，
并非把所有rtos_usb_*返回值直接改名：0表示成功，TIMEOUT映射-USB_ERR_TIMEOUT，其余RTOS错误压缩为-1。
USE_USB=0时实现文件不产生这些外部定义，也没有对应OSAL存根，不能继续链接协议栈调用后声称USB关闭可用。
桥接层带错误日志的create包装按启动/Thread调用约定使用；其失败路径会执行USB_LOG_ERR，
当前printf重定向不保证ISR时延或重入安全，不能只凭底层池操作允许合法ISR就推广整个create包装。
该约束没有一套统一的运行时拒绝，实际执行者仍须遵守；give/非阻塞send等明确允许的ISR路径另见各项。

usb_osal_thread_t/sem_t/mutex_t/mq_t均为void*，须来自各自create且只能交给同族API；
void*不会检查混用类型。usb_thread_entry_t在本工程默认配置为void(*)(void*)，
usb_timer_handler_t为void(*)(void*)。struct usb_osal_timer的handler、argument、is_period、
timeout_ms、timer字段由create填写：最后一个字段指向USB静态定时器句柄，外层结构从USB堆分配。
回调实际接收argument，不是外层timer结构。调用方不能修改这些字段或把该结构用libc free释放。

<a id="api-usb_osal_thread_create"></a>

#### usb_osal_thread_create

```c
usb_osal_thread_t usb_osal_thread_create(const char *name, uint32_t stack_size, uint32_t prio, usb_thread_entry_t entry, void *args);
```

- 参数：name名字可NULL；stack_size字节；prio小值优先；entry非NULL入口；args借用参数。
- 上下文、阻塞、结果与寿命：Thread/启动；字节数向上取整为32位字，再交rtos_usb_thread_create，0用USB默认栈，过大最终截断；prio先钳位。成功返回void*句柄，失败NULL并可能输出日志。参数存储覆盖线程使用期。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_thread_create)。

<a id="api-usb_osal_thread_delete"></a>

#### usb_osal_thread_delete

```c
void usb_osal_thread_delete(usb_osal_thread_t thread);
```

- 参数：thread为本族句柄，可NULL表示当前任务。
- 上下文、阻塞、结果与寿命：上下文/自删延迟槽回收继承rtos_usb_thread_delete，void不反馈失败，不可继续访问被删线程对象。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_thread_delete)。

<a id="api-usb_osal_thread_schedule_other"></a>

#### usb_osal_thread_schedule_other

```c
void usb_osal_thread_schedule_other(void);
```

- 参数：无参数。
- 上下文、阻塞、结果与寿命：运行中的Thread让步，保存基础优先级、临时将基础值降到最低后恢复；其他任务能否运行取决于继承关系和就绪状态。仅限线程上下文。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_thread_schedule_other)。

<a id="api-usb_osal_sem_create"></a>

#### usb_osal_sem_create

```c
usb_osal_sem_t usb_osal_sem_create(uint32_t initial_count);
```

- 参数：initial_count为初始计数。
- 上下文、阻塞、结果与寿命：返回sem void*或NULL；通过rtos_usb_sem_create(initial_count,1)。实际底层会把max提高至initial_count，不能把initial_count>1仍称作严格二值信号量。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_sem_create)。

<a id="api-usb_osal_sem_create_counting"></a>

#### usb_osal_sem_create_counting

```c
usb_osal_sem_t usb_osal_sem_create_counting(uint32_t max_count);
```

- 参数：max_count为请求计数上限。
- 上下文、阻塞、结果与寿命：以初值0调用USB sem create，max=0会被提高为1，成功句柄或NULL；池生命周期同USB sem。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_sem_create)。

<a id="api-usb_osal_sem_delete"></a>

#### usb_osal_sem_delete

```c
void usb_osal_sem_delete(usb_osal_sem_t sem);
```

- 参数：sem为有效本族句柄，可NULL。
- 上下文、阻塞、结果与寿命：void；同USB sem delete，删除中止等待；调用者协调旧使用者及句柄复用。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_sem_delete)。

<a id="api-usb_osal_sem_take"></a>

#### usb_osal_sem_take

```c
int usb_osal_sem_take(usb_osal_sem_t sem, uint32_t timeout);
```

- 参数：sem非NULL有效句柄；timeout为毫秒，0不等、0xffffffff永久。
- 上下文、阻塞、结果与寿命：Thread可等待；合法syscall ISR仅timeout=0。NULL为-1；换算tick后调用take，0成功、-USB_ERR_TIMEOUT超时、其他-1。整个调用期间句柄有效。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_sem_take)。

<a id="api-usb_osal_sem_give"></a>

#### usb_osal_sem_give

```c
int usb_osal_sem_give(usb_osal_sem_t sem);
```

- 参数：sem为有效句柄。
- 上下文、阻塞、结果与寿命：任务/合法syscall ISR非阻塞；NULL=-1，底层状态经OSAL压缩。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_sem_give)。

<a id="api-usb_osal_sem_reset"></a>

#### usb_osal_sem_reset

```c
void usb_osal_sem_reset(usb_osal_sem_t sem);
```

- 参数：sem有效或NULL。
- 上下文、阻塞、结果与寿命：仅清可用计数，不唤醒/取消已排队等待者；void，其他上下文限制同USB sem reset。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_sem_reset)。

<a id="api-usb_osal_mutex_create"></a>

#### usb_osal_mutex_create

```c
usb_osal_mutex_t usb_osal_mutex_create(void);
```

- 参数：无参数。
- 上下文、阻塞、结果与寿命：建议Thread/启动创建，非阻塞，返回mutex void*或NULL。底层支持合法syscall ISR创建且没有运行时ISR拒绝；但本包装失败时可能输出日志，日志路径未提供通用ISR安全保证，不能据此承诺整个包装在ISR中可安全使用。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_mutex_create)。

<a id="api-usb_osal_mutex_delete"></a>

#### usb_osal_mutex_delete

```c
void usb_osal_mutex_delete(usb_osal_mutex_t mutex);
```

- 参数：mutex为有效本族句柄，可NULL。
- 上下文、阻塞、结果与寿命：Thread/合法syscall ISR，非阻塞；底层仅有ISR优先级断言，没有运行时ISR拒绝，断言关闭后非法IRQ不会被过滤。生命周期管理建议由Thread协调；void返回不能作为并发用户已结束的确认。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_mutex_delete)。

<a id="api-usb_osal_mutex_take"></a>

#### usb_osal_mutex_take

```c
int usb_osal_mutex_take(usb_osal_mutex_t mutex);
```

- 参数：mutex为有效句柄。
- 上下文、阻塞、结果与寿命：Thread永久等待，NULL=-1；其他状态压缩为OSAL值，不可用于ISR或外层临界区。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_mutex_take)。

<a id="api-usb_osal_mutex_give"></a>

#### usb_osal_mutex_give

```c
int usb_osal_mutex_give(usb_osal_mutex_t mutex);
```

- 参数：mutex为当前任务拥有的有效句柄。
- 上下文、阻塞、结果与寿命：Thread非阻塞，NULL=-1；所有权/递归层数及错误同底层，结果经OSAL映射。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_mutex_give)。

<a id="api-usb_osal_mq_create"></a>

#### usb_osal_mq_create

```c
usb_osal_mq_t usb_osal_mq_create(uint32_t max_msgs);
```

- 参数：max_msgs为1..USB_MQ_DEPTH条。
- 上下文、阻塞、结果与寿命：返回uintptr_t元素队列句柄或NULL；创建失败可能输出日志，缓冲内嵌不动态分配。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_mq_create)。

<a id="api-usb_osal_mq_delete"></a>

#### usb_osal_mq_delete

```c
void usb_osal_mq_delete(usb_osal_mq_t mq);
```

- 参数：mq为有效本族句柄，可NULL。
- 上下文、阻塞、结果与寿命：void注销队列并归还静态槽；不会自动释放队列中uintptr_t指向的数据。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_mq_delete)。

<a id="api-usb_osal_mq_send"></a>

#### usb_osal_mq_send

```c
int usb_osal_mq_send(usb_osal_mq_t mq, uintptr_t addr);
```

- 参数：mq有效句柄；addr为事件数值或指针数值。
- 上下文、阻塞、结果与寿命：Thread自动永久等待，合法syscall ISR自动NO_WAIT；NULL=-1，其他结果经OSAL映射。只复制uintptr_t，不复制其指向载荷。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_mq_send)。

<a id="api-usb_osal_mq_recv"></a>

#### usb_osal_mq_recv

```c
int usb_osal_mq_recv(usb_osal_mq_t mq, uintptr_t *addr, uint32_t timeout);
```

- 参数：mq有效；addr为可写uintptr_t*，非NULL；timeout毫秒。
- 上下文、阻塞、结果与寿命：NULL参数=-1；Thread可等待，合法syscall ISR仅timeout=0；转换tick调用recv，映射0/超时/其他错误；输出寿命覆盖整个调用。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_mq_recv)。

<a id="api-usb_osal_timer_create"></a>

#### usb_osal_timer_create

```c
struct usb_osal_timer *usb_osal_timer_create(const char *name, uint32_t timeout_ms, usb_timer_handler_t handler, void *argument, bool is_period);
```

- 参数：name借用名字；timeout_ms为正毫秒周期；handler非NULL回调；argument借用参数；is_period为周期标志。
- 上下文、阻塞、结果与寿命：先从USB堆申请外层结构，再申请USB定时器槽，失败回收本轮外层块并返回NULL；成功不自动启动。回调参数是argument，回调/外部参数寿命遵守异步定时器协议。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_timer_create)。

<a id="api-usb_osal_timer_delete"></a>

#### usb_osal_timer_delete

```c
void usb_osal_timer_delete(struct usb_osal_timer *timer);
```

- 参数：timer为有效外层结构，可NULL。
- 上下文、阻塞、结果与寿命：Thread/合法syscall ISR按timer删除协议；只有checked返回OK才释放外层USB堆块，否则保留；void无法反馈拒绝。handler只借用argument，不能在尚在执行回调期间释放业务参数。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_timer_delete_checked)。

<a id="api-usb_osal_timer_start"></a>

#### usb_osal_timer_start

```c
void usb_osal_timer_start(struct usb_osal_timer *timer);
```

- 参数：timer为有效外层结构，可NULL。
- 上下文、阻塞、结果与寿命：解引用timer字段后转USB timer start；可能等待100 tick命令投递，void丢弃状态；成功接纳与定时器已开始不是同一判据。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_timer_start)。

<a id="api-usb_osal_timer_stop"></a>

#### usb_osal_timer_stop

```c
void usb_osal_timer_stop(struct usb_osal_timer *timer);
```

- 参数：timer为有效外层结构，可NULL。
- 上下文、阻塞、结果与寿命：转USB timer stop，void不确认停止/回调结束，参数存储不能立即回收。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_timer_stop)。

<a id="api-usb_osal_enter_critical_section"></a>

#### usb_osal_enter_critical_section

```c
size_t usb_osal_enter_critical_section(void);
```

- 参数：无参数。
- 上下文、阻塞、结果与寿命：调用RTOS_PORT_ENTER_CRITICAL并固定返回size_t的0；Thread/合法syscall ISR，遵守端口嵌套及禁止阻塞约束；不用于NMI/HardFault。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-usb_osal_leave_critical_section"></a>

#### usb_osal_leave_critical_section

```c
void usb_osal_leave_critical_section(size_t flag);
```

- 参数：flag为对应enter返回值，当前实现忽略其数值。
- 上下文、阻塞、结果与寿命：配对调用RTOS_PORT_EXIT_CRITICAL，恢复靠端口最外层保存状态与嵌套计数；不能多退或跨不匹配生命周期退。void。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)。

<a id="api-usb_osal_msleep"></a>

#### usb_osal_msleep

```c
void usb_osal_msleep(uint32_t delay);
```

- 参数：delay为毫秒。
- 上下文、阻塞、结果与寿命：Thread；转USB msleep，不是忙等，也不是可在ISR调用的精确延时。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_msleep)。

<a id="api-usb_osal_malloc"></a>

#### usb_osal_malloc

```c
void *usb_osal_malloc(size_t size);
```

- 参数：size为字节数。
- 上下文、阻塞、结果与寿命：USB堆64/512两档，0或>512或指定池满返回NULL；合法syscall ISR约束同底层。只配对usb_osal_free/rtos_usb_free。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_malloc)。

<a id="api-usb_osal_free"></a>

#### usb_osal_free

```c
void usb_osal_free(void *ptr);
```

- 参数：ptr为USB堆有效块，可NULL。
- 上下文、阻塞、结果与寿命：同USB free，void不报告重复/非法归还，不能交回rtos_heap_free/libc free。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/common/usb_osal.h)；[实现](../BitRTOS/USB/rtos_usb_osal.c)；[底层完整契约](#api-rtos_usb_free)。

### USB驱动和介质回调补充

以下是已实现并由协议栈调用的适配入口，应用不应把它们当设备传输API调用。

<a id="api-dwc2_get_user_fifo_config"></a>

#### dwc2_get_user_fifo_config

```c
void dwc2_get_user_fifo_config(uint32_t reg_base, struct usb_dwc2_user_fifo_config *config);
```

- 参数：reg_base当前忽略；config为非NULL可写usb_dwc2_user_fifo_config输出。
- 上下文、返回与副作用：控制器初始化期间由DWC2驱动调用，不阻塞。填写RX=176个32位字、EP0/1/2/3/4/5 TX=16/64/16/16/16/16字，其他TX项清0。只适配当前F446 320字FIFO，不根据reg_base自动推导硬件容量。
- 寿命：驱动配置/缓冲在整个调用有效；这些函数不接管buffer或config存储。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/port/dwc2/usb_dwc2_param.h)；[实现](../BitRTOS/USB/rtos_usb_device.c)。

<a id="api-usbd_msc_get_cap"></a>

#### usbd_msc_get_cap

```c
void usbd_msc_get_cap(uint8_t busid, uint8_t lun, uint32_t *block_num, uint32_t *block_size);
```

- 参数：busid/lun忽略；block_num/block_size均须非NULL可写。
- 上下文、返回与副作用：USB+MSC启用时由类驱动调用，不阻塞；写全局RAM盘容量/512字节扇区大小，没有NULL保护。配置盘大小应为正的512倍数；实际#error只检查整除关系，不能将其描述成完整非空检查。
- 寿命：驱动配置/缓冲在整个调用有效；这些函数不接管buffer或config存储。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.h)；[实现](../BitRTOS/USB/rtos_usb_msc.c)。

<a id="api-usbd_msc_sector_read"></a>

#### usbd_msc_sector_read

```c
int usbd_msc_sector_read(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length);
```

- 参数：busid/lun忽略；sector起始扇区；buffer可写至少length字节；length为512倍数字节。
- 上下文、返回与副作用：默认MSC_THREAD服务上下文；非法起始扇区/NULL/非整扇区/超介质范围返回-1且不拷贝，成功memcpy到buffer、累计读扇区数并返回0。有效sector上length=0可成功。不是物理盘I/O。
- 寿命：驱动配置/缓冲在整个调用有效；这些函数不接管buffer或config存储。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.h)；[实现](../BitRTOS/USB/rtos_usb_msc.c)。

<a id="api-usbd_msc_sector_write"></a>

#### usbd_msc_sector_write

```c
int usbd_msc_sector_write(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length);
```

- 参数：busid/lun忽略；sector起始扇区；buffer可读至少length字节；length为512倍数字节。
- 上下文、返回与副作用：默认MSC_THREAD；只读配置固定-1且不读buffer；可写配置校验同read，成功memcpy到RAM盘、累计写扇区并0，非法-1。RAM盘断电丢失，不提供文件系统持久化提交。
- 寿命：驱动配置/缓冲在整个调用有效；这些函数不接管buffer或config存储。
- 源码：[声明](../BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.h)；[实现](../BitRTOS/USB/rtos_usb_msc.c)。

### 业务进度看门狗

每条业务链提供一个自然对齐的 `rtos_watchdog_t`，当前占 16 字节。用业务提交序号作为
进度证据。例如采集、计算、输出完成后才递增序号，单纯运行采集循环不能刷新时限。
若多条业务链共用一个序号，快通道可能掩盖停滞的通道。调用方应分别检测并汇总健康状态。

三个接口均可在任务和允许调用内核的中断中使用，通过本地临界区保护对象，不等待、不分配，
不保留外部指针。首次初始化前不要读取对象，最后一次访问返回后可由调用方回收。
不依赖软件定时器、系统 Tick 或后台任务。应用负责周期性检查和故障处置。
若监控线程也失去调度，需由独立硬件看门狗兜底。

所有调用都使用同一 32 位单调时基，允许同一时刻重复采样及跨零回绕。两次有效采样之间
最多经过 `INT32_MAX` 个单位。若时钟停走或间隔达到整圈，单凭 32 位读数无法判断。
时间戳在进入 API 之前取得。若调用被抢占且新样本已先到达，应重新采集并核对当前业务进度。
示例见 [timer.c](../examples/timer.c) 的 `ai_example_watchdog_sample`。

<a id="api-rtos_watchdog_init"></a>

#### rtos_watchdog_init

```c
rtos_status_t rtos_watchdog_init(rtos_watchdog_t *watchdog, uint32_t now,
                                 uint32_t timeout, uint32_t sequence);
```

- `watchdog` 指向调用方可写的存储。首次初始化允许其内容未定义。`now` 是基准时刻，
  `sequence` 是当时已完成的序号。`timeout` 用同一时间单位，限 1 到 `INT32_MAX`。
- 成功返回 `RTOS_OK`，设置基线并清除超时锁存。恢复前先停止旧生产者和观察者，
  避免迟到的旧报告写入新周期。反复初始化会掩盖停滞。
- 空指针返回 `RTOS_ERR_NULL`。非法时限返回 `RTOS_ERR_PARAM`，保留原状态。
- [声明](../BitRTOS/Core/Inc/rtos_watchdog.h) 与 [实现](../BitRTOS/Services/rtos_watchdog.c)

<a id="api-rtos_watchdog_progress"></a>

#### rtos_watchdog_progress

```c
rtos_status_t rtos_watchdog_progress(rtos_watchdog_t *watchdog, uint32_t now,
                                     uint32_t sequence);
```

- `watchdog` 指向已初始化对象，空指针返回 `RTOS_ERR_NULL`。`now` 是报告时刻，
  `sequence` 是已完成的业务序号。首先执行与 `rtos_watchdog_check` 相同的采样和到期判定。
  超时即返回 `RTOS_ERR_TIMEOUT`，迟到的进度不能清除故障。
- 未到期时，用无符号模减法计算序号增量。1 到 `INT32_MAX` 表示前进，更新序号及最后进度时刻，
  返回 `RTOS_OK`。`UINT32_MAX` 到 0 也是前进一步。重复序号返回 `RTOS_ERR_ALREADY`，
  倒序或恰好半圈返回 `RTOS_ERR_PARAM`。后两者仍记录有效采样时刻，不改变业务截止时间。
- 生产者须保证相邻接受的进度之间实际增量不超过 `INT32_MAX`，防止跨整圈后歧义。
- [声明](../BitRTOS/Core/Inc/rtos_watchdog.h) 与 [实现](../BitRTOS/Services/rtos_watchdog.c)

<a id="api-rtos_watchdog_check"></a>

#### rtos_watchdog_check

```c
rtos_status_t rtos_watchdog_check(rtos_watchdog_t *watchdog, uint32_t now);
```

- `watchdog` 指向已初始化对象，空指针返回 `RTOS_ERR_NULL`。已锁存时直接返回
  `RTOS_ERR_TIMEOUT`。否则 `now` 相对上次采样倒序或相差半圈、对象时限为零均返回
  `RTOS_ERR_PARAM`，不推进采样时刻。
- 有效采样会推进观察时刻，不刷新进度。距上次业务进度达到或超过时限即锁存并返回
  `RTOS_ERR_TIMEOUT`，否则返回 `RTOS_OK`。超时最早在首次到期采样时被观察到。
- [声明](../BitRTOS/Core/Inc/rtos_watchdog.h) 与 [实现](../BitRTOS/Services/rtos_watchdog.c)
