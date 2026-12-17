# BitRTOS API reference

[简体中文](../api.md) · [Developer guide](README.md) · [Kernel design](rtos_design.md)

<a id="catalog"></a>
## API index

Choose a symbol below or run `python tools/bitrtos.py lookup rtos_queue_send --lang en` from the repository root.
The [machine-readable index](../api_index.json) uses the same names and anchors in both languages. The canonical document field points to the Chinese edition.

### How to read a contract

- **Application** and **public** entries describe ordinary calls. Initialization, internal hooks, exception entries, driver callbacks and port primitives have specific owners. An exported declaration alone does not make a function safe for applications.
- A **kernel-aware ISR** is an interrupt permitted by both the selected port and the configured system-call threshold. Keep interrupt work bounded. Zero waiting time does not make a thread-only call interrupt-safe. Never call the kernel from NMI or HardFault.
- A call that would block needs a running task, an active scheduler and a context switch that can execute. Keep it outside critical sections. Check results even when assertions are disabled. `RTOS_OK` means the requested operation succeeded at the boundary described in the entry.
- Treat references as borrowed unless an operation explicitly transfers ownership. Keep writable output separate from inputs and control blocks. A count or a free-space query can be out of date before it is used. Stop new callers and wait for existing users before releasing any storage.
- **Requires** lists build dependencies. **Active with** identifies optional behavior. Some disabled features provide macros or stubs that return a constant and may skip argument evaluation. Check the active build before interpreting an apparent success.
- For usage patterns and failure handling, see [task timing](README.md#kernel), [IPC and memory](README.md#ipc-memory), [USB integration](README.md#usb) and [diagnostics](README.md#engineering).

### Types and return conventions

| Type | Interpretation |
|---|---|
| `rtos_bool_t` | An 8-bit Boolean. Use `RTOS_FALSE` and `RTOS_TRUE`. Never store a negative error code here. |
| `rtos_status_t` | Signed status. Zero means `RTOS_OK`. See [failure handling](README.md#ipc-memory) before retrying. |
| `rtos_prio_t` | Unsigned task priority. Zero is the highest urgency. Values must be below `RTOS_CONFIG_MAX_PRIORITIES`. |
| `rtos_tick_t` | Unsigned 32-bit kernel ticks. A duration, a timestamp and a deadline have different range rules. |
| `rtos_stack_t` | One 32-bit stack word. Multiply the number of words by four for the backing size in bytes. |
| `rtos_event_bits_t` | Flag snapshot. Test the requested mask with the original ANY or ALL predicate. |
| `rtos_task_handle_t` | Task identity captured while a generation is live. Pass by value and discard stale requests. |

| Value | Status | Value | Status |
|---|---|---|---|
| 0 | `RTOS_OK` | −1 | `RTOS_ERR_PARAM` |
| −2 | `RTOS_ERR_NO_MEM` | −3 | `RTOS_ERR_TIMEOUT` |
| −4 | `RTOS_ERR_ISR` | −5 | `RTOS_ERR_ALREADY` |
| −6 | `RTOS_ERR_NULL` | −7 | `RTOS_ERR_OVERFLOW` |
| −8 | `RTOS_ERR_DELETED` | −9 | `RTOS_ERR_SCHED` |
| −10 | `RTOS_ERR_BUSY` | | |

### [Kernel, tasks and ports](#contracts-kernel)

**rtos.h**

[`rtos_get_version`](#api-rtos_get_version) · [`rtos_init`](#api-rtos_init) · [`rtos_start`](#api-rtos_start)

**rtos_task.h**

[`rtos_task_create`](#api-rtos_task_create) · [`rtos_task_create_static`](#api-rtos_task_create_static) · [`rtos_task_handle_create`](#api-rtos_task_handle_create) · [`rtos_task_handle_create_static`](#api-rtos_task_handle_create_static) · [`rtos_task_get_handle`](#api-rtos_task_get_handle) · [`rtos_task_handle_get_priority`](#api-rtos_task_handle_get_priority) · [`rtos_task_handle_set_priority`](#api-rtos_task_handle_set_priority) · [`rtos_task_handle_suspend`](#api-rtos_task_handle_suspend) · [`rtos_task_handle_resume`](#api-rtos_task_handle_resume) · [`rtos_task_handle_notify`](#api-rtos_task_handle_notify) · [`rtos_task_handle_delete`](#api-rtos_task_handle_delete) · [`rtos_task_delete`](#api-rtos_task_delete) · [`rtos_task_get_id`](#api-rtos_task_get_id) · [`rtos_task_check_exit`](#api-rtos_task_check_exit) · [`rtos_task_yield`](#api-rtos_task_yield) · [`rtos_task_delay`](#api-rtos_task_delay) · [`rtos_task_delay_until`](#api-rtos_task_delay_until) · [`rtos_task_get_current`](#api-rtos_task_get_current) · [`rtos_task_get_priority`](#api-rtos_task_get_priority) · [`rtos_task_set_priority`](#api-rtos_task_set_priority) · [`rtos_task_suspend`](#api-rtos_task_suspend) · [`rtos_task_resume`](#api-rtos_task_resume) · [`rtos_task_notify`](#api-rtos_task_notify) · [`rtos_task_notify_wait_until`](#api-rtos_task_notify_wait_until) · [`rtos_task_notify_wait`](#api-rtos_task_notify_wait) · [`rtos_idle_hook`](#api-rtos_idle_hook) · [`rtos_idle_task`](#api-rtos_idle_task) · [`rtos_stack_overflow_hook`](#api-rtos_stack_overflow_hook) · [`rtos_task_delete_hook`](#api-rtos_task_delete_hook) · [`rtos_assert_fail`](#api-rtos_assert_fail)

**rtos_sched.h**

[`rtos_sched_init`](#api-rtos_sched_init) · [`rtos_sched_start`](#api-rtos_sched_start) · [`rtos_sched_schedule`](#api-rtos_sched_schedule) · [`rtos_sched_add_ready`](#api-rtos_sched_add_ready) · [`rtos_sched_remove_ready`](#api-rtos_sched_remove_ready) · [`rtos_sched_block`](#api-rtos_sched_block) · [`rtos_sched_unblock`](#api-rtos_sched_unblock) · [`rtos_sched_remove_delayed`](#api-rtos_sched_remove_delayed) · [`rtos_sched_tick`](#api-rtos_sched_tick) · [`rtos_sched_suspend`](#api-rtos_sched_suspend) · [`rtos_sched_resume`](#api-rtos_sched_resume) · [`rtos_sched_get_tick_count`](#api-rtos_sched_get_tick_count) · [`rtos_deadline_after`](#api-rtos_deadline_after) · [`rtos_deadline_at`](#api-rtos_deadline_at) · [`rtos_deadline_remaining`](#api-rtos_deadline_remaining) · [`rtos_sched_get_state`](#api-rtos_sched_get_state) · [`rtos_sched_context_switch`](#api-rtos_sched_context_switch) · [`rtos_kernel`](#api-rtos_kernel)

**rtos_port.h**

[`rtos_port_critical_nesting_error`](#api-rtos_port_critical_nesting_error) · [`rtos_port_enter_critical`](#api-rtos_port_enter_critical) · [`rtos_port_exit_critical`](#api-rtos_port_exit_critical) · [`rtos_port_enter_local_critical`](#api-rtos_port_enter_local_critical) · [`rtos_port_exit_local_critical`](#api-rtos_port_exit_local_critical) · [`rtos_port_in_isr`](#api-rtos_port_in_isr) · [`rtos_port_init_stack`](#api-rtos_port_init_stack) · [`rtos_port_context_switch`](#api-rtos_port_context_switch) · [`rtos_port_start_first_task`](#api-rtos_port_start_first_task) · [`rtos_port_start_scheduler`](#api-rtos_port_start_scheduler) · [`rtos_esp_irq_handler`](#api-rtos_esp_irq_handler) · [`rtos_port_sys_tick_handler`](#api-rtos_port_sys_tick_handler) · [`rtos_port_pend_sv_handler`](#api-rtos_port_pend_sv_handler) · [`rtos_port_svc_handler`](#api-rtos_port_svc_handler) · [`rtos_port_disable_interrupts`](#api-rtos_port_disable_interrupts) · [`rtos_port_enable_interrupts`](#api-rtos_port_enable_interrupts) · [`rtos_port_isr_priority`](#api-rtos_port_isr_priority) · [`rtos_port_get_interrupt_mask`](#api-rtos_port_get_interrupt_mask) · [`rtos_port_set_interrupt_mask`](#api-rtos_port_set_interrupt_mask) · [`rtos_port_get_critical_nesting`](#api-rtos_port_get_critical_nesting) · [`RTOS_PORT_ENTER_CRITICAL`](#api-RTOS_PORT_ENTER_CRITICAL) · [`RTOS_PORT_EXIT_CRITICAL`](#api-RTOS_PORT_EXIT_CRITICAL) · [`RTOS_PORT_ENTER_LOCAL_CRITICAL`](#api-RTOS_PORT_ENTER_LOCAL_CRITICAL) · [`RTOS_PORT_EXIT_LOCAL_CRITICAL`](#api-RTOS_PORT_EXIT_LOCAL_CRITICAL) · [`RTOS_PORT_IN_ISR`](#api-RTOS_PORT_IN_ISR) · [`RTOS_PORT_DISABLE_INTERRUPTS`](#api-RTOS_PORT_DISABLE_INTERRUPTS) · [`RTOS_PORT_ENABLE_INTERRUPTS`](#api-RTOS_PORT_ENABLE_INTERRUPTS) · [`SystemCoreClock`](#api-SystemCoreClock) · [`rtos_port_crit_nest`](#api-rtos_port_crit_nest) · [`rtos_port_saved_mask`](#api-rtos_port_saved_mask)

**rtos_config.h**

[`RTOS_ASSERT`](#api-RTOS_ASSERT) · [`RTOS_ASSERT_ISR_STATE_OK`](#api-RTOS_ASSERT_ISR_STATE_OK) · [`RTOS_ASSERT_ISR_OK`](#api-RTOS_ASSERT_ISR_OK)

### [IPC and memory](#contracts-ipc-memory)

**rtos_sem.h**

[`rtos_sem_init`](#api-rtos_sem_init) · [`rtos_sem_take`](#api-rtos_sem_take) · [`rtos_sem_take_until`](#api-rtos_sem_take_until) · [`rtos_sem_give`](#api-rtos_sem_give) · [`rtos_sem_get_count`](#api-rtos_sem_get_count) · [`rtos_sem_deinit`](#api-rtos_sem_deinit)

**rtos_mutex.h**

[`rtos_mutex_init`](#api-rtos_mutex_init) · [`rtos_mutex_take`](#api-rtos_mutex_take) · [`rtos_mutex_take_until`](#api-rtos_mutex_take_until) · [`rtos_mutex_give`](#api-rtos_mutex_give) · [`rtos_mutex_deinit`](#api-rtos_mutex_deinit)

**rtos_queue.h**

[`rtos_queue_init`](#api-rtos_queue_init) · [`rtos_queue_send`](#api-rtos_queue_send) · [`rtos_queue_recv`](#api-rtos_queue_recv) · [`rtos_queue_send_until`](#api-rtos_queue_send_until) · [`rtos_queue_recv_until`](#api-rtos_queue_recv_until) · [`rtos_queue_get_count`](#api-rtos_queue_get_count) · [`rtos_queue_get_free`](#api-rtos_queue_get_free) · [`rtos_queue_deinit`](#api-rtos_queue_deinit)

**rtos_event.h**

[`rtos_event_init`](#api-rtos_event_init) · [`rtos_event_set`](#api-rtos_event_set) · [`rtos_event_clear`](#api-rtos_event_clear) · [`rtos_event_wait`](#api-rtos_event_wait) · [`rtos_event_wait_until`](#api-rtos_event_wait_until) · [`rtos_event_get`](#api-rtos_event_get) · [`rtos_event_deinit`](#api-rtos_event_deinit)

**rtos_mem.h**

[`rtos_mempool_init`](#api-rtos_mempool_init) · [`rtos_mempool_init_indexed`](#api-rtos_mempool_init_indexed) · [`rtos_mempool_alloc`](#api-rtos_mempool_alloc) · [`rtos_mempool_free`](#api-rtos_mempool_free) · [`rtos_mempool_get_free`](#api-rtos_mempool_get_free)

**rtos_heap.h**

[`rtos_heap_init`](#api-rtos_heap_init) · [`rtos_heap_alloc`](#api-rtos_heap_alloc) · [`rtos_heap_free`](#api-rtos_heap_free) · [`rtos_heap_get_free`](#api-rtos_heap_get_free) · [`rtos_heap_get_max_alloc`](#api-rtos_heap_get_max_alloc) · [`rtos_heap_get_alloc_count`](#api-rtos_heap_get_alloc_count) · [`rtos_heap_get_free_count`](#api-rtos_heap_get_free_count)

### [Services, diagnostics and USB](#contracts-services-usb)

**rtos_timer.h**

[`rtos_timer_create`](#api-rtos_timer_create) · [`rtos_timer_start`](#api-rtos_timer_start) · [`rtos_timer_start_at`](#api-rtos_timer_start_at) · [`rtos_timer_fence_submit`](#api-rtos_timer_fence_submit) · [`rtos_timer_fence_poll`](#api-rtos_timer_fence_poll) · [`rtos_timer_stop`](#api-rtos_timer_stop) · [`rtos_timer_change_period`](#api-rtos_timer_change_period) · [`rtos_timer_delete`](#api-rtos_timer_delete) · [`rtos_timer_service_task`](#api-rtos_timer_service_task) · [`rtos_timer_init`](#api-rtos_timer_init)

**rtos_diag.h**

[`rtos_diag_start`](#api-rtos_diag_start) · [`rtos_diag_stop`](#api-rtos_diag_stop) · [`rtos_diag_mark`](#api-rtos_diag_mark) · [`rtos_diag_snapshot`](#api-rtos_diag_snapshot) · [`rtos_diag_read`](#api-rtos_diag_read) · [`rtos_diag_counter`](#api-rtos_diag_counter)

**rtos_port.h**

[`rtos_diag_lock`](#api-rtos_diag_lock) · [`rtos_diag_unlock`](#api-rtos_diag_unlock)

**rtos_perf.h**

[`rtos_perf_init`](#api-rtos_perf_init) · [`rtos_perf_reset`](#api-rtos_perf_reset) · [`rtos_perf_get_system`](#api-rtos_perf_get_system) · [`rtos_perf_get_memory`](#api-rtos_perf_get_memory) · [`rtos_perf_get_task`](#api-rtos_perf_get_task) · [`rtos_perf_task_registry_count`](#api-rtos_perf_task_registry_count) · [`rtos_perf_task_at`](#api-rtos_perf_task_at) · [`rtos_perf_get_all_tasks`](#api-rtos_perf_get_all_tasks) · [`rtos_perf_get_all_tasks_basic`](#api-rtos_perf_get_all_tasks_basic) · [`rtos_perf_scan_stack`](#api-rtos_perf_scan_stack) · [`rtos_perf_get_cpu_usage`](#api-rtos_perf_get_cpu_usage) · [`rtos_perf_get_switch_rate`](#api-rtos_perf_get_switch_rate) · [`rtos_perf_get_cycles`](#api-rtos_perf_get_cycles) · [`rtos_perf_init_cycles`](#api-rtos_perf_init_cycles) · [`rtos_perf_cycles_to_us`](#api-rtos_perf_cycles_to_us) · [`rtos_perf_on_context_switch`](#api-rtos_perf_on_context_switch) · [`rtos_perf_on_pend_switch`](#api-rtos_perf_on_pend_switch) · [`rtos_perf_on_task_created`](#api-rtos_perf_on_task_created) · [`rtos_perf_on_task_deleted`](#api-rtos_perf_on_task_deleted) · [`rtos_perf_register_pool`](#api-rtos_perf_register_pool) · [`rtos_perf_on_scheduler_start`](#api-rtos_perf_on_scheduler_start)

**rtos_usb.h**

[`rtos_usb_timeout_ticks`](#api-rtos_usb_timeout_ticks) · [`rtos_usb_sem_create`](#api-rtos_usb_sem_create) · [`rtos_usb_sem_delete`](#api-rtos_usb_sem_delete) · [`rtos_usb_sem_take`](#api-rtos_usb_sem_take) · [`rtos_usb_sem_give`](#api-rtos_usb_sem_give) · [`rtos_usb_sem_reset`](#api-rtos_usb_sem_reset) · [`rtos_usb_mutex_create`](#api-rtos_usb_mutex_create) · [`rtos_usb_mutex_delete`](#api-rtos_usb_mutex_delete) · [`rtos_usb_mutex_take`](#api-rtos_usb_mutex_take) · [`rtos_usb_mutex_give`](#api-rtos_usb_mutex_give) · [`rtos_usb_mq_create`](#api-rtos_usb_mq_create) · [`rtos_usb_mq_delete`](#api-rtos_usb_mq_delete) · [`rtos_usb_mq_send`](#api-rtos_usb_mq_send) · [`rtos_usb_mq_recv`](#api-rtos_usb_mq_recv) · [`rtos_usb_thread_create`](#api-rtos_usb_thread_create) · [`rtos_usb_thread_delete`](#api-rtos_usb_thread_delete) · [`rtos_usb_thread_schedule_other`](#api-rtos_usb_thread_schedule_other) · [`rtos_usb_timer_create`](#api-rtos_usb_timer_create) · [`rtos_usb_timer_delete`](#api-rtos_usb_timer_delete) · [`rtos_usb_timer_delete_checked`](#api-rtos_usb_timer_delete_checked) · [`rtos_usb_timer_start`](#api-rtos_usb_timer_start) · [`rtos_usb_timer_stop`](#api-rtos_usb_timer_stop) · [`rtos_usb_init`](#api-rtos_usb_init) · [`rtos_usb_register_isr`](#api-rtos_usb_register_isr) · [`rtos_usb_irq_dispatch`](#api-rtos_usb_irq_dispatch) · [`rtos_usb_malloc`](#api-rtos_usb_malloc) · [`rtos_usb_free`](#api-rtos_usb_free) · [`rtos_usb_msleep`](#api-rtos_usb_msleep) · [`rtos_usb_cdc_init`](#api-rtos_usb_cdc_init) · [`rtos_usb_cdc_isr`](#api-rtos_usb_cdc_isr) · [`rtos_usb_cdc_is_connected`](#api-rtos_usb_cdc_is_connected) · [`rtos_usb_cdc_write`](#api-rtos_usb_cdc_write) · [`rtos_usb_cdc_read`](#api-rtos_usb_cdc_read) · [`rtos_usb_cdc_available`](#api-rtos_usb_cdc_available) · [`rtos_usb_cdc_flush_rx`](#api-rtos_usb_cdc_flush_rx) · [`rtos_usb_msc_get_stats`](#api-rtos_usb_msc_get_stats) · [`rtos_usb_hid_write`](#api-rtos_usb_hid_write) · [`rtos_usb_hid_read`](#api-rtos_usb_hid_read)

**usb_config.h**

[`CONFIG_USB_PRINTF`](#api-CONFIG_USB_PRINTF)

**usb_osal.h**

[`usb_osal_thread_create`](#api-usb_osal_thread_create) · [`usb_osal_thread_delete`](#api-usb_osal_thread_delete) · [`usb_osal_thread_schedule_other`](#api-usb_osal_thread_schedule_other) · [`usb_osal_sem_create`](#api-usb_osal_sem_create) · [`usb_osal_sem_create_counting`](#api-usb_osal_sem_create_counting) · [`usb_osal_sem_delete`](#api-usb_osal_sem_delete) · [`usb_osal_sem_take`](#api-usb_osal_sem_take) · [`usb_osal_sem_give`](#api-usb_osal_sem_give) · [`usb_osal_sem_reset`](#api-usb_osal_sem_reset) · [`usb_osal_mutex_create`](#api-usb_osal_mutex_create) · [`usb_osal_mutex_delete`](#api-usb_osal_mutex_delete) · [`usb_osal_mutex_take`](#api-usb_osal_mutex_take) · [`usb_osal_mutex_give`](#api-usb_osal_mutex_give) · [`usb_osal_mq_create`](#api-usb_osal_mq_create) · [`usb_osal_mq_delete`](#api-usb_osal_mq_delete) · [`usb_osal_mq_send`](#api-usb_osal_mq_send) · [`usb_osal_mq_recv`](#api-usb_osal_mq_recv) · [`usb_osal_timer_create`](#api-usb_osal_timer_create) · [`usb_osal_timer_delete`](#api-usb_osal_timer_delete) · [`usb_osal_timer_start`](#api-usb_osal_timer_start) · [`usb_osal_timer_stop`](#api-usb_osal_timer_stop) · [`usb_osal_enter_critical_section`](#api-usb_osal_enter_critical_section) · [`usb_osal_leave_critical_section`](#api-usb_osal_leave_critical_section) · [`usb_osal_msleep`](#api-usb_osal_msleep) · [`usb_osal_malloc`](#api-usb_osal_malloc) · [`usb_osal_free`](#api-usb_osal_free)

**usb_dwc2_param.h**

[`dwc2_get_user_fifo_config`](#api-dwc2_get_user_fifo_config)

**usbd_msc.h**

[`usbd_msc_get_cap`](#api-usbd_msc_get_cap) · [`usbd_msc_sector_read`](#api-usbd_msc_sector_read) · [`usbd_msc_sector_write`](#api-usbd_msc_sector_write)

**rtos_watchdog.h**

[`rtos_watchdog_init`](#api-rtos_watchdog_init) · [`rtos_watchdog_progress`](#api-rtos_watchdog_progress) · [`rtos_watchdog_check`](#api-rtos_watchdog_check)

<a id="contracts-kernel"></a>
## Kernel, tasks and ports

Task stacks are measured in 32-bit words. Use the minimum and alignment of your port. New tasks may run before the create call returns. Priorities are zero-based, with smaller numbers taking precedence. Use generation-checked handles across asynchronous boundaries. See the [integration guide](README.md#integration).

<a id="group-rtos_get_version"></a>

### Version and startup

<a id="api-rtos_get_version"></a>

#### `rtos_get_version`

**Application · Read-only observation**

```c
const char *rtos_get_version(void);
```

Returns a pointer to the static version string. Keep it read-only. Do not free it or infer the enabled features from the version.

[Declaration](../../BitRTOS/Core/Inc/rtos.h) · [Implementation](../../BitRTOS/Core/Src/rtos_kernel.c)

<a id="api-rtos_init"></a>

#### `rtos_init`

**Application · Thread mode only**

```c
rtos_status_t rtos_init(void);
```

Call once after board initialization. Sets up the scheduler, configured services and Idle. Check for `RTOS_OK` before creating application tasks. A live Idle task prevents reinitialization. On partial startup failure, stop and diagnose the boot path.

[Declaration](../../BitRTOS/Core/Inc/rtos.h) · [Implementation](../../BitRTOS/Core/Src/rtos_kernel.c)

<a id="api-rtos_start"></a>

#### `rtos_start`

**Application · Thread mode only**

```c
rtos_status_t rtos_start(void);
```

Transfer control to the first ready task. A successful start never returns. Enter from the privileged startup context with interrupts available. Treat any return as a startup error.

[Declaration](../../BitRTOS/Core/Inc/rtos.h) · [Implementation](../../BitRTOS/Core/Src/rtos_kernel.c)

<a id="group-rtos_task_create"></a>

### Task creation and lifetime

<a id="api-rtos_task_create"></a>

#### `rtos_task_create`

**Application · Thread mode only** · `stack_size` in 32-bit words

```c
rtos_status_t rtos_task_create(rtos_tcb_t **tcb_out, uint32_t stack_size, rtos_task_func_t entry, void *arg, rtos_prio_t priority, const char *name);
```

Allocate a TCB and stack from the general heap. Supply a writable TCB pointer output, a valid entry and a word count. The optional name is copied during creation. The argument is borrowed. A higher-priority child can run and delete itself before its creator returns. Use handle creation if this race is possible.

Requires `RTOS_CONFIG_USE_DYNAMIC_TASKS=1` and `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_create_static"></a>

#### `rtos_task_create_static`

**Application · Thread mode only** · `stack_size` in 32-bit words

```c
rtos_status_t rtos_task_create_static(rtos_tcb_t *tcb, rtos_stack_t *stack_buf, uint32_t stack_size, rtos_task_func_t entry, void *arg, rtos_prio_t priority, const char *name);
```

Supply disjoint, aligned TCB and stack storage that outlive execution and exit. Pass the stack length in words. The kernel checks live reservations for conflicts. Creation can preempt the caller. Confirm exit before reusing either range.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_handle_create"></a>

#### `rtos_task_handle_create`

**Application · Thread mode only** · `stack_size` in 32-bit words

```c
rtos_status_t rtos_task_handle_create(rtos_task_handle_t *handle_out, uint32_t stack_size, rtos_task_func_t entry, void *arg, rtos_prio_t priority, const char *name);
```

Create a dynamic task and publish its identity directly into a required output. Use the same stack, argument and entry rules as dynamic pointer creation. A child that has already exited will be rejected on subsequent handle use.

Requires `RTOS_CONFIG_USE_DYNAMIC_TASKS=1` and `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_handle_create_static"></a>

#### `rtos_task_handle_create_static`

**Application · Thread mode only** · `stack_size` in 32-bit words

```c
rtos_status_t rtos_task_handle_create_static(rtos_task_handle_t *handle_out, rtos_tcb_t *tcb, rtos_stack_t *stack_buf, uint32_t stack_size, rtos_task_func_t entry, void *arg, rtos_prio_t priority, const char *name);
```

Create a static task with caller-owned TCB and stack and a separate handle output. Publish the returned identity only on success. A handle does not extend storage lifetime. A missing output returns `RTOS_ERR_NULL`. Overlap with this TCB or stack returns `RTOS_ERR_PARAM` and exhausted identities return `RTOS_ERR_OVERFLOW`. On failure the output is unchanged.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_get_handle"></a>

#### `rtos_task_get_handle`

**Application · Thread mode only**

```c
rtos_status_t rtos_task_get_handle(const rtos_tcb_t *task, rtos_task_handle_t *handle_out);
```

Capture an identity for the live task at a trusted address. An already recycled pointer can identify its replacement. Capture while lifetime is controlled and share the handle by value. NULL selects the current task. A missing or unregistered target returns `RTOS_ERR_PARAM`. Failure preserves the output.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_handle_get_priority"></a>

#### `rtos_task_handle_get_priority`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_task_handle_get_priority(rtos_task_handle_t handle, rtos_prio_t *priority_out);
```

Validate the handle and copy effective priority to a writable destination only on success. Expired identities cannot read a replacement's priority.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_handle_set_priority"></a>

#### `rtos_task_handle_set_priority`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_task_handle_set_priority(rtos_task_handle_t handle, rtos_prio_t priority);
```

Update the matching task's base priority within the configured range. Active donations can keep its effective priority higher. Rescheduling may occur before return.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_handle_suspend"></a>

#### `rtos_task_handle_suspend`

**Application · Thread or kernel-aware ISR targeting another task**

```c
rtos_status_t rtos_task_handle_suspend(rtos_task_handle_t handle);
```

Suspend the identified task using the same self and ISR restrictions as the pointer API. The previous object wait can end with `RTOS_ERR_DELETED` after resumption.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_handle_resume"></a>

#### `rtos_task_handle_resume`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_task_handle_resume(rtos_task_handle_t handle);
```

Return the identified suspended task to readiness. A stale identity cannot resume a replacement. An earlier wait interrupted by suspension does not restart automatically.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_handle_notify"></a>

#### `rtos_task_handle_notify`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_task_handle_notify(rtos_task_handle_t handle, uint32_t value, rtos_notify_type_t type);
```

Deliver a value, bit mask or increment to the identified task. An expired handle returns `RTOS_ERR_DELETED`. The notification has the same one-slot and wrap semantics as the pointer API.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_handle_delete"></a>

#### `rtos_task_handle_delete`

**Application · Thread mode only**

```c
rtos_status_t rtos_task_handle_delete(rtos_task_handle_t handle);
```

Resolve the handle and delete that generation under the kernel's lifetime protocol. An expired identity fails with `RTOS_ERR_DELETED`. Use an exit check before recycling caller-owned storage. An invalid handle or Idle target returns `RTOS_ERR_PARAM`. Self-deletion requires a possible switch and does not return on success.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_delete"></a>

#### `rtos_task_delete`

**Application · Thread mode only**

```c
rtos_status_t rtos_task_delete(rtos_tcb_t *tcb);
```

Delete a live task, or pass NULL for self. Idle is protected. A target in the middle of creating a task can cause `RTOS_ERR_BUSY`. Kernel wait and mutex cleanup cannot undo application work. Dynamic self-deletion defers reclamation.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_get_id"></a>

#### `rtos_task_get_id`

**Application · Thread mode only**

```c
rtos_status_t rtos_task_get_id(const rtos_tcb_t *task, uint32_t *id_out);
```

Copy the ID of a live, registered task into independent storage. Only success writes the output. Use this ID with a static exit check. A raw ID alone does not validate a future pointer.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_check_exit"></a>

#### `rtos_task_check_exit`

**Application · Thread mode only**

```c
rtos_status_t rtos_task_check_exit(const rtos_tcb_t *task, uint32_t task_id);
```

For a static task, retain its storage and the ID captured while alive. Only `RTOS_OK` confirms that this generation is deleted, unregistered and neither current nor selected. Retry `RTOS_ERR_BUSY` later. A mismatched generation or live dynamic task is invalid.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="group-rtos_task_yield"></a>

### Scheduling and task control

<a id="api-rtos_task_yield"></a>

#### `rtos_task_yield`

**Application · Thread mode only**

```c
void rtos_task_yield(void);
```

Move the running task behind equal-priority peers and reconsider the highest ready priority. Yielding alone does not allow lower-priority work to run while a higher-priority task stays runnable.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_delay"></a>

#### `rtos_task_delay`

**Application · Thread mode only** · Kernel ticks

```c
void rtos_task_delay(rtos_tick_t ticks);
```

Zero yields. A finite delay uses 1 through INT32_MAX ticks. Larger values can block indefinitely. Calls from an ISR or where a switch is impossible cannot establish that time has passed. This function returns no status.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_delay_until"></a>

#### `rtos_task_delay_until`

**Application · Thread mode only** · `period` in ticks

```c
void rtos_task_delay_until(rtos_tick_t *last_wake_tick, rtos_tick_t period);
```

Initialize a private phase variable from the tick count. Each call advances by a positive finite period and skips missed periods to the next future point. Keep the same variable between calls. Do not infer that an interrupted wait ran to completion.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_get_current"></a>

#### `rtos_task_get_current`

**Application · Thread or kernel-aware ISR**

```c
rtos_tcb_t *rtos_task_get_current(void);
```

Return the current TCB, or NULL before a task is current. This is a borrowed address. In an interrupt it can refer to the interrupted task.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_get_priority"></a>

#### `rtos_task_get_priority`

**Application · Thread or kernel-aware ISR**

```c
rtos_prio_t rtos_task_get_priority(const rtos_tcb_t *tcb);
```

Read effective priority including any inherited boost. NULL means current. With no current task that case yields `RTOS_CONFIG_MAX_PRIORITIES`. Supply a live pointer or use the checked handle query.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_set_priority"></a>

#### `rtos_task_set_priority`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_task_set_priority(rtos_tcb_t *tcb, rtos_prio_t prio);
```

Set base priority and let the kernel reconcile inheritance and list membership. NULL denotes the current task. Reject out-of-range priorities and attempts to raise Idle. A ready task may preempt the caller.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_suspend"></a>

#### `rtos_task_suspend`

**Application · Thread or kernel-aware ISR targeting another task**

```c
rtos_status_t rtos_task_suspend(rtos_tcb_t *tcb);
```

Remove the target from readiness or a wait, cancel any donation and mark it suspended. A legal ISR can suspend another task only. Passing NULL targets self. Repeated suspension is not a counted lock.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_resume"></a>

#### `rtos_task_resume`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_task_resume(rtos_tcb_t *tcb);
```

Make a suspended task ready at its effective priority. The highest ready task can run before this call returns. This operation neither queues a future resume nor restarts an aborted wait.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="group-rtos_task_notify"></a>

### Task notifications

<a id="api-rtos_task_notify"></a>

#### `rtos_task_notify`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_task_notify(rtos_tcb_t *tcb, uint32_t value, rtos_notify_type_t type);
```

Update one pending word for a live target. VALUE replaces, BIT combines with OR, INCREMENT adds one modulo 2³² ignoring the supplied value. NONE is invalid. Only a task waiting for its own notification is woken by this action.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_notify_wait_until"></a>

#### `rtos_task_notify_wait_until`

**Application · Thread mode only** · `deadline` is a shared budget

```c
rtos_status_t rtos_task_notify_wait_until(rtos_deadline_t deadline, uint32_t *recv_value);
```

Consume a pending notification first and otherwise wait within the shared deadline. Use the optional value only on success. An expired budget permits an immediate attempt.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_task_notify_wait"></a>

#### `rtos_task_notify_wait`

**Application · Thread mode only** · `timeout` in ticks

```c
rtos_status_t rtos_task_notify_wait(rtos_tick_t timeout, uint32_t *recv_value);
```

Wait for the current task's notification. A pending notification can be consumed immediately. The value output is optional. Consume the result only on `RTOS_OK` because a late notification can race with timeout.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="group-rtos_idle_hook"></a>

### Hooks and Idle

<a id="api-rtos_idle_hook"></a>

#### `rtos_idle_hook`

**Weak hook**

```c
void rtos_idle_hook(void);
```

Weak Idle extension. The default waits for interrupts and can attempt tickless idle when configured. Replacing it replaces that logic. Return promptly so Idle can reclaim resources and inspect stacks.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_kernel.c)

<a id="api-rtos_idle_task"></a>

#### `rtos_idle_task`

**Internal export**

```c
void rtos_idle_task(void *arg);
```

Internal Idle loop. Reclaims deferred task storage, runs idle maintenance and performs configured stack checks in bounded batches. Never delete or suspend this task.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_task.c)

<a id="api-rtos_stack_overflow_hook"></a>

#### `rtos_stack_overflow_hook`

**Weak hook**

```c
void rtos_stack_overflow_hook(rtos_tcb_t *tcb);
```

Stack fault hook. Scheduling is suspended when it runs. Use bounded diagnostics independent of the kernel tick, other tasks and buffered logs. The default stops. Returning permits scheduling to resume.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_kernel.c)

<a id="api-rtos_task_delete_hook"></a>

#### `rtos_task_delete_hook`

**Weak hook**

```c
void rtos_task_delete_hook(rtos_tcb_t *tcb);
```

Optional weak cleanup hook inside the deletion critical section after deregistration. Do only bounded, nonblocking cleanup. Never release the kernel stack or TCB, call an exit check or retain the pointer.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_kernel.c)

<a id="api-rtos_assert_fail"></a>

#### `rtos_assert_fail`

**Weak hook**

```c
void rtos_assert_fail(const char *cond, const char *file, int line);
```

Weak assertion failure handler. The default stops indefinitely. An override should record minimal context and stop or reset safely. Returning lets execution continue after a failed condition.

[Declaration](../../BitRTOS/Core/Inc/rtos_task.h) · [Implementation](../../BitRTOS/Core/Src/rtos_kernel.c)

<a id="group-rtos_sched_init"></a>

### Scheduler internals

<a id="api-rtos_sched_init"></a>

#### `rtos_sched_init`

**Internal export**

```c
rtos_status_t rtos_sched_init(void);
```

Initialize scheduler queues and counters during kernel startup. Reinitialization would discard live scheduling state.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_start"></a>

#### `rtos_sched_start`

**Internal export**

```c
rtos_status_t rtos_sched_start(void);
```

Internal transition from initialized scheduler state to the first task. Enter through `rtos_start`. A successful dispatch does not return.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_schedule"></a>

#### `rtos_sched_schedule`

**Internal export**

```c
void rtos_sched_schedule(void);
```

Select eligible work and request a deferred switch when required. Correctness depends on the running state and the configured scheduling policy.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_add_ready"></a>

#### `rtos_sched_add_ready`

**Internal export**

```c
void rtos_sched_add_ready(rtos_tcb_t *tcb);
```

Link a prepared ready TCB into its effective-priority queue and update selection metadata. The caller must serialize scheduler state and prevent duplicate membership.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_remove_ready"></a>

#### `rtos_sched_remove_ready`

**Internal export**

```c
void rtos_sched_remove_ready(rtos_tcb_t *tcb);
```

Unlink a ready task and maintain its priority's ready bit. The scheduler caller must preserve any other live memberships and choose the next task as needed.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_block"></a>

#### `rtos_sched_block`

**Internal export**

```c
void rtos_sched_block(rtos_tcb_t *tcb, rtos_tick_t ticks);
```

Remove the current task from readiness and arrange its protected wait state. The caller owns object-list bookkeeping and must ensure that a switch is possible.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_unblock"></a>

#### `rtos_sched_unblock`

**Internal export**

```c
void rtos_sched_unblock(rtos_tcb_t *tcb);
```

Resolve a blocked task's result and arrange readiness under kernel protection. The waking path must also retire the corresponding object and delay memberships.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_remove_delayed"></a>

#### `rtos_sched_remove_delayed`

**Internal export**

```c
void rtos_sched_remove_delayed(rtos_tcb_t *tcb);
```

Unlink a delayed task under scheduler protection. Removing a timeout alone does not finish an object wait or make the task ready.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_tick"></a>

#### `rtos_sched_tick`

**Internal export**

```c
void rtos_sched_tick(void);
```

Account for one kernel tick, process due waits and apply the configured scheduling policy. Only the port should deliver ticks. Duplicate delivery shortens all timeouts.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="group-rtos_sched_suspend"></a>

### Scheduler control and deadlines

<a id="api-rtos_sched_suspend"></a>

#### `rtos_sched_suspend`

**Application · Thread mode only**

```c
void rtos_sched_suspend(void);
```

Suspend scheduling from a task and pair each level with resume. Interrupts continue but kernel tick advancement and expiry processing stop. Keep the region short and nonblocking.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_resume"></a>

#### `rtos_sched_resume`

**Application · Thread mode only**

```c
void rtos_sched_resume(void);
```

Resume one level of scheduler suspension. The outermost resume can preempt the caller before return. There is no catch-up for elapsed wall time. Publish shared state before resuming.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_sched_get_tick_count"></a>

#### `rtos_sched_get_tick_count`

**Application · Read-only observation**

```c
rtos_tick_t rtos_sched_get_tick_count(void);
```

Read the wrapping 32-bit kernel tick. Subtract unsigned samples for elapsed time within a wrap. Scheduler suspension stops this clock. Use an independent clock for liveness checks.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_deadline_after"></a>

#### `rtos_deadline_after`

**Application · Thread or kernel-aware ISR** · `timeout` in ticks

```c
static inline rtos_deadline_t rtos_deadline_after(rtos_tick_t timeout)
```

Convert a relative tick budget into a copyable deadline. Zero means poll, `RTOS_WAIT_FOREVER` means unlimited. Other values above INT32_MAX become a zero budget. Construct once per transaction and pass the same value to each stage.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_sched.h)

<a id="api-rtos_deadline_at"></a>

#### `rtos_deadline_at`

**Application · Thread or kernel-aware ISR** · `tick` is an absolute tick

```c
static inline rtos_deadline_t rtos_deadline_at(rtos_tick_t tick)
```

Convert an absolute tick to a budget at the current tick. Only forward distances of 1 through INT32_MAX count as future. Both 0 and UINT32_MAX are ordinary instants here.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_sched.h)

<a id="api-rtos_deadline_remaining"></a>

#### `rtos_deadline_remaining`

**Application · Thread or kernel-aware ISR** · `deadline` is a shared budget

```c
static inline rtos_tick_t rtos_deadline_remaining(rtos_deadline_t deadline)
```

Return remaining ticks, zero at expiry or `RTOS_WAIT_FOREVER`. Discard a finite deadline before a full tick wrap from its origin. Prefer passing it directly to an until call to avoid a stale sample.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_sched.h)

<a id="api-rtos_sched_get_state"></a>

#### `rtos_sched_get_state`

**Application · Read-only observation**

```c
rtos_sched_state_t rtos_sched_get_state(void);
```

Read the scheduler state. Use it for diagnostics. It may change immediately and cannot authorize a later blocking operation.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="group-rtos_sched_context_switch"></a>

### Switch commit and port primitives

<a id="api-rtos_sched_context_switch"></a>

#### `rtos_sched_context_switch`

**Internal export**

```c
void rtos_sched_context_switch(void);
```

Commit the selected switch at the port boundary. Keep the scheduler and saved register frames synchronized. Applications must request scheduling through public operations.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="api-rtos_port_critical_nesting_error"></a>

#### `rtos_port_critical_nesting_error`

**Internal export**

```c
void rtos_port_critical_nesting_error(uint32_t nesting);
```

Report an invalid nesting transition. Preserve diagnostic state and follow the port's failure policy. An application must never use this path to reset the nesting depth.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_enter_critical"></a>

#### `rtos_port_enter_critical`

**Inline port**

```c
static inline void rtos_port_enter_critical(void);
```

On the outer entry, retain the existing interrupt mask and raise protection as needed. Increment the shared nesting depth. Kernel code normally calls the wrapper macro.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-rtos_port_exit_critical"></a>

#### `rtos_port_exit_critical`

**Inline port**

```c
static inline void rtos_port_exit_critical(void);
```

Release one global level. Only the final exit restores the original protection. An unbalanced pair can prevent interrupts or task switches indefinitely.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-rtos_port_enter_local_critical"></a>

#### `rtos_port_enter_local_critical`

**Port internal**

```c
static inline uint32_t rtos_port_enter_local_critical(void);
```

Save the incoming mask and protect a synchronous leaf operation. BASEPRI_MAX preserves stronger protection where supported. PRIMASK and ESP ports use their own mask representation. Return the token unchanged to the matching exit.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-rtos_port_exit_local_critical"></a>

#### `rtos_port_exit_local_critical`

**Port internal**

```c
static inline void rtos_port_exit_local_critical(uint32_t mask);
```

Restore the supplied mask without changing global depth. A token belongs to exactly one entry on the same execution path.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-rtos_port_in_isr"></a>

#### `rtos_port_in_isr`

**Inline port**

```c
static inline rtos_bool_t rtos_port_in_isr(void);
```

Read the exception or dispatch state. A true result includes contexts that are forbidden to use the kernel. Check priority separately.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-rtos_port_init_stack"></a>

#### `rtos_port_init_stack`

**Port internal**

```c
rtos_stack_t *rtos_port_init_stack(rtos_stack_t *stack_top, uint32_t stack_size, rtos_task_func_t entry, void *arg);
```

Construct the first saved context for an aligned stack of the specified word count, entry and argument. The scheduler stores the returned stack pointer. Use the selected port's frame and alignment rules.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_context_switch"></a>

#### `rtos_port_context_switch`

**Port internal**

```c
void rtos_port_context_switch(void);
```

Request a deferred context switch after the scheduler has selected work. The running TCB may remain unchanged until the port can service the request.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_start_first_task"></a>

#### `rtos_port_start_first_task`

**Port internal**

```c
void rtos_port_start_first_task(void) __attribute__((noreturn));
```

Restore the first task frame and leave startup control permanently. The implementation depends on the target port. Invoke only through the startup protocol.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_start_scheduler"></a>

#### `rtos_port_start_scheduler`

**Port internal**

```c
void rtos_port_start_scheduler(void);
```

Configure the tick and port startup state. On Cortex-M the integer clock-to-tick quotient must be between 2 and 16777216. Use the public startup path to receive configuration errors.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_esp_irq_handler"></a>

#### `rtos_esp_irq_handler`

**Weak hook**

```c
void rtos_esp_irq_handler(uint32_t line);
```

ESP interrupt hook on the dedicated interrupt stack. Override it to decode the CPU line, acknowledge every active source and post only ISR-safe work. The default records the line and stops. Do not re-enable nesting or advance the tick here.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ESP_RV32/port.c)

<a id="api-rtos_port_sys_tick_handler"></a>

#### `rtos_port_sys_tick_handler`

**Exception entry**

```c
void rtos_port_sys_tick_handler(void);
```

Deliver the hardware tick through the ARM port. Arrange exactly one kernel tick per configured interval. Avoid calling it from two HAL or vector paths. ESP also uses this entry after acknowledging its own timer. Outside the running state it does not advance time.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_pend_sv_handler"></a>

#### `rtos_port_pend_sv_handler`

**Exception entry**

```c
void rtos_port_pend_sv_handler(void) __attribute__((naked));
```

ARM switch exception entry. The vector must reach this handler without changing its exception frame. Never call it as an ordinary C function.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_svc_handler"></a>

#### `rtos_port_svc_handler`

**Exception entry**

```c
void rtos_port_svc_handler(void) __attribute__((naked));
```

ARM supervisor exception entry used by the relevant startup ports. Route directly or through a naked branch. A C prologue can corrupt the expected MSP frame.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_disable_interrupts"></a>

#### `rtos_port_disable_interrupts`

**Port lowlevel**

```c
void rtos_port_disable_interrupts(void);
```

Apply the port's raw interrupt mask without allocating a saved-mask slot. Reserve this for low-level code that already owns the interrupt state.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_enable_interrupts"></a>

#### `rtos_port_enable_interrupts`

**Port lowlevel**

```c
void rtos_port_enable_interrupts(void);
```

Remove the raw interrupt mask. This is safe only when the caller is entitled to unmask interrupts. Restore a saved mask when preserving a caller's state.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_isr_priority"></a>

#### `rtos_port_isr_priority`

**Port observation**

```c
uint32_t rtos_port_isr_priority(void);
```

On Cortex-M return the encoded priority. Zero is ambiguous among thread mode, fixed exceptions and priority zero. On ESP the value is a dispatch indicator. Do not compare it with an NVIC priority there.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_get_interrupt_mask"></a>

#### `rtos_port_get_interrupt_mask`

**Port observation**

```c
uint32_t rtos_port_get_interrupt_mask(void);
```

Read the port's current interrupt mask representation. Interpret it using the selected port. A raw mask cannot establish that a blocking call is legal.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_set_interrupt_mask"></a>

#### `rtos_port_set_interrupt_mask`

**Port lowlevel**

```c
void rtos_port_set_interrupt_mask(uint32_t mask);
```

Restore a port-format mask under the low-level interrupt protocol. Arbitrary writes can release stronger protection or block the scheduler.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_get_critical_nesting"></a>

#### `rtos_port_get_critical_nesting`

**Port observation**

```c
uint32_t rtos_port_get_critical_nesting(void);
```

Read the global nesting count. A value of zero gives no information about local protection or an independently applied hardware mask.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="group-RTOS_ASSERT"></a>

### Assertions and critical-section macros

<a id="api-RTOS_ASSERT"></a>

#### `RTOS_ASSERT`

**Macro**

```c
RTOS_ASSERT(cond)
```

With assertions enabled, a false expression calls `rtos_assert_fail` with its source location. A disabled assertion skips evaluation. Keep side effects outside it.

[Declaration](../../BitRTOS/Core/Inc/rtos_config.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_config.h)

<a id="api-RTOS_ASSERT_ISR_STATE_OK"></a>

#### `RTOS_ASSERT_ISR_STATE_OK`

**Macro**

```c
RTOS_ASSERT_ISR_STATE_OK(in_isr)
```

Apply the ISR priority check to a previously sampled interrupt state. The disabled macro skips its argument. Never use it to authorize a call from a fault handler.

[Declaration](../../BitRTOS/Core/Inc/rtos_config.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_config.h)

<a id="api-RTOS_ASSERT_ISR_OK"></a>

#### `RTOS_ASSERT_ISR_OK`

**Macro**

```c
RTOS_ASSERT_ISR_OK()
```

Debug check for an interrupt above the system-call ceiling. Reads the port's interrupt state. Disabling the check does not relax the priority rule.

[Declaration](../../BitRTOS/Core/Inc/rtos_config.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_config.h)

<a id="api-RTOS_PORT_ENTER_CRITICAL"></a>

#### `RTOS_PORT_ENTER_CRITICAL`

**Macro**

```c
RTOS_PORT_ENTER_CRITICAL()
```

Enter the counted kernel critical section. Pair with the global exit on the same path. Do not wait, yield or invoke application callbacks while inside.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-RTOS_PORT_EXIT_CRITICAL"></a>

#### `RTOS_PORT_EXIT_CRITICAL`

**Macro**

```c
RTOS_PORT_EXIT_CRITICAL()
```

Leave one counted level. The outer exit restores the saved mask. An unmatched exit is a kernel error. Pair the instrumented macros even if diagnostics are currently disabled.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-RTOS_PORT_ENTER_LOCAL_CRITICAL"></a>

#### `RTOS_PORT_ENTER_LOCAL_CRITICAL`

**Port internal**

```c
RTOS_PORT_ENTER_LOCAL_CRITICAL()
```

Enter a short leaf critical section and save its returned mask in a local variable. Each nesting level needs its own value. This path leaves the global nesting count unchanged.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-RTOS_PORT_EXIT_LOCAL_CRITICAL"></a>

#### `RTOS_PORT_EXIT_LOCAL_CRITICAL`

**Port internal**

```c
RTOS_PORT_EXIT_LOCAL_CRITICAL(mask)
```

Restore the exact token from the matching local entry. Unwind in reverse order, including error paths. Never substitute a hard-coded zero.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-RTOS_PORT_IN_ISR"></a>

#### `RTOS_PORT_IN_ISR`

**Macro**

```c
RTOS_PORT_IN_ISR()
```

Test whether the port is currently handling an interrupt. Check the priority rule separately before making system calls.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-RTOS_PORT_DISABLE_INTERRUPTS"></a>

#### `RTOS_PORT_DISABLE_INTERRUPTS`

**Macro**

```c
RTOS_PORT_DISABLE_INTERRUPTS()
```

Raw port operation to mask interrupts. There is no saved state or nesting guarantee. Use the paired critical-section interface for normal kernel work.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="api-RTOS_PORT_ENABLE_INTERRUPTS"></a>

#### `RTOS_PORT_ENABLE_INTERRUPTS`

**Macro**

```c
RTOS_PORT_ENABLE_INTERRUPTS()
```

Enable interrupts with the port's raw operation. It can discard an existing mask. Never use this as the exit from a nested critical section.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_port.h)

<a id="group-SystemCoreClock"></a>

### System and kernel state

<a id="api-SystemCoreClock"></a>

#### `SystemCoreClock`

**Variable**

```c
extern uint32_t SystemCoreClock;
```

Board-supplied core frequency in Hz. Make its value accurate before starting the tick or converting DWT measurements. Coordinate clock changes with the port and measurement users.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · Target BSP or CMSIS device system file

<a id="api-rtos_port_crit_nest"></a>

#### `rtos_port_crit_nest`

**Variable**

```c
extern volatile uint32_t rtos_port_crit_nest;
```

Port-owned global critical nesting count. Observe for debugging only. Local critical sections do not contribute to it.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_port_saved_mask"></a>

#### `rtos_port_saved_mask`

**Variable**

```c
extern volatile uint32_t rtos_port_saved_mask;
```

Mask retained for the outermost counted critical section. Owned by the port. Local sections store their tokens independently.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c)

<a id="api-rtos_kernel"></a>

#### `rtos_kernel`

**Variable**

```c
extern rtos_kernel_t rtos_kernel;
```

Kernel scheduler state. It ties together current and next tasks, ready queues, delays and tick accounting. Inspect with a debugger. Never patch individual fields from an application.

[Declaration](../../BitRTOS/Core/Inc/rtos_sched.h) · [Implementation](../../BitRTOS/Core/Src/rtos_sched.c)

<a id="contracts-ipc-memory"></a>
## IPC and memory

For relative IPC waits, zero polls, 1 through INT32_MAX specify finite ticks and larger values mean indefinite waiting. The deadline constructors have different range rules. In thread mode a deadline permits an immediate attempt even at expiry. Successful deinitialization can wake blocked callers before it returns. Keep all referenced storage alive until those callers have finished.

<a id="group-rtos_sem_init"></a>

### Semaphores

<a id="api-rtos_sem_init"></a>

#### `rtos_sem_init`

**Public · Thread or kernel-aware ISR** · `init_cnt` in items, `max_cnt` in items

```c
rtos_status_t rtos_sem_init(rtos_sem_t *sem, uint32_t init_cnt, uint32_t max_cnt);
```

Set up caller-owned storage with `max_cnt > 0` and `init_cnt <= max_cnt`. An invalid range fails. Registered waiters prevent reinitialization. An idle reset replaces the previous count.

[Declaration](../../BitRTOS/Core/Inc/rtos_sem.h) · [Implementation](../../BitRTOS/IPC/rtos_sem.c)

<a id="api-rtos_sem_take"></a>

#### `rtos_sem_take`

**Public · Thread or kernel-aware ISR with zero wait** · `timeout` in ticks

```c
rtos_status_t rtos_sem_take(rtos_sem_t *sem, rtos_tick_t timeout);
```

Consume one token on success. A poll misses immediately if none is available. Allow for timeout and cancellation on a blocking take. A semaphore does not track owners. A miss returns `RTOS_ERR_TIMEOUT`. An ISR passing a nonzero timeout gets `RTOS_ERR_ISR`. A prohibited block or a canceled wait can return `RTOS_ERR_SCHED` or `RTOS_ERR_DELETED` respectively.

[Declaration](../../BitRTOS/Core/Inc/rtos_sem.h) · [Implementation](../../BitRTOS/IPC/rtos_sem.c)

<a id="api-rtos_sem_take_until"></a>

#### `rtos_sem_take_until`

**Public · Thread mode only** · `deadline` is a shared budget

```c
rtos_status_t rtos_sem_take_until(rtos_sem_t *sem, rtos_deadline_t deadline);
```

Try to consume one token before checking whether the shared budget permits waiting. Timeout or cancellation grants no token.

[Declaration](../../BitRTOS/Core/Inc/rtos_sem.h) · [Implementation](../../BitRTOS/IPC/rtos_sem.c)

<a id="api-rtos_sem_give"></a>

#### `rtos_sem_give`

**Public · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_sem_give(rtos_sem_t *sem);
```

Grant a token directly to the highest-priority waiter when possible. Otherwise increment up to the configured maximum. `RTOS_ERR_OVERFLOW` means the token could not be stored.

[Declaration](../../BitRTOS/Core/Inc/rtos_sem.h) · [Implementation](../../BitRTOS/IPC/rtos_sem.c)

<a id="api-rtos_sem_get_count"></a>

#### `rtos_sem_get_count`

**Public · Thread or kernel-aware ISR**

```c
uint32_t rtos_sem_get_count(const rtos_sem_t *sem);
```

Read the current token count. The value can change immediately and does not reserve a token. Use the result of take to decide whether to proceed.

[Declaration](../../BitRTOS/Core/Inc/rtos_sem.h) · [Implementation](../../BitRTOS/IPC/rtos_sem.c)

<a id="api-rtos_sem_deinit"></a>

#### `rtos_sem_deinit`

**Public · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_sem_deinit(rtos_sem_t *sem);
```

Close the semaphore and cancel outstanding registered takes with `RTOS_ERR_DELETED`. Stop producers and wait for callers to return before recycling the object.

[Declaration](../../BitRTOS/Core/Inc/rtos_sem.h) · [Implementation](../../BitRTOS/IPC/rtos_sem.c)

<a id="group-rtos_mutex_init"></a>

### Mutexes

<a id="api-rtos_mutex_init"></a>

#### `rtos_mutex_init`

**Public · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_mutex_init(rtos_mutex_t *mutex);
```

Register a caller-owned mutex. Reinitializing an idle registered object is permitted. A busy instance returns `RTOS_ERR_ALREADY` and a full registry returns `RTOS_ERR_NO_MEM`. Close unused instances to return their slots.

[Declaration](../../BitRTOS/Core/Inc/rtos_mutex.h) · [Implementation](../../BitRTOS/IPC/rtos_mutex.c)

<a id="api-rtos_mutex_take"></a>

#### `rtos_mutex_take`

**Public · Thread mode only** · `timeout` in ticks

```c
rtos_status_t rtos_mutex_take(rtos_mutex_t *mutex, rtos_tick_t timeout);
```

Acquire or recursively enter from a running task. Only `RTOS_OK` increments ownership depth. Contention can block and donate priority. Handle timeout, recursion overflow and deletion. Always impose a consistent lock order.

[Declaration](../../BitRTOS/Core/Inc/rtos_mutex.h) · [Implementation](../../BitRTOS/IPC/rtos_mutex.c)

<a id="api-rtos_mutex_take_until"></a>

#### `rtos_mutex_take_until`

**Public · Thread mode only** · `deadline` is a shared budget

```c
rtos_status_t rtos_mutex_take_until(rtos_mutex_t *mutex, rtos_deadline_t deadline);
```

Attempt immediate acquisition first. If the mutex is busy and the deadline has expired, return `RTOS_ERR_TIMEOUT` without donating priority. Otherwise wait with the remaining budget.

[Declaration](../../BitRTOS/Core/Inc/rtos_mutex.h) · [Implementation](../../BitRTOS/IPC/rtos_mutex.c)

<a id="api-rtos_mutex_give"></a>

#### `rtos_mutex_give`

**Public · Thread mode only**

```c
rtos_status_t rtos_mutex_give(rtos_mutex_t *mutex);
```

Only the running owner can release a level. The final release hands ownership to the highest-priority waiter if present and updates inherited priority. Pair every successful take with one give. For a live mutex a nonowner gets `RTOS_ERR_PARAM`, an ISR gets `RTOS_ERR_ISR` and a missing current task gives `RTOS_ERR_SCHED`.

[Declaration](../../BitRTOS/Core/Inc/rtos_mutex.h) · [Implementation](../../BitRTOS/IPC/rtos_mutex.c)

<a id="api-rtos_mutex_deinit"></a>

#### `rtos_mutex_deinit`

**Public · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_mutex_deinit(rtos_mutex_t *mutex);
```

Close the mutex, drop ownership and wake waiters with `RTOS_ERR_DELETED`. A handoff that has yet to complete can also be revoked. Quiesce owners first. Closing a mutex cannot roll back a partially updated resource.

[Declaration](../../BitRTOS/Core/Inc/rtos_mutex.h) · [Implementation](../../BitRTOS/IPC/rtos_mutex.c)

<a id="group-rtos_queue_init"></a>

### Queues

<a id="api-rtos_queue_init"></a>

#### `rtos_queue_init`

**Public · Thread or kernel-aware ISR** · `item_size` in bytes, `capacity` in items

```c
rtos_status_t rtos_queue_init(rtos_queue_t *queue, void *storage, uint32_t item_size, uint32_t capacity);
```

Supply a control block and a separate writable buffer of at least `item_size * capacity` bytes. Both factors must be positive and the product must fit in 32 bits. Reject overlap, address wrap and registered waiters. Successful initialization starts empty.

[Declaration](../../BitRTOS/Core/Inc/rtos_queue.h) · [Implementation](../../BitRTOS/IPC/rtos_queue.c)

<a id="api-rtos_queue_send"></a>

#### `rtos_queue_send`

**Public · Thread or kernel-aware ISR with zero wait** · `timeout` in ticks

```c
rtos_status_t rtos_queue_send(rtos_queue_t *queue, const void *item, rtos_tick_t timeout, rtos_bool_t to_front);
```

Copy one complete item to the back or, when requested, to the front. A waiting receiver can take it directly. Keep the source valid and unchanged through return. Sending a pointer copies only its value. A full poll or elapsed wait returns `RTOS_ERR_TIMEOUT`. An ISR passing nonzero wait gets `RTOS_ERR_ISR`. Keep ownership on all failed sends.

[Declaration](../../BitRTOS/Core/Inc/rtos_queue.h) · [Implementation](../../BitRTOS/IPC/rtos_queue.c)

<a id="api-rtos_queue_recv"></a>

#### `rtos_queue_recv`

**Public · Thread or kernel-aware ISR with zero wait** · `timeout` in ticks

```c
rtos_status_t rtos_queue_recv(rtos_queue_t *queue, void *item, rtos_tick_t timeout);
```

Copy one item to a writable destination on success. A blocked receive lends its destination until the call returns. Do not inspect it on failure. A freed slot may immediately admit a waiting sender. An empty poll or elapsed wait returns `RTOS_ERR_TIMEOUT`. A prohibited block returns `RTOS_ERR_SCHED`. Cancellation can return `RTOS_ERR_DELETED`.

[Declaration](../../BitRTOS/Core/Inc/rtos_queue.h) · [Implementation](../../BitRTOS/IPC/rtos_queue.c)

<a id="api-rtos_queue_send_until"></a>

#### `rtos_queue_send_until`

**Public · Thread mode only** · `deadline` is a shared budget

```c
rtos_status_t rtos_queue_send_until(rtos_queue_t *queue, const void *item, rtos_deadline_t deadline, rtos_bool_t to_front);
```

Send by value with one shared deadline. Immediate delivery can still succeed at expiry. A timeout leaves ownership with the sender. Keep the source separate from queue storage.

[Declaration](../../BitRTOS/Core/Inc/rtos_queue.h) · [Implementation](../../BitRTOS/IPC/rtos_queue.c)

<a id="api-rtos_queue_recv_until"></a>

#### `rtos_queue_recv_until`

**Public · Thread mode only** · `deadline` is a shared budget

```c
rtos_status_t rtos_queue_recv_until(rtos_queue_t *queue, void *item, rtos_deadline_t deadline);
```

Receive with the remaining budget. An available item can succeed at expiry. A miss after expiry returns `RTOS_ERR_TIMEOUT`. The destination must remain writable for the whole call.

[Declaration](../../BitRTOS/Core/Inc/rtos_queue.h) · [Implementation](../../BitRTOS/IPC/rtos_queue.c)

<a id="api-rtos_queue_get_count"></a>

#### `rtos_queue_get_count`

**Public · Thread or kernel-aware ISR**

```c
uint32_t rtos_queue_get_count(const rtos_queue_t *queue);
```

Read the buffered item count, or zero for NULL. An inactive queue may retain an old count. Only a successful receive transfers an item.

[Declaration](../../BitRTOS/Core/Inc/rtos_queue.h) · [Implementation](../../BitRTOS/IPC/rtos_queue.c)

<a id="api-rtos_queue_get_free"></a>

#### `rtos_queue_get_free`

**Public · Thread or kernel-aware ISR**

```c
uint32_t rtos_queue_get_free(const rtos_queue_t *queue);
```

Read the apparent number of free item slots. This reserves no space and cannot prove the queue is live. Check the status of the subsequent send.

[Declaration](../../BitRTOS/Core/Inc/rtos_queue.h) · [Implementation](../../BitRTOS/IPC/rtos_queue.c)

<a id="api-rtos_queue_deinit"></a>

#### `rtos_queue_deinit`

**Public · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_queue_deinit(rtos_queue_t *queue);
```

Invalidate the queue and cancel registered sends and receives with `RTOS_ERR_DELETED`. Drain or release application-owned payloads first. Wait for all users to leave before reusing storage.

[Declaration](../../BitRTOS/Core/Inc/rtos_queue.h) · [Implementation](../../BitRTOS/IPC/rtos_queue.c)

<a id="group-rtos_event_init"></a>

### Event groups

<a id="api-rtos_event_init"></a>

#### `rtos_event_init`

**Public · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_event_init(rtos_event_t *event);
```

Initialize caller-owned storage with all flags clear. Registered waiters cause `RTOS_ERR_ALREADY`. Reinitializing an idle group discards its previous flags.

[Declaration](../../BitRTOS/Core/Inc/rtos_event.h) · [Implementation](../../BitRTOS/IPC/rtos_event.c)

<a id="api-rtos_event_set"></a>

#### `rtos_event_set`

**Public · Thread or kernel-aware ISR**

```c
rtos_event_bits_t rtos_event_set(rtos_event_t *event, rtos_event_bits_t bits);
```

Set flags with a bitwise OR, then evaluate affected waiters in order. Each successful wait sees the word before its own clear-on-exit action. Later waiters see the remaining bits. The caller receives the final word. Repeated sets can coalesce.

[Declaration](../../BitRTOS/Core/Inc/rtos_event.h) · [Implementation](../../BitRTOS/IPC/rtos_event.c)

<a id="api-rtos_event_clear"></a>

#### `rtos_event_clear`

**Public · Thread or kernel-aware ISR**

```c
rtos_event_bits_t rtos_event_clear(rtos_event_t *event, rtos_event_bits_t bits);
```

Remove the requested flags from a live group. Use the low 24 bits. Clearing does not satisfy a waiting task. Return the remaining flags. Zero is also returned for a NULL or inactive group.

[Declaration](../../BitRTOS/Core/Inc/rtos_event.h) · [Implementation](../../BitRTOS/IPC/rtos_event.c)

<a id="api-rtos_event_wait"></a>

#### `rtos_event_wait`

**Public · Thread or kernel-aware ISR with zero wait** · `timeout` in ticks

```c
rtos_event_bits_t rtos_event_wait(rtos_event_t *event, rtos_event_bits_t bits, uint32_t mode, rtos_tick_t timeout);
```

Pass a nonzero mask with `RTOS_EVENT_WAIT_ANY` or `RTOS_EVENT_WAIT_ALL` and optionally `RTOS_EVENT_CLEAR_ON_EXIT`. Test the requested bits in the returned word. A poll miss or timeout can contain unrelated flags. Invalid or aborted waits can yield zero.

[Declaration](../../BitRTOS/Core/Inc/rtos_event.h) · [Implementation](../../BitRTOS/IPC/rtos_event.c)

<a id="api-rtos_event_wait_until"></a>

#### `rtos_event_wait_until`

**Public · Thread mode only** · `deadline` is a shared budget

```c
rtos_event_bits_t rtos_event_wait_until(rtos_event_t *event, rtos_event_bits_t bits, uint32_t mode, rtos_deadline_t deadline);
```

Apply the same mask test as `rtos_event_wait` using a shared deadline. An immediately satisfied condition can still succeed after expiry. A missed condition returns a snapshot. Test ANY or ALL explicitly.

[Declaration](../../BitRTOS/Core/Inc/rtos_event.h) · [Implementation](../../BitRTOS/IPC/rtos_event.c)

<a id="api-rtos_event_get"></a>

#### `rtos_event_get`

**Public · Thread or kernel-aware ISR**

```c
rtos_event_bits_t rtos_event_get(const rtos_event_t *event);
```

Read the current flag word without waiting or consuming any bits. Treat the value as a snapshot. Do not use it to test the lifetime of the group.

[Declaration](../../BitRTOS/Core/Inc/rtos_event.h) · [Implementation](../../BitRTOS/IPC/rtos_event.c)

<a id="api-rtos_event_deinit"></a>

#### `rtos_event_deinit`

**Public · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_event_deinit(rtos_event_t *event);
```

Invalidate a group and release registered waiters with a zero result. Quiesce users before recycling the control block. A stored flag value cannot establish that a group is still live.

[Declaration](../../BitRTOS/Core/Inc/rtos_event.h) · [Implementation](../../BitRTOS/IPC/rtos_event.c)

<a id="group-rtos_mempool_init"></a>

### Fixed-block pools

<a id="api-rtos_mempool_init"></a>

#### `rtos_mempool_init`

**Public · Thread or kernel-aware ISR** · `block_size` in bytes, `block_count` in items

```c
rtos_status_t rtos_mempool_init(rtos_mempool_t *pool, void *base, uint32_t block_size, uint32_t block_count);
```

Build a free list over caller-owned, pointer-aligned storage. Supply a positive size and count. The kernel raises the size to at least one pointer and rounds it up to the link alignment. Reserve this rounded stride times the count without overflow. Stop all users before rebuilding the pool.

[Declaration](../../BitRTOS/Core/Inc/rtos_mem.h) · [Implementation](../../BitRTOS/Memory/rtos_mempool.c)

<a id="api-rtos_mempool_init_indexed"></a>

#### `rtos_mempool_init_indexed`

**Public · Thread or kernel-aware ISR** · `block_size` in bytes, `block_count` in items

```c
rtos_status_t rtos_mempool_init_indexed(rtos_mempool_t *pool, void *base, uint32_t block_size, uint32_t block_count, const rtos_mempool_index_t *index);
```

Also supply a writable, disjoint bitmap of at least `ceil(block_count / 32)` words. Initialization builds the list and clears the required words under protection. The index descriptor may be temporary. Keep the bitmap, pool and backing store alive together.

[Declaration](../../BitRTOS/Core/Inc/rtos_mem.h) · [Implementation](../../BitRTOS/Memory/rtos_mempool.c)

<a id="api-rtos_mempool_alloc"></a>

#### `rtos_mempool_alloc`

**Public · Thread or kernel-aware ISR**

```c
void *rtos_mempool_alloc(rtos_mempool_t *pool);
```

Pop one fixed-size block. NULL indicates no block was obtained. Initialize its contents before publishing it. The free list uses storage inside unused blocks.

[Declaration](../../BitRTOS/Core/Inc/rtos_mem.h) · [Implementation](../../BitRTOS/Memory/rtos_mempool.c)

<a id="api-rtos_mempool_free"></a>

#### `rtos_mempool_free`

**Public · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_mempool_free(rtos_mempool_t *pool, void *block);
```

Return a block to its originating pool using the exact block address. Double return is reported as `RTOS_ERR_ALREADY`. Duplicate detection scans an ordinary free list and takes constant time with an index. A stale alias after reallocation is still unsafe.

[Declaration](../../BitRTOS/Core/Inc/rtos_mem.h) · [Implementation](../../BitRTOS/Memory/rtos_mempool.c)

<a id="api-rtos_mempool_get_free"></a>

#### `rtos_mempool_get_free`

**Public · Thread or kernel-aware ISR**

```c
uint32_t rtos_mempool_get_free(const rtos_mempool_t *pool);
```

Read the number of currently free blocks, or zero for NULL. There is no reservation or initialization check. Keep the pool alive during the read.

[Declaration](../../BitRTOS/Core/Inc/rtos_mem.h) · [Implementation](../../BitRTOS/Memory/rtos_mempool.c)

<a id="group-rtos_heap_init"></a>

### General heap

<a id="api-rtos_heap_init"></a>

#### `rtos_heap_init`

**Public · Thread mode only**

```c
rtos_status_t rtos_heap_init(void);
```

Initialize the configured heap once. Repeated initialization preserves live blocks. The region must accommodate an eight-byte header and a minimum 16-byte payload and fit the size field. Check the status before allocating. The smallest allocation can occupy 16 bytes including its header.

Requires `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_heap.h) · [Implementation](../../BitRTOS/Memory/rtos_heap.c)

<a id="api-rtos_heap_alloc"></a>

#### `rtos_heap_alloc`

**Public · Thread or kernel-aware ISR** · `size` in bytes

```c
void *rtos_heap_alloc(uint32_t size);
```

Allocate a nonzero byte count from the initialized heap. The first fitting range is used in address order. Payloads are aligned to eight bytes and remain uninitialized. A null result transfers no ownership.

Requires `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_heap.h) · [Implementation](../../BitRTOS/Memory/rtos_heap.c)

<a id="api-rtos_heap_free"></a>

#### `rtos_heap_free`

**Public · Thread or kernel-aware ISR**

```c
void rtos_heap_free(void *ptr);
```

Return the original payload pointer exactly once. NULL is a no-op. The allocator can merge with the immediate free block on the right. An interior, foreign or stale pointer violates the contract even when a check happens to catch it.

Requires `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_heap.h) · [Implementation](../../BitRTOS/Memory/rtos_heap.c)

<a id="api-rtos_heap_get_free"></a>

#### `rtos_heap_get_free`

**Public · Thread or kernel-aware ISR**

```c
uint32_t rtos_heap_get_free(void);
```

Read the sum of free payload bytes. Block headers consume space. A fragmented heap can reject a request below this total.

Requires `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_heap.h) · [Implementation](../../BitRTOS/Memory/rtos_heap.c)

<a id="api-rtos_heap_get_max_alloc"></a>

#### `rtos_heap_get_max_alloc`

**Public · Thread or kernel-aware ISR**

```c
uint32_t rtos_heap_get_max_alloc(void);
```

Query the largest request that could fit after coalescing adjacent free blocks, including reusable header space. The query may scan the heap and makes no reservation. Use it on a slow diagnostic path.

Requires `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_heap.h) · [Implementation](../../BitRTOS/Memory/rtos_heap.c)

<a id="api-rtos_heap_get_alloc_count"></a>

#### `rtos_heap_get_alloc_count`

**Public · Thread or kernel-aware ISR**

```c
uint32_t rtos_heap_get_alloc_count(void);
```

Read the count of successful allocations. Account for counter wrap when comparing snapshots. This is a cumulative counter.

Requires `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_heap.h) · [Implementation](../../BitRTOS/Memory/rtos_heap.c)

<a id="api-rtos_heap_get_free_count"></a>

#### `rtos_heap_get_free_count`

**Public · Thread or kernel-aware ISR**

```c
uint32_t rtos_heap_get_free_count(void);
```

Read the cumulative number of effective frees. Compare with the allocation count at a quiescent point and account for wrap.

Requires `RTOS_CONFIG_USE_HEAP=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_heap.h) · [Implementation](../../BitRTOS/Memory/rtos_heap.c)

<a id="contracts-services-usb"></a>
## Services, diagnostics and USB

An ordinary timer command can wait up to 100 ticks for queue space. An eligible ISR never waits. The service task applies commands synchronously after its already accepted prefix. Keep callbacks short and nonblocking. USB adapter waits in ticks differ from the millisecond timeouts at the device and CherryUSB boundaries.

<a id="group-rtos_timer_create"></a>

### Software timers

<a id="api-rtos_timer_create"></a>

#### `rtos_timer_create`

**Application · Thread or kernel-aware ISR** · `period` in ticks

```c
rtos_status_t rtos_timer_create(rtos_timer_t *timer, const char *name, rtos_timer_cb_t callback, void *arg, rtos_tick_t period, rtos_timer_mode_t mode);
```

Initialize a caller-owned timer with a callback, borrowed argument, optional name, valid period and one-shot or periodic mode. Creation leaves it stopped. An active or currently executing instance at this address is rejected. Keep all borrowed storage alive.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_start"></a>

#### `rtos_timer_start`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_timer_start(rtos_timer_t *timer);
```

Request start or restart relative to the tick when the service applies the command. An accepted command can wait in the FIFO. Use absolute start when queueing delay must not shift the intended phase.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_start_at"></a>

#### `rtos_timer_start_at`

**Application · Thread or kernel-aware ISR** · `deadline` is an absolute tick

```c
rtos_status_t rtos_timer_start_at(rtos_timer_t *timer, rtos_tick_t deadline);
```

Pass an absolute tick within the forward half range, including now. Zero is an ordinary timestamp. A late service invocation fires once and advances a periodic timer to its next future phase.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_fence_submit"></a>

#### `rtos_timer_fence_submit`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_timer_fence_submit(uint32_t *ticket);
```

Submit a nonblocking FIFO fence. Only success writes a nonzero ticket. If the queue is full, let the service run and retry. Exclude concurrent producers before relying on the fence for shutdown. A NULL output returns `RTOS_ERR_PARAM` and an uninitialized service returns `RTOS_ERR_SCHED`.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_fence_poll"></a>

#### `rtos_timer_fence_poll`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_timer_fence_poll(uint32_t ticket);
```

Poll a nonzero ticket issued during this boot before half the ticket range passes. Retry `RTOS_ERR_BUSY` later. Success covers preceding commands and callback cleanup at the fence. Work launched by a callback may still be running.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_stop"></a>

#### `rtos_timer_stop`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_timer_stop(rtos_timer_t *timer);
```

Request removal from the active list. Stopping in the callback prevents automatic periodic reinsertion. An accepted external stop gives no proof that an earlier callback has returned.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_change_period"></a>

#### `rtos_timer_change_period`

**Application · Thread or kernel-aware ISR** · `period` in ticks

```c
rtos_status_t rtos_timer_change_period(rtos_timer_t *timer, rtos_tick_t period);
```

Set a period of 1 through INT32_MAX ticks. When applied to an active timer, restart from command processing time. A stopped timer remains stopped. A timer inside its callback has already left the active list.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_delete"></a>

#### `rtos_timer_delete`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_timer_delete(rtos_timer_t *timer);
```

Request deletion. The normal success result means the command was accepted. Stop new submissions and use a subsequent fence before reclaiming storage. A callback can still be in progress.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_service_task"></a>

#### `rtos_timer_service_task`

**Internal task entry**

```c
void rtos_timer_service_task(void *arg);
```

Shared timer loop. Run callbacks serially, drain a bounded prefix of accepted commands and reinsert periodic timers on their original phase. A long callback delays all other timers.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="api-rtos_timer_init"></a>

#### `rtos_timer_init`

**Initialization internal · Thread mode only**

```c
rtos_status_t rtos_timer_init(void);
```

Kernel startup hook that builds the command queue and static service task. Repeated successful initialization returns `RTOS_ERR_ALREADY`. Propagate queue or task creation failures.

[Declaration](../../BitRTOS/Core/Inc/rtos_timer.h) · [Implementation](../../BitRTOS/Services/rtos_timer.c)

<a id="group-rtos_diag_start"></a>

### Diagnostic windows

<a id="api-rtos_diag_start"></a>

#### `rtos_diag_start`

**Application · Thread mode only**

```c
rtos_status_t rtos_diag_start(uint32_t limit);
```

Begin a fresh session from a running, unmasked task. A zero threshold disables the long-section trigger and is required for a tick-only build. A positive raw-counter limit must fit in 31 bits. Stop an active session before restarting. Check for clock setup or session-number errors.

Requires `RTOS_CONFIG_USE_DIAG=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_diag.h) · [Implementation](../../BitRTOS/Services/rtos_diag.c)

<a id="api-rtos_diag_stop"></a>

#### `rtos_diag_stop`

**Application · Thread mode only**

```c
rtos_status_t rtos_diag_stop(void);
```

Freeze the active session from an unmasked task. Read its snapshot and records while stopped. Stopping without a running session returns a scheduler error.

Requires `RTOS_CONFIG_USE_DIAG=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_diag.h) · [Implementation](../../BitRTOS/Services/rtos_diag.c)

<a id="api-rtos_diag_mark"></a>

#### `rtos_diag_mark`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_diag_mark(uint16_t flow, uint32_t sequence, rtos_diag_stage_t stage, rtos_status_t status);
```

Record a stage for a nonzero flow ID and an application sequence number. Use BEGIN, IRQ, PUBLISH, TAKE and DONE to follow an operation. IRQ marks belong in the ISR. The ring overwrites its oldest records. Check the returned status before relying on a mark. Supply the actual BitRTOS status in the range −10 through 0. A sequence of zero is valid.

Requires `RTOS_CONFIG_USE_DIAG=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_diag.h) · [Implementation](../../BitRTOS/Services/rtos_diag.c)

<a id="api-rtos_diag_snapshot"></a>

#### `rtos_diag_snapshot`

**Application · Thread mode only**

```c
rtos_status_t rtos_diag_snapshot(rtos_diag_report_t *report);
```

Copy bounded statistics for the current or stopped session. Inspect clock state and loss counters before interpreting durations. Take the snapshot before starting another session.

Requires `RTOS_CONFIG_USE_DIAG=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_diag.h) · [Implementation](../../BitRTOS/Services/rtos_diag.c)

<a id="api-rtos_diag_read"></a>

#### `rtos_diag_read`

**Application · Thread mode only**

```c
rtos_status_t rtos_diag_read(uint32_t session, uint32_t index, rtos_diag_event_t *event);
```

Read a record from a specific session using a one-based index. A stale session returns `RTOS_ERR_DELETED` and an overwritten record returns `RTOS_ERR_OVERFLOW`. Start at the overwritten count plus one. Errors leave the destination unchanged.

Requires `RTOS_CONFIG_USE_DIAG=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_diag.h) · [Implementation](../../BitRTOS/Services/rtos_diag.c)

<a id="api-rtos_diag_counter"></a>

#### `rtos_diag_counter`

**BSP**

```c
uint32_t rtos_diag_counter(void);
```

Board hook for the optional diagnostic clock. Supply a nonblocking, monotonically increasing 32-bit reading that wraps naturally. It must also work with interrupts masked. Do not call back into the RTOS.

Requires `RTOS_CONFIG_USE_DIAG=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_diag.h) · BSP when RTOS_CONFIG_DIAG_CLOCK=RTOS_DIAG_CLOCK_BSP

<a id="api-rtos_diag_lock"></a>

#### `rtos_diag_lock`

**Port internal**

```c
uint32_t rtos_diag_lock(const char *file, uint32_t line, rtos_bool_t local);
```

Instrumentation for the critical entry macros. Takes a persistent source name, line and scope. Acquires protection and attributes the outer window to its entry. Retain the mask for a local exit.

Requires `RTOS_CONFIG_USE_DIAG=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Services/rtos_diag.c)

<a id="api-rtos_diag_unlock"></a>

#### `rtos_diag_unlock`

**Port internal**

```c
void rtos_diag_unlock(uint32_t saved, rtos_bool_t local);
```

Match the instrumented entry, finish any outer timing sample and release protection using the same scope. Never mix a raw primitive and a diagnostic macro in one pair.

Requires `RTOS_CONFIG_USE_DIAG=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_port.h) · [Implementation](../../BitRTOS/Services/rtos_diag.c)

<a id="group-rtos_perf_init"></a>

### Performance monitoring

<a id="api-rtos_perf_init"></a>

#### `rtos_perf_init`

**Initialization internal**

```c
rtos_status_t rtos_perf_init(void);
```

Initialize performance accounting during kernel initialization. Clears the registry and previous baselines. Never race this operation with task creation or sampling.

Alternate declaration or stub

```c
#define rtos_perf_init() ((rtos_status_t)RTOS_OK)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_reset"></a>

#### `rtos_perf_reset`

**Application · Thread mode only**

```c
void rtos_perf_reset(void);
```

Advance accounting baselines at a common sample time. Cumulative totals, task registrations and the running hardware counter survive. Coordinate resets with other observers.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1`.

Alternate declaration or stub

```c
#define rtos_perf_reset() ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_get_system"></a>

#### `rtos_perf_get_system`

**Application · Thread mode only**

```c
rtos_status_t rtos_perf_get_system(rtos_perf_system_t *stats);
```

Fill a system snapshot and advance the accounting window when hot-path statistics are enabled. Take consecutive samples from one observer at meaningful intervals. A NULL destination is an error.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1`.

Alternate declaration or stub

```c
#define rtos_perf_get_system(s) ((void)(s), (rtos_status_t)RTOS_ERR_PARAM)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_get_memory"></a>

#### `rtos_perf_get_memory`

**Application · Thread mode only**

```c
rtos_status_t rtos_perf_get_memory(rtos_perf_memory_t *stats);
```

Write aggregate statistics for registered fixed-block pools. Provide a writable result. This excludes unregistered pools and cannot be used to infer free SRAM or general heap capacity.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1`.

Alternate declaration or stub

```c
#define rtos_perf_get_memory(s) ((void)(s), (rtos_status_t)RTOS_ERR_PARAM)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_get_task"></a>

#### `rtos_perf_get_task`

**Application · Thread mode only**

```c
rtos_status_t rtos_perf_get_task(rtos_tcb_t *tcb, rtos_perf_task_t *stats);
```

Sample a live task or pass NULL for the current task. Supply a writable result. An unregistered task or missing current task fails without a sample. An invalid saved stack pointer is reported conservatively as fully used.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1`.

Alternate declaration or stub

```c
#define rtos_perf_get_task(t, s) ((void)(t), (void)(s), (rtos_status_t)RTOS_ERR_PARAM)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_task_registry_count"></a>

#### `rtos_perf_task_registry_count`

**Internal observer**

```c
uint32_t rtos_perf_task_registry_count(void);
```

Read the current number of performance registry entries. Sequential reads of the count and individual entries do not form a consistent snapshot.

Alternate declaration or stub

```c
#define rtos_perf_task_registry_count() (0U)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_task_at"></a>

#### `rtos_perf_task_at`

**Internal observer**

```c
rtos_tcb_t *rtos_perf_task_at(uint32_t index);
```

Return a borrowed TCB at the specified zero-based observation index or NULL if out of range. The registry can reorder. Protect the entire lookup and use against deletion.

Alternate declaration or stub

```c
#define rtos_perf_task_at(i) ((rtos_tcb_t *)NULL)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_get_all_tasks"></a>

#### `rtos_perf_get_all_tasks`

**Application · Thread mode only** · `max_count` in items

```c
rtos_status_t rtos_perf_get_all_tasks(rtos_perf_task_t *stats_array, uint32_t max_count, uint32_t *actual_count);
```

Copy at most `max_count` registered tasks into caller-owned rows at one sample time. Supply capacity in rows. Use `actual_count` to detect how many were written. Stack scans extend the protected interval. Prefer the basic query for frequent sampling. A NULL array or zero capacity is invalid. The count output is optional.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1`.

Alternate declaration or stub

```c
#define rtos_perf_get_all_tasks(a, m, c) ((void)(a), (void)(m), (void)(c), (rtos_status_t)RTOS_ERR_PARAM)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_get_all_tasks_basic"></a>

#### `rtos_perf_get_all_tasks_basic`

**Application · Thread mode only** · `max_count` in items

```c
rtos_status_t rtos_perf_get_all_tasks_basic(rtos_perf_task_t *stats_array, uint32_t max_count, uint32_t *actual_count);
```

Sample the same registry without walking stack fill patterns. Use a nonempty output array and retain each row's ID if requesting a later incremental stack scan. Row order can change on deletion.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1`.

Alternate declaration or stub

```c
#define rtos_perf_get_all_tasks_basic(a, m, c) ((void)(a), (void)(m), (void)(c), (rtos_status_t)RTOS_ERR_PARAM)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_scan_stack"></a>

#### `rtos_perf_scan_stack`

**Application · Thread mode only** · `budget_words` in 32-bit words

```c
rtos_status_t rtos_perf_scan_stack(uint32_t index, uint32_t task_id, uint32_t budget_words, uint32_t *cursor_words, uint32_t *free_bytes);
```

Pass the row index and task ID from a basic sample, a positive word budget and two distinct writable outputs. Start the cursor at zero. On `RTOS_ERR_BUSY` retain the cursor and retry. On success read free bytes and restart at zero. Concurrent stack growth can make the estimate optimistic.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1`.

Alternate declaration or stub

```c
#define rtos_perf_scan_stack(i, t, b, c, f) ((void)(i), (void)(t), (void)(b), (void)(c), (void)(f), (rtos_status_t)RTOS_ERR_PARAM)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_get_cpu_usage"></a>

#### `rtos_perf_get_cpu_usage`

**Application · Thread or kernel-aware ISR**

```c
uint32_t rtos_perf_get_cpu_usage(void);
```

Read the cached CPU load in hundredths of a percent. A system snapshot refreshes the value. Zero can also mean that hot-path accounting is disabled or has yet to run.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1` and `RTOS_CONFIG_PERF_HOTPATH_STATS=1`.

Alternate declaration or stub

```c
#define rtos_perf_get_cpu_usage() (0U)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_get_switch_rate"></a>

#### `rtos_perf_get_switch_rate`

**Application · Thread or kernel-aware ISR**

```c
uint32_t rtos_perf_get_switch_rate(void);
```

Read the latest cached number of context switches per second. Request a system snapshot to advance the measurement window.

Active with `RTOS_CONFIG_USE_PERF_MONITOR=1` and `RTOS_CONFIG_PERF_HOTPATH_STATS=1`.

Alternate declaration or stub

```c
#define rtos_perf_get_switch_rate() (0U)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_get_cycles"></a>

#### `rtos_perf_get_cycles`

**Internal timing**

```c
uint32_t rtos_perf_get_cycles(void);
```

Read the raw 32-bit DWT count or the current tick in fallback mode. Initialize the clock first. Subtract samples from the same clock using unsigned arithmetic within one wrap.

Alternate declaration or stub

```c
#define rtos_perf_get_cycles() (0U)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_init_cycles"></a>

#### `rtos_perf_init_cycles`

**Internal timing**

```c
void rtos_perf_init_cycles(void);
```

Set up the timing source at startup. DWT initialization enables tracing and resets CYCCNT. Tick fallback requires no hardware operation. Coordinate DWT ownership with the board.

Alternate declaration or stub

```c
#define rtos_perf_init_cycles() ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_cycles_to_us"></a>

#### `rtos_perf_cycles_to_us`

**Internal timing**

```c
uint32_t rtos_perf_cycles_to_us(uint32_t cycles);
```

Convert a delta from the active performance clock to whole microseconds, rounding down. Use SystemCoreClock for DWT or the configured tick rate for tick timing. Zero frequency yields zero. The result is 32-bit.

Alternate declaration or stub

```c
#define rtos_perf_cycles_to_us(c) (0U)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_on_context_switch"></a>

#### `rtos_perf_on_context_switch`

**Internal kernel hook**

```c
void rtos_perf_on_context_switch(rtos_tcb_t *prev, rtos_tcb_t *next);
```

Scheduler commit hook. Charge elapsed time to the outgoing task and update dispatch, idle and switch counters under kernel protection. A pending switch alone is insufficient.

Alternate declaration or stub

```c
#define rtos_perf_on_context_switch(p, n) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_on_pend_switch"></a>

#### `rtos_perf_on_pend_switch`

**Internal kernel hook**

```c
void rtos_perf_on_pend_switch(void);
```

Record when the port requests a context switch. The switch hook later uses this timestamp to measure dispatch delay.

Alternate declaration or stub

```c
#define rtos_perf_on_pend_switch() ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_on_task_created"></a>

#### `rtos_perf_on_task_created`

**Internal kernel hook**

```c
void rtos_perf_on_task_created(rtos_tcb_t *tcb);
```

Set up accounting for a newly constructed TCB and optionally fill unused stack space. A full observation table can omit the new task without failing creation.

Alternate declaration or stub

```c
#define rtos_perf_on_task_created(t) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_on_task_deleted"></a>

#### `rtos_perf_on_task_deleted`

**Internal kernel hook**

```c
void rtos_perf_on_task_deleted(rtos_tcb_t *tcb);
```

Remove a task's observation row by replacing it with the last entry. This can change another task's index. Stack and TCB reclamation belong to task deletion.

Alternate declaration or stub

```c
#define rtos_perf_on_task_deleted(t) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_register_pool"></a>

#### `rtos_perf_register_pool`

**Internal observer**

```c
void rtos_perf_register_pool(rtos_mempool_t *pool);
```

Called when a pool is initialized. Duplicate or excess registrations may be ignored. There is no unregister operation. Keep registered control blocks valid through the last memory snapshot.

Alternate declaration or stub

```c
#define rtos_perf_register_pool(p) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="api-rtos_perf_on_scheduler_start"></a>

#### `rtos_perf_on_scheduler_start`

**Internal kernel hook**

```c
void rtos_perf_on_scheduler_start(void);
```

Start the measurement window and initialize aggregate counters and caches. Preserve registrations created before the scheduler started.

Alternate declaration or stub

```c
#define rtos_perf_on_scheduler_start() ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_perf.h) · [Implementation](../../BitRTOS/Services/rtos_perf.c)

<a id="group-rtos_usb_timeout_ticks"></a>

### USB operating system adapter

<a id="api-rtos_usb_timeout_ticks"></a>

#### `rtos_usb_timeout_ticks`

**Conversion inline** · `ms` in milliseconds

```c
static inline rtos_tick_t rtos_usb_timeout_ticks(uint32_t ms)
```

Round milliseconds up to ticks with a wide intermediate. Preserve the forever sentinel and clamp finite results to INT32_MAX. This conversion performs no wait.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/Core/Inc/rtos_usb.h)

<a id="api-rtos_usb_sem_create"></a>

#### `rtos_usb_sem_create`

**OSAL adapter · Thread or kernel-aware ISR** · `init_count` in items, `max_count` in items

```c
rtos_usb_sem_t *rtos_usb_sem_create(uint32_t init_count, uint32_t max_count);
```

Reserve a fixed semaphore slot. The effective maximum is at least one and at least the initial count. NULL indicates exhaustion or initialization failure.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_sem_delete"></a>

#### `rtos_usb_sem_delete`

**OSAL adapter · Thread or kernel-aware ISR**

```c
void rtos_usb_sem_delete(rtos_usb_sem_t *sem);
```

Deactivate the semaphore, cancel registered waits and release its slot. NULL is ignored. Keep stale handles away from subsequently reused slots.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_sem_take"></a>

#### `rtos_usb_sem_take`

**OSAL adapter · Thread or kernel-aware ISR with zero wait** · `timeout` in ticks

```c
rtos_status_t rtos_usb_sem_take(rtos_usb_sem_t *sem, rtos_tick_t timeout);
```

Take a token with a kernel tick timeout and return the native kernel result. The object must remain valid through the entire wait.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_sem_give"></a>

#### `rtos_usb_sem_give`

**OSAL adapter · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_usb_sem_give(rtos_usb_sem_t *sem);
```

Signal the underlying semaphore and return its status, including overflow. A NULL handle is rejected.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_sem_reset"></a>

#### `rtos_usb_sem_reset`

**OSAL adapter · Thread or kernel-aware ISR**

```c
void rtos_usb_sem_reset(rtos_usb_sem_t *sem);
```

Clear available tokens under protection. Pending waiters remain registered. This does not cancel current waits or rebuild the semaphore.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_mutex_create"></a>

#### `rtos_usb_mutex_create`

**OSAL adapter · Thread or kernel-aware ISR**

```c
rtos_usb_mutex_t *rtos_usb_mutex_create(void);
```

Reserve and initialize a mutex in the adapter's fixed table. A full table or kernel initialization failure returns NULL. Use the matching adapter delete function.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_mutex_delete"></a>

#### `rtos_usb_mutex_delete`

**OSAL adapter · Thread or kernel-aware ISR**

```c
void rtos_usb_mutex_delete(rtos_usb_mutex_t *mutex);
```

Close the mutex and return its slot. The wrapper discards the kernel status. Exclude owners, new callers and outstanding operations before reuse.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_mutex_take"></a>

#### `rtos_usb_mutex_take`

**OSAL adapter · Thread mode only**

```c
rtos_status_t rtos_usb_mutex_take(rtos_usb_mutex_t *mutex);
```

Acquire recursively or wait indefinitely. Only a running task may call this operation. Avoid holding resources needed by the owner or the service that can unblock it.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_mutex_give"></a>

#### `rtos_usb_mutex_give`

**OSAL adapter · Thread mode only**

```c
rtos_status_t rtos_usb_mutex_give(rtos_usb_mutex_t *mutex);
```

Release one recursion level as the current owner. A NULL handle is an error. The adapter propagates the kernel mutex status.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_mq_create"></a>

#### `rtos_usb_mq_create`

**OSAL adapter · Thread or kernel-aware ISR** · `max_msgs` in items

```c
rtos_usb_mq_t *rtos_usb_mq_create(uint32_t max_msgs);
```

Reserve a queue slot with positive depth within its embedded capacity. Each item is one `uintptr_t`. NULL means invalid depth, exhaustion or initialization failure.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_mq_delete"></a>

#### `rtos_usb_mq_delete`

**OSAL adapter · Thread or kernel-aware ISR**

```c
void rtos_usb_mq_delete(rtos_usb_mq_t *mq);
```

Deactivate the queue and release the adapter slot. Drain owned messages first. Deletion cannot free objects referenced by queued addresses. Stop all concurrent users before reuse.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_mq_send"></a>

#### `rtos_usb_mq_send`

**OSAL adapter · Thread or kernel-aware ISR with zero wait** · `timeout` in ticks

```c
rtos_status_t rtos_usb_mq_send(rtos_usb_mq_t *mq, uintptr_t addr, rtos_tick_t timeout);
```

Append one address-sized value, waiting up to the supplied tick budget. The pointed-to data is never copied. Retain ownership on failure.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_mq_recv"></a>

#### `rtos_usb_mq_recv`

**OSAL adapter · Thread or kernel-aware ISR with zero wait** · `timeout` in ticks

```c
rtos_status_t rtos_usb_mq_recv(rtos_usb_mq_t *mq, uintptr_t *addr, rtos_tick_t timeout);
```

Receive a single address-sized value with a tick timeout. Use the destination only on success. The queue imposes no lifetime protocol on the referenced data.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_thread_create"></a>

#### `rtos_usb_thread_create`

**OSAL adapter · Thread mode only** · `stack_size` in 32-bit words

```c
rtos_usb_thread_t *rtos_usb_thread_create(const char *name, uint32_t stack_size, rtos_prio_t prio, rtos_task_func_t entry, void *arg);
```

Create a task in an adapter slot with an embedded stack. Stack size is in words. Zero or an excessive request selects the slot maximum and small requests are raised to the minimum. NULL indicates failure. Check actual stack requirements first.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_thread_delete"></a>

#### `rtos_usb_thread_delete`

**OSAL adapter · Thread mode only**

```c
void rtos_usb_thread_delete(rtos_usb_thread_t *thread);
```

Delete the corresponding task. A self-deleting task's slot cannot be reclaimed while its stack is current. The void wrapper provides no confirmation that deletion succeeded.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_thread_schedule_other"></a>

#### `rtos_usb_thread_schedule_other`

**OSAL adapter · Thread mode only**

```c
void rtos_usb_thread_schedule_other(void);
```

Temporarily lower the running task's base priority, yield and restore its saved base. Inheritance and other ready tasks determine who actually runs.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_timer_create"></a>

#### `rtos_usb_timer_create`

**OSAL adapter · Thread or kernel-aware ISR** · `ms` in milliseconds

```c
rtos_usb_timer_t *rtos_usb_timer_create(const char *name, uint32_t ms, rtos_timer_cb_t cb, void *arg, bool is_periodic);
```

Allocate a stopped adapter timer with a valid callback and a finite, positive millisecond period. NULL indicates invalid parameters, unavailable slots or a kernel creation failure.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_timer_delete"></a>

#### `rtos_usb_timer_delete`

**OSAL adapter · Thread or kernel-aware ISR**

```c
void rtos_usb_timer_delete(rtos_usb_timer_t *timer);
```

Discard the result of the checked delete operation. A void return gives no assurance that deletion entered the queue. Use the checked variant for recovery.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_timer_delete_checked"></a>

#### `rtos_usb_timer_delete_checked`

**OSAL adapter · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_usb_timer_delete_checked(rtos_usb_timer_t *timer);
```

Return the native deletion status and release the adapter reservation only on acceptance. Failure keeps the slot reserved. Coordinate callback lifetime separately even after success.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_timer_start"></a>

#### `rtos_usb_timer_start`

**OSAL adapter · Thread or kernel-aware ISR**

```c
void rtos_usb_timer_start(rtos_usb_timer_t *timer);
```

Forward a start command and discard its status. A full queue can prevent acceptance. Use the kernel timer interface when positive confirmation is needed.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_timer_stop"></a>

#### `rtos_usb_timer_stop`

**OSAL adapter · Thread or kernel-aware ISR**

```c
void rtos_usb_timer_stop(rtos_usb_timer_t *timer);
```

Forward a stop command and discard its status. Do not reclaim callback arguments just because the call returned.

Requires `RTOS_CONFIG_USE_USB=1`.

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="group-rtos_usb_init"></a>

### USB device and transfers

<a id="api-rtos_usb_init"></a>

#### `rtos_usb_init`

**Application · Thread mode only**

```c
rtos_status_t rtos_usb_init(void);
```

Initialize USB adapter object pools, IRQ mappings and the two fixed-block pools. Run before IRQ enable and check the result. This step alone cannot establish a USB connection.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_init() ((rtos_status_t)RTOS_OK)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_register_isr"></a>

#### `rtos_usb_register_isr`

**Application · Thread or kernel-aware ISR**

```c
rtos_status_t rtos_usb_register_isr(uint32_t irqn, rtos_usb_isr_handler_t handler, void *arg);
```

Register a non-NULL handler and argument for an IRQ number. Reusing the number replaces the pair. A full table rejects a new number. Configure hardware routing and priority separately.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_register_isr(irqn, h, arg) ((rtos_status_t)RTOS_OK)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_irq_dispatch"></a>

#### `rtos_usb_irq_dispatch`

**Application · Kernel-aware IRQ entry only**

```c
void rtos_usb_irq_dispatch(uint32_t irqn);
```

Snapshot the registered handler and argument together and invoke the handler after leaving the lookup critical section. Unknown IRQs are ignored. Keep a replaced argument valid through any call in flight.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_irq_dispatch(irqn) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_malloc"></a>

#### `rtos_usb_malloc`

**Application · Thread or kernel-aware ISR** · `size` in bytes

```c
void *rtos_usb_malloc(size_t size);
```

Allocate 1–64 bytes from the small USB pool or 65–512 from the large one. Zero, oversize or exhaustion returns NULL. The pools do not borrow from one another. Check DMA alignment independently.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_malloc(size) ((void *)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_free"></a>

#### `rtos_usb_free`

**Application · Thread or kernel-aware ISR**

```c
void rtos_usb_free(void *ptr);
```

Return an exact USB allocation to its original pool. NULL is ignored. This void interface gives no ownership or duplicate-return confirmation. Never mix it with the kernel or C heap.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_free(ptr) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_msleep"></a>

#### `rtos_usb_msleep`

**Application · Thread mode only** · `ms` in milliseconds

```c
void rtos_usb_msleep(uint32_t ms);
```

Convert milliseconds to scheduler ticks and delay the current task. Zero yields. There is no completion status or guarantee of exact wall-clock timing.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_msleep(ms) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-rtos_usb_cdc_init"></a>

#### `rtos_usb_cdc_init`

**Application · Thread mode only**

```c
rtos_status_t rtos_usb_cdc_init(uint8_t busid, uintptr_t reg_base);
```

Initialize the USB device for the specified controller register base and bus. Prepare clocks, pins, memory and IRQ wiring first. Check the status before enabling traffic. Controller polling is bounded but board delay hooks affect elapsed time.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_cdc_init(busid, reg_base) ((rtos_status_t)RTOS_OK)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-rtos_usb_cdc_isr"></a>

#### `rtos_usb_cdc_isr`

**Application · Kernel-aware IRQ entry only**

```c
void rtos_usb_cdc_isr(uint8_t busid);
```

Forward one legal USB interrupt to the device stack. Choose one vector route. Dispatching the same event through both the board glue and this entry can consume it twice.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_cdc_isr(busid) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-rtos_usb_cdc_is_connected"></a>

#### `rtos_usb_cdc_is_connected`

**Application · Thread or kernel-aware ISR**

```c
bool rtos_usb_cdc_is_connected(uint8_t busid);
```

Read the configured state for a bus. Reset, disconnection or deconfiguration clears it. True does not prove a host program has opened the serial port.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_cdc_is_connected(busid) ((bool)false)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-rtos_usb_cdc_write"></a>

#### `rtos_usb_cdc_write`

**Application · Thread mode only** · `timeout_ms` in milliseconds, `len` in bytes

```c
int rtos_usb_cdc_write(uint8_t busid, const uint8_t *data, uint32_t len, uint32_t timeout_ms);
```

Serialize transmission and share one budget across acquisition, earlier completion and all chunks. Use the completed byte count. A zero timeout can launch work without observing completion. Do not blindly replay an entire partially reported frame.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_cdc_write(busid, d, l, t) ((int)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-rtos_usb_cdc_read"></a>

#### `rtos_usb_cdc_read`

**Application · Thread mode only** · `timeout_ms` in milliseconds, `len` in bytes

```c
int rtos_usb_cdc_read(uint8_t busid, uint8_t *buf, uint32_t len, uint32_t timeout_ms);
```

Read a byte stream, up to the supplied capacity, using one millisecond timeout budget. Use the returned byte count. Zero can mean timeout, invalid input or session change. No packet boundary or per-reader reservation is preserved. Pass zero to poll or `UINT32_MAX` to wait indefinitely.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_cdc_read(busid, b, l, t) ((int)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-rtos_usb_cdc_available"></a>

#### `rtos_usb_cdc_available`

**Application · Thread or kernel-aware ISR**

```c
uint32_t rtos_usb_cdc_available(uint8_t busid);
```

Read buffered CDC receive bytes for this bus, or zero for an invalid bus. Another reader may consume them before the next read.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_cdc_available(busid) ((uint32_t)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-rtos_usb_cdc_flush_rx"></a>

#### `rtos_usb_cdc_flush_rx`

**Application · Thread or kernel-aware ISR**

```c
void rtos_usb_cdc_flush_rx(uint8_t busid);
```

Drop buffered RX bytes and the outstanding receive indication together. Existing waiters and the OUT endpoint remain in place. An invalid bus is ignored.

Active with `RTOS_CONFIG_USE_USB=1`.

Alternate declaration or stub

```c
#define rtos_usb_cdc_flush_rx(busid) ((void)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-rtos_usb_msc_get_stats"></a>

#### `rtos_usb_msc_get_stats`

**Application · Thread or kernel-aware ISR**

```c
void rtos_usb_msc_get_stats(uint8_t busid, uint32_t *reads, uint32_t *writes);
```

Write cumulative sector counts to the requested outputs. The MSC-disabled implementation writes zeros. The counters describe the RAM disk and do not imply durable storage.

Active with `RTOS_CONFIG_USE_USB=1` and `RTOS_CONFIG_USB_USE_MSC=1`.

Alternate declaration or stub

```c
static inline void rtos_usb_msc_get_stats(uint8_t busid, uint32_t *reads, uint32_t *writes)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_msc.c)

<a id="api-rtos_usb_hid_write"></a>

#### `rtos_usb_hid_write`

**Application · Thread mode only** · `timeout_ms` in milliseconds, `len` in bytes

```c
int rtos_usb_hid_write(uint8_t busid, const uint8_t *data, uint32_t len, uint32_t timeout_ms);
```

Copy a report into USB transmission storage. The driver can truncate it to its report capacity. The returned length reflects successful completion. A zero result can mean unsupported HID, timeout or transfer failure.

Active with `RTOS_CONFIG_USE_USB=1` and `RTOS_CONFIG_USB_USE_HID=1`.

Alternate declaration or stub

```c
#define rtos_usb_hid_write(busid, d, l, t) ((int)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-rtos_usb_hid_read"></a>

#### `rtos_usb_hid_read`

**Application · Thread mode only** · `timeout_ms` in milliseconds, `len` in bytes

```c
int rtos_usb_hid_read(uint8_t busid, uint8_t *buf, uint32_t len, uint32_t timeout_ms);
```

Consume one pending HID report up to the requested size. A short buffer discards the rest. Zero indicates no report delivered, including when HID is disabled. A failed read preserves the destination.

Active with `RTOS_CONFIG_USE_USB=1` and `RTOS_CONFIG_USB_USE_HID=1`.

Alternate declaration or stub

```c
#define rtos_usb_hid_read(busid, b, l, t) ((int)0)
```

[Declaration](../../BitRTOS/Core/Inc/rtos_usb.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="group-CONFIG_USB_PRINTF"></a>

### CherryUSB configuration and OS bindings

<a id="api-CONFIG_USB_PRINTF"></a>

#### `CONFIG_USB_PRINTF`

**Configuration macro**

```c
#define CONFIG_USB_PRINTF(...) printf(__VA_ARGS__)
```

Default logging expands to the C library printf call. Retargeting can block or be non-reentrant. Provide a bounded implementation before using it on interrupt or timing-sensitive paths.

[Declaration](../../BitRTOS/Core/Inc/usb_config.h) · [Implementation](../../BitRTOS/Core/Inc/usb_config.h)

<a id="api-usb_osal_thread_create"></a>

#### `usb_osal_thread_create`

**Third-party bridge**

```c
usb_osal_thread_t usb_osal_thread_create(const char *name, uint32_t stack_size, uint32_t prio, usb_thread_entry_t entry, void *args);
```

Create a USB task. This interface accepts bytes and rounds up to stack words before applying adapter limits. Priority is clamped. Verify capacity because a large request can be truncated. Keep the argument alive.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_thread_delete"></a>

#### `usb_osal_thread_delete`

**Third-party bridge**

```c
void usb_osal_thread_delete(usb_osal_thread_t thread);
```

Request deletion through the adapter. Self-deletion defers slot reclamation. The wrapper cannot report a failed deletion or grant immediate permission to reuse storage.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_thread_schedule_other"></a>

#### `usb_osal_thread_schedule_other`

**Third-party bridge**

```c
void usb_osal_thread_schedule_other(void);
```

Temporarily lower base priority and yield. Inheritance can prevent another task from taking the CPU. This provides no synchronization guarantee.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_sem_create"></a>

#### `usb_osal_sem_create`

**Third-party bridge**

```c
usb_osal_sem_t usb_osal_sem_create(uint32_t initial_count);
```

Create with the supplied initial token count. The effective maximum is raised to accommodate it. Choose zero or one when a binary semaphore is intended.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_sem_create_counting"></a>

#### `usb_osal_sem_create_counting`

**Third-party bridge**

```c
usb_osal_sem_t usb_osal_sem_create_counting(uint32_t max_count);
```

Create an empty counting semaphore. A zero maximum is promoted to one. NULL indicates failure to obtain a slot.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_sem_delete"></a>

#### `usb_osal_sem_delete`

**Third-party bridge**

```c
void usb_osal_sem_delete(usb_osal_sem_t sem);
```

Cancel registered waits and give back the slot. Coordinate shutdown so no stale caller can reach a new semaphore at the same address.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_sem_take"></a>

#### `usb_osal_sem_take`

**Third-party bridge**

```c
int usb_osal_sem_take(usb_osal_sem_t sem, uint32_t timeout);
```

Convert a millisecond budget and take a token. Legal ISRs must pass zero. Returns zero on success, `-USB_ERR_TIMEOUT` on timeout and -1 for other errors.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_sem_give"></a>

#### `usb_osal_sem_give`

**Third-party bridge**

```c
int usb_osal_sem_give(usb_osal_sem_t sem);
```

Give without waiting and return the mapped OSAL status. Saturation can fail. A NULL handle returns -1.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_sem_reset"></a>

#### `usb_osal_sem_reset`

**Third-party bridge**

```c
void usb_osal_sem_reset(usb_osal_sem_t sem);
```

Clear available tokens without disturbing the wait list. Use a separate shutdown protocol to release or cancel waiting clients.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_mutex_create"></a>

#### `usb_osal_mutex_create`

**Third-party bridge**

```c
usb_osal_mutex_t usb_osal_mutex_create(void);
```

Create an adapter mutex or return NULL. Prefer initialization from thread mode because the failure path can log through platform I/O.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_mutex_delete"></a>

#### `usb_osal_mutex_delete`

**Third-party bridge**

```c
void usb_osal_mutex_delete(usb_osal_mutex_t mutex);
```

Release the adapter mutex slot after quiescing owners and callers. The wrapper cannot confirm that all old users have returned.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_mutex_take"></a>

#### `usb_osal_mutex_take`

**Third-party bridge**

```c
int usb_osal_mutex_take(usb_osal_mutex_t mutex);
```

Wait indefinitely for ownership in task context. A NULL handle returns -1. Do not hold a critical section while waiting.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_mutex_give"></a>

#### `usb_osal_mutex_give`

**Third-party bridge**

```c
int usb_osal_mutex_give(usb_osal_mutex_t mutex);
```

Give one level as the owner. The OSAL maps kernel status to its integer convention. A NULL handle returns -1.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_mq_create"></a>

#### `usb_osal_mq_create`

**Third-party bridge**

```c
usb_osal_mq_t usb_osal_mq_create(uint32_t max_msgs);
```

Create an embedded queue of address-sized values. Check for NULL and account for possible failure logging when choosing the calling context.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_mq_delete"></a>

#### `usb_osal_mq_delete`

**Third-party bridge**

```c
void usb_osal_mq_delete(usb_osal_mq_t mq);
```

Close the queue and return its slot. Dispose of any referenced payloads under the application's ownership protocol.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_mq_send"></a>

#### `usb_osal_mq_send`

**Third-party bridge**

```c
int usb_osal_mq_send(usb_osal_mq_t mq, uintptr_t addr);
```

Send one `uintptr_t`. Tasks wait indefinitely and legal interrupts poll. A null handle fails. Use the OSAL result to decide who retains the referenced payload.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_mq_recv"></a>

#### `usb_osal_mq_recv`

**Third-party bridge**

```c
int usb_osal_mq_recv(usb_osal_mq_t mq, uintptr_t *addr, uint32_t timeout);
```

Convert the millisecond timeout to ticks and receive one address. Keep the output live through return. Zero means success, `-USB_ERR_TIMEOUT` means timeout and other errors map to -1.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_timer_create"></a>

#### `usb_osal_timer_create`

**Third-party bridge**

```c
struct usb_osal_timer *usb_osal_timer_create(const char *name, uint32_t timeout_ms, usb_timer_handler_t handler, void *argument, bool is_period);
```

Allocate the outer wrapper from USB memory and a stopped timer from the fixed table. Failure releases the wrapper and returns NULL. Keep the supplied callback argument valid through final completion.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_timer_delete"></a>

#### `usb_osal_timer_delete`

**Third-party bridge**

```c
void usb_osal_timer_delete(struct usb_osal_timer *timer);
```

Release the outer USB allocation only when checked deletion is accepted. A void result hides rejection. The callback argument can still be in use and must have an independent lifetime.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_timer_start"></a>

#### `usb_osal_timer_start`

**Third-party bridge**

```c
void usb_osal_timer_start(struct usb_osal_timer *timer);
```

Submit a start request. The wrapper discards status and an ordinary task may wait for command space. Keep the wrapper valid for the call.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_timer_stop"></a>

#### `usb_osal_timer_stop`

**Third-party bridge**

```c
void usb_osal_timer_stop(struct usb_osal_timer *timer);
```

Request stop. The wrapper reports neither command acceptance nor callback completion. Retain the callback argument through confirmed quiescence.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_enter_critical_section"></a>

#### `usb_osal_enter_critical_section`

**Third-party bridge**

```c
size_t usb_osal_enter_critical_section(void);
```

Enter the counted kernel critical section and return the adapter flag, currently zero. Pair with the OSAL exit. Interrupt state is saved by the port. Keep the operation nonblocking.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_leave_critical_section"></a>

#### `usb_osal_leave_critical_section`

**Third-party bridge**

```c
void usb_osal_leave_critical_section(size_t flag);
```

Match one OSAL entry and pass back its flag. The current port restores saved state on the outermost exit. Never exit more levels than were entered.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_msleep"></a>

#### `usb_osal_msleep`

**Third-party bridge**

```c
void usb_osal_msleep(uint32_t delay);
```

Sleep the calling task for a converted millisecond interval. This can yield the CPU and cannot provide precise busy-wait timing.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_malloc"></a>

#### `usb_osal_malloc`

**Third-party bridge**

```c
void *usb_osal_malloc(size_t size);
```

Use the USB 64-byte or 512-byte pool. Invalid sizes and exhaustion return NULL. Pair with the OSAL free operation.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="api-usb_osal_free"></a>

#### `usb_osal_free`

**Third-party bridge**

```c
void usb_osal_free(void *ptr);
```

Free a block obtained from the USB allocation interface. This void wrapper cannot confirm ownership. Never pass a kernel or libc allocation.

[Declaration](../../BitRTOS/lib/third/CherryUSB/common/usb_osal.h) · [Implementation](../../BitRTOS/USB/rtos_usb_osal.c)

<a id="group-dwc2_get_user_fifo_config"></a>

### USB controller and media callbacks

<a id="api-dwc2_get_user_fifo_config"></a>

#### `dwc2_get_user_fifo_config`

**Driver callback**

```c
void dwc2_get_user_fifo_config(uint32_t reg_base, struct usb_dwc2_user_fifo_config *config);
```

Populate the F446 DWC2 FIFO layout in 32-bit words. RX uses 176 and endpoints 0 through 5 use 16, 64, 16, 16, 16 and 16 for TX. Check the controller's physical depth and endpoint map before reusing this board-specific hook.

[Declaration](../../BitRTOS/lib/third/CherryUSB/port/dwc2/usb_dwc2_param.h) · [Implementation](../../BitRTOS/USB/rtos_usb_device.c)

<a id="api-usbd_msc_get_cap"></a>

#### `usbd_msc_get_cap`

**Driver callback**

```c
void usbd_msc_get_cap(uint8_t busid, uint8_t lun, uint32_t *block_num, uint32_t *block_size);
```

Report the configured global RAM disk block count and 512-byte block size through two valid outputs. Configure a positive whole number of sectors.

[Declaration](../../BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.h) · [Implementation](../../BitRTOS/USB/rtos_usb_msc.c)

<a id="api-usbd_msc_sector_read"></a>

#### `usbd_msc_sector_read`

**Driver callback**

```c
int usbd_msc_sector_read(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length);
```

Copy complete 512-byte sectors from the RAM disk. A valid range returns zero and advances read statistics. NULL, out-of-range or fractional transfers return -1 without copying.

[Declaration](../../BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.h) · [Implementation](../../BitRTOS/USB/rtos_usb_msc.c)

<a id="api-usbd_msc_sector_write"></a>

#### `usbd_msc_sector_write`

**Driver callback**

```c
int usbd_msc_sector_write(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length);
```

Write a whole-sector range to volatile storage. Read-only mode rejects writes with -1. A valid writable request returns zero and updates the sector count. Contents do not survive power loss.

[Declaration](../../BitRTOS/lib/third/CherryUSB/class/msc/usbd_msc.h) · [Implementation](../../BitRTOS/USB/rtos_usb_msc.c)

<a id="group-rtos_watchdog_init"></a>

### Progress watchdog

<a id="api-rtos_watchdog_init"></a>

#### `rtos_watchdog_init`

**Application · Thread or kernel-aware ISR** · `now` in application clock units, `timeout` in application clock units

```c
rtos_status_t rtos_watchdog_init(rtos_watchdog_t *watchdog, uint32_t now, uint32_t timeout, uint32_t sequence);
```

Start or rearm monitoring with an initial clock reading, a positive timeout within INT32_MAX and a baseline sequence. Use one clock unit throughout. Stop old producers and observers before clearing a latch by reinitializing.

[Declaration](../../BitRTOS/Core/Inc/rtos_watchdog.h) · [Implementation](../../BitRTOS/Services/rtos_watchdog.c)

<a id="api-rtos_watchdog_progress"></a>

#### `rtos_watchdog_progress`

**Application · Thread or kernel-aware ISR** · `now` in application clock units

```c
rtos_status_t rtos_watchdog_progress(rtos_watchdog_t *watchdog, uint32_t now, uint32_t sequence);
```

Check expiry before crediting completion. A forward sequence step of 1 through INT32_MAX refreshes progress, including wrap by one. A duplicate returns `RTOS_ERR_ALREADY`. Backward or ambiguous steps are invalid. Late progress cannot clear a timeout.

[Declaration](../../BitRTOS/Core/Inc/rtos_watchdog.h) · [Implementation](../../BitRTOS/Services/rtos_watchdog.c)

<a id="api-rtos_watchdog_check"></a>

#### `rtos_watchdog_check`

**Application · Thread or kernel-aware ISR** · `now` in application clock units

```c
rtos_status_t rtos_watchdog_check(rtos_watchdog_t *watchdog, uint32_t now);
```

Observe liveness without crediting progress. Reaching the timeout latches `RTOS_ERR_TIMEOUT`. A backward or ambiguous clock sample is invalid. Check from an independent execution path.

[Declaration](../../BitRTOS/Core/Inc/rtos_watchdog.h) · [Implementation](../../BitRTOS/Services/rtos_watchdog.c)
