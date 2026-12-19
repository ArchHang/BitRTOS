# BitRTOS developer guide

[简体中文](../README.md) · [Project home](../../README.en.md) · [API reference](api.md) · [Kernel design](rtos_design.md)

[Start here](#overview) · [Integration](#integration) · [Sampling pipeline](#workflow) · [Tasks and time](#kernel) · [IPC and memory](#ipc-memory) · [USB](#usb) · [Engineering](#engineering)

<a id="overview"></a>
## Start here

BitRTOS runs one scheduler on one MCU core. The application owns the board, the interrupt routing and most object storage. The kernel schedules work, arbitrates waits and maintains task and timer state. Start with one observable task, then add a data path with a well-defined overload policy.

### Choose a starting point

| If you are… | Read this first | What to verify |
|---|---|---|
| Bringing up a board | [Port selection](#ports) and [first task](#heartbeat) | CPU, ABI, tick source, exception vectors and stacks |
| Connecting an ADC or UART | [Sampling pipeline](#workflow) | Who acknowledges the IRQ, how a sample reaches a task, what happens on overflow |
| Building a periodic controller | [Tasks and time](#kernel) | Priority, phase, missed periods and end-to-end budget |
| Working within fixed RAM | [Heapless build](#heapless) and [pool ownership](#ipc-memory) | Static lifetimes, peak outstanding blocks and shutdown order |
| Investigating a running but stalled system | [Diagnostic window](#diagnostic-window) | Last successful stage, sequence number, interrupt mask and time source |
| Preparing a change for review | [Contract checks](#contract-checks) and [resource checks](#resource-checks) | Active compiler definitions, storage ranges, return values and final ELF |
| Working with a coding assistant | [Skill and MCP setup](#ai-tools) and the [API index](../api_index.json) | Matching BitRTOS revision, file access and the scope of each check |

### Rules that prevent common integration faults

1. **Keep priority spaces separate.** A smaller task priority number wins. On Arm, a smaller NVIC number also means higher urgency, but it belongs to a different namespace. High-urgency IRQs above the system-call ceiling must stay out of the kernel.
2. **Check units at the call site.** Native waits use ticks. Native task stacks use 32-bit words. Queue item size is a byte count and capacity is an item count. USB device timeouts are generally in milliseconds.
3. **Publish only initialized objects.** A successful create or give can immediately run a higher-priority task. Prepare parameters and shared storage before enabling consumers or IRQs.
4. **Decide who owns every byte.** A queue copies an item. If the item contains a pointer, the lifetime of the pointed-to object remains an application responsibility.
5. **Treat success as specific to the operation.** Creation does not prove the child is still running. Timer command acceptance does not prove the command has executed. USB configuration does not prove the host application is listening.

### Read a contract before writing a call

Start with [the API index](api.md#catalog). The entries link to declarations and implementations. For example, [queue send](api.md#api-rtos_queue_send) explains the lifetime of its source, while [event wait](api.md#api-rtos_event_wait) explains why its return value requires a mask test. Use [the design guide](rtos_design.md) to trace state changes inside a call.

The [offline edition](../BitRTOS-developer-handbook.html) contains this guide and the API reference. The language control keeps the current chapter or API entry where possible. Source links open the repository. Search works locally in a browser with JavaScript enabled.

<a id="integration"></a>
## Integrate BitRTOS

Bring up reset, RAM initialization, a basic clock and one observable GPIO or UART in the board project first. Keep unrelated interrupts disabled until their handlers and objects are ready.

### Assemble the build

Use one consistent GNU C11 toolchain configuration across all translation units. From the repository root, add the following paths.

| Input | Selection |
|---|---|
| Public headers | [BitRTOS/Core/Inc](../../BitRTOS/Core/Inc), including `rtos.h` and [rtos_config.h](../../BitRTOS/Core/Inc/rtos_config.h) |
| Kernel and port internals | [BitRTOS/Core/Private](../../BitRTOS/Core/Private) |
| Kernel | All C files in [Core/Src](../../BitRTOS/Core/Src), [IPC](../../BitRTOS/IPC), [Memory](../../BitRTOS/Memory) and [Services](../../BitRTOS/Services) |
| Architecture | Exactly one `port.c` from the tables below, in every build configuration |
| Board | Startup code, linker script, clocks including `SystemCoreClock`, interrupt vectors, drivers and fault handlers |
| Optional USB | Initially define `RTOS_CONFIG_USE_USB=0` throughout. Add [USB device support](#usb) only after basic scheduling works. |

<a id="ports"></a>
### Select a Cortex-M port

All Arm builds use `-mthumb`. In the table, soft means `-mfloat-abi=soft` and no hardware FP instructions anywhere, including libraries and interrupt handlers. For an FPU port choose the actual `-mfpu` listed and a consistent `-mfloat-abi=hard` or `softfp`. Both can emit floating-point instructions. Enable access to CP10 and CP11 before the first one executes.

| CPU | Full source | GCC `-mcpu` | Floating point |
|---|---|---|---|
| Cortex-M0 | [ARM_CM0](../../BitRTOS/Port/GCC/ARM_CM0/port.c) | `cortex-m0` | soft |
| Cortex-M0+ | [ARM_CM0PLUS](../../BitRTOS/Port/GCC/ARM_CM0PLUS/port.c) | `cortex-m0plus` | soft |
| Cortex-M3 | [ARM_CM3](../../BitRTOS/Port/GCC/ARM_CM3/port.c) | `cortex-m3` | soft |
| Cortex-M4 | [ARM_CM4](../../BitRTOS/Port/GCC/ARM_CM4/port.c) | `cortex-m4` | soft |
| Cortex-M4F | [ARM_CM4F](../../BitRTOS/Port/GCC/ARM_CM4F/port.c) | `cortex-m4` | `fpv4-sp-d16` |
| Cortex-M7 | [ARM_CM7](../../BitRTOS/Port/GCC/ARM_CM7/port.c) | `cortex-m7` | soft |
| Cortex-M7F | [ARM_CM7F](../../BitRTOS/Port/GCC/ARM_CM7F/port.c) | `cortex-m7` | `fpv5-d16` or `fpv5-sp-d16` |
| Cortex-M23 | [ARM_CM23](../../BitRTOS/Port/GCC/ARM_CM23/port.c) | `cortex-m23` | soft |
| Cortex-M33 | [ARM_CM33](../../BitRTOS/Port/GCC/ARM_CM33/port.c) | `cortex-m33` | soft |
| Cortex-M33F | [ARM_CM33F](../../BitRTOS/Port/GCC/ARM_CM33F/port.c) | `cortex-m33` | `fpv5-sp-d16` |

Existing F446 and H743 projects may keep the combined [ARM_CM4F_CM7F](../../BitRTOS/Port/GCC/ARM_CM4F_CM7F/port.c) port. Use it on its own. A typical hard-float F446 build uses `-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard`. No port generation step is needed.

### Wire Arm exceptions and the system tick

1. Match `RTOS_CONFIG_NVIC_PRIO_BITS` to `__NVIC_PRIO_BITS`. Prefer all implemented bits for preemption where grouping is available. Set PendSV and SysTick to the lowest urgency, normally `(1U << __NVIC_PRIO_BITS) - 1U`. Set SVC to logical priority zero.
2. Map PendSV to `rtos_port_pend_sv_handler` and SysTick to `rtos_port_sys_tick_handler`. Mainline ports also use `rtos_port_svc_handler` for startup. M0, M0+ and M23 start directly from privileged thread mode. Their retained SVC entry catches accidental use.
3. Use a direct vector or a naked assembly tail branch for PendSV and SVC. An ordinary C wrapper can change LR or push data on MSP before the port sees the frame, especially at low optimization. Check the final disassembly. Keep the initial MSP eight-byte aligned and budget it separately from task stacks.
4. Update `SystemCoreClock`. The integer quotient `SystemCoreClock / RTOS_CONFIG_TICK_RATE_HZ` must be in 2 through 16777216. If HAL shares the vector, advance the kernel once per intended tick. Verify HAL milliseconds independently, especially when the kernel rate differs from 1 kHz.
5. Enter `rtos_start()` from privileged thread mode on MSP, outside any critical section. On unexpected return, record the status before entering a safe failure path.

The system-call threshold is a left-aligned register value. CMSIS priority setters take an unshifted logical number. Keep subpriority bits clear in the threshold. The following defaults assume all implemented bits are used for preemption.

| Implemented bits | Register threshold | Logical priorities eligible for permitted IRQ calls |
|---|---|---|
| 2 | `0x40` | 1–3 |
| 3 | `0x40` | 2–7 |
| 4 | `0x50` | 5–15 |

On an F446 using the defaults, an ADC IRQ at priority 6 may submit a zero-wait message. An IRQ at priority 3 must use a board-specific handoff to an eligible interrupt or another safe execution path. Turning assertions off leaves this rule in force.

<a id="esp-start"></a>
### Start on bare-metal ESP

Use one application core. Start from board startup code, with other schedulers stopped. Calling BitRTOS from an active FreeRTOS task is unsupported. Supply reset, clocks, linker regions, watchdog policy, interrupt routing and `SystemCoreClock`. Select one target macro throughout the project.

| SoC | Port | Target definition and ABI |
|---|---|---|
| ESP32-C2 / C3 | [ESP_RV32](../../BitRTOS/Port/GCC/ESP_RV32/port.c) | `CONFIG_IDF_TARGET_ESP32C2` or `CONFIG_IDF_TARGET_ESP32C3`, RV32IMC, ILP32 |
| ESP32-C6 / H2 | [ESP_RV32](../../BitRTOS/Port/GCC/ESP_RV32/port.c) | `CONFIG_IDF_TARGET_ESP32C6` or `CONFIG_IDF_TARGET_ESP32H2`, RV32IMAC, ILP32 |
| ESP32 | [ESP_XTENSA](../../BitRTOS/Port/GCC/ESP_XTENSA/port.c) | `CONFIG_IDF_TARGET_ESP32`, LX6 windowed ABI |
| ESP32-S2 / S3 | [ESP_XTENSA](../../BitRTOS/Port/GCC/ESP_XTENSA/port.c) | `CONFIG_IDF_TARGET_ESP32S2` or `CONFIG_IDF_TARGET_ESP32S3`, LX7 windowed ABI |

Example compiler options for C3 and S3

```text
riscv32-esp-elf-gcc -march=rv32imc_zicsr_zifencei -mabi=ilp32 -DCONFIG_IDF_TARGET_ESP32C3=1
xtensa-esp32s3-elf-gcc -mlongcalls -mtext-section-literals -DCONFIG_IDF_TARGET_ESP32S3=1
```

- Map `.text.rtos_esp` and its vectors to executable internal RAM before generic text rules. Preserve alignment and Xtensa literals. Verify `rtos_esp_vectors` alignment of 256 bytes on RV32 or 1024 on Xtensa. Put data and stacks in byte-addressable internal RAM. If flash cache can be disabled, review the entire reachable code and read-only data path.
- Initialize data, BSS and a 16-byte-aligned startup stack. On RV32 initialize `gp` without relaxation and set `tp` in machine mode. On Xtensa set up the initial window environment and enable CP0 before using FP where present. There is no automatic per-task TLS or libc reentrancy allocation.
- Reserve machine ECALL and vectored `mtvec` on RV32. The default tick uses SYSTIMER UNIT0/TARGET0 and CPU line 5. A custom board can provide `RTOS_ESP_BSP_TICK_IRQ` from 1 to 31 with `rtos_esp_tick_init` and `rtos_esp_tick_ack`. On Xtensa reserve VECBASE, window vectors, EXCSAVE1, SYSCALL and CCOUNT/CCOMPARE0 on level-one line 6.
- The clock must divide evenly by the tick rate with at least 1024 counts per tick. RV32 normally uses 16 MHz, or 10.4 MHz for a C2 with a 26 MHz crystal. Xtensa uses the fixed core clock with at most INT32_MAX cycles per tick. Extended masking can lose ticks.
- Override [rtos_esp_irq_handler](api.md#api-rtos_esp_irq_handler). Acknowledge all active sources on the given CPU line. Use only eligible zero-wait calls and keep interrupts non-nested. Xtensa supports level-one application interrupts. An unhandled IRQ stops the default port.
- Reserve the separate `RTOS_CONFIG_ESP_ISR_STACK_WORDS` stack, normally 512 words, at least 256 and a multiple of four. Budget an exception frame of 128 bytes on RV32 or 448 on Xtensa in addition to application call depth. RV32 saves integer state only. Avoid S3 PIE and extra coprocessor state. These ports exclude the current USB adapter, BASEPRI, DWT, MPU stack guards and tickless idle.

<a id="heapless"></a>
### Select a memory profile

Choose `RTOS_CONFIG_PROFILE` first and then apply supported overrides consistently. Rebuild the application, kernel, port and dependent libraries after any layout change.

| Preset | Intended starting point |
|---|---|
| `RTOS_PROFILE_DEMO` | 32 KiB general heap, CDC, MSC, HID and performance monitoring. Hot-path counters off. |
| `RTOS_PROFILE_SMALL` | 2 KiB general heap, USB and monitoring off, no automatic timer initialization. |
| `RTOS_PROFILE_CONTROL` | Timers and performance monitoring with USB off. |
| `RTOS_PROFILE_CDC` | CDC without HID or the MSC RAM disk. |
| `RTOS_PROFILE_TRACE` | Extra hot-path accounting for investigation. Include its overhead in any comparison. |

For a heapless build define `RTOS_CONFIG_USE_HEAP=0` everywhere. Omit the heap size override or set it to zero. Keep dynamic task creation disabled. Replace each dynamic TCB and stack with separate, persistent objects and use [static creation](api.md#api-rtos_task_create_static). Fixed-block pools, static IPC and the static timer service remain available. Heap APIs disappear from the build. To keep the general heap but prohibit dynamic tasks, set only `RTOS_CONFIG_USE_DYNAMIC_TASKS=0`.

Inspect the final map for library allocations, USB pools, task stacks and a separate startup or interrupt stack. A heapless kernel alone cannot constrain calls to `malloc` in board code. For devices without an accessible cycle counter, disable `RTOS_CONFIG_PERF_USE_DWT` before startup.

<a id="heartbeat"></a>
### Run one observable task

This Arm example expects at least two priority levels and a BSP GPIO toggle routine that remains valid. Call `app_start` once after board preparation. The minimum stack is only a lower bound. Measure the complete GPIO call path and allow margin.

```c
#include <stddef.h>
#include "rtos.h"

rtos_status_t app_start(void (*toggle)(void));

static rtos_tcb_t heartbeat_tcb;
static _Alignas(8) rtos_stack_t heartbeat_stack[RTOS_CONFIG_MINIMAL_STACK_SIZE];
static void (*heartbeat_toggle)(void);

static void heartbeat_task(void *arg)
{
    (void)arg;
    for (;;) {
        heartbeat_toggle();
        rtos_task_delay(RTOS_CONFIG_TICK_RATE_HZ);
    }
}

rtos_status_t app_start(void (*toggle)(void))
{
    if (toggle == NULL) {
        return RTOS_ERR_NULL;
    }

    rtos_status_t status = rtos_init();
    if (status != RTOS_OK) {
        return status;
    }

    heartbeat_toggle = toggle;
    status = rtos_task_create_static(&heartbeat_tcb, heartbeat_stack,
                                     RTOS_CONFIG_MINIMAL_STACK_SIZE,
                                     heartbeat_task, NULL, 1U, "heartbeat");
    if (status != RTOS_OK) {
        return status;
    }

    return rtos_start();
}
```

The GPIO changes once per nominal second plus execution and scheduling delay. Two transitions make a complete cycle. If it changes once and stalls, inspect tick delivery and switch eligibility before changing task priorities. Use [phase-based delay](api.md#api-rtos_task_delay_until) when the interval must remain anchored.

<a id="workflow"></a>
## From sensor interrupt to published result

Suppose a sensor produces periodic samples and a control task needs the latest processed result. A short, typed queue preserves accepted inputs. A mutex protects the latest result structure. An event wakes readers without copying the result to every reader. If readers require every result, give them a queue or an explicit retention policy.

### Run the supplied pipeline

Add [handbook.c](../../examples/handbook.c) and [ai_examples.h](../../examples/ai_examples.h). After board initialization, call `ai_example_handbook_start()` once. It initializes the kernel, builds the pipeline, creates the periodic producer and starts scheduling. Keep at least 13 priority levels available. A partial failure leaves previously initialized static objects in place. Keep sources disabled and follow the board's startup failure policy.

| Step | What happens | Failure or ownership rule |
|---|---|---|
| Produce | A priority-12 task generates a sample every 20 ticks. It uses a 256-word stack. | Sequence numbers advance independently of acceptance. Count rejected sends. |
| Publish | The task can wait 10 ticks. The ISR variant polls. The queue copies sequence and sample by value. | A full queue can reject a sample. Do not spin inside the interrupt. |
| Process | A priority-10 worker with its own 256-word stack receives messages and updates the latest result under a mutex. | The processed count saturates. Keep computation and slow I/O outside the lock. |
| Signal | An event signals result availability. Failure has its own bit. | The result hint can coalesce. A nonzero snapshot can contain only the failure bit. |
| Read | `ai_example_handbook_read_result` obtains a coherent copy under the same mutex. | Only consume the destination after success. There may be no initial result. |

For real input, acknowledge the device, acquire a stable sample, then call `ai_example_handbook_publish_from_isr` at a permitted priority. The key statement inside the ISR publishing helper is

```c
return rtos_queue_send(&handbook_queue, &message, RTOS_NO_WAIT, RTOS_FALSE);
```

Inspect the returned status. Assign distinct source IDs or sequence spaces when combining hardware and simulated producers. Never assume that the difference between two sequence numbers equals the queue length. A worker may have consumed earlier messages before the publishing function returns.

### Budget the backlog

An eight-slot queue can absorb eight pending items when the consumer is unavailable. At one item per 20 ticks, a 200-tick pause can produce ten items, before accounting for bursts or a nonempty queue. Measure the longest service gap. Include higher-priority work, interrupt masking and lock delays. Size the queue for backlog or specify whether to drop, merge, throttle or signal a fault.

### Pass large frames by descriptor

[memory.c](../../examples/memory.c) uses eight 128-byte blocks, one occupancy word and a four-entry descriptor queue. A descriptor holds a pointer and length. On a 32-bit F446 this is eight bytes. The payload copy stays outside the queue critical section.

1. Run `ai_example_frame_prepare` before publishing the queue or enabling IRQs.
2. The producer obtains a block and owns it exclusively. `RTOS_ERR_NO_MEM` means no block was granted. Fill the block and send the descriptor with zero wait.
3. On rejection, return the block immediately. If that return fails, stop the producer and reconcile the outstanding blocks. On successful send, the producer must never touch the block again.
4. The consumer waits up to ten ticks, checks the descriptor, processes the bytes and returns the block once. A bitmap can catch some duplicate frees. It cannot distinguish an old pointer after the address has been reallocated.
5. On shutdown, disable sources, wait for in-flight producers, drain descriptors and let consumers return their blocks. Reconcile free, producer-owned, queued and consumer-owned blocks before reusing storage.

<a id="examples"></a>
### Choose an example file

All examples are integration fragments. Include [ai_examples.h](../../examples/ai_examples.h) and select the source files you need. Avoid combining alternative boot paths or independently owned examples that reuse the same private objects.

| Source | How to use it |
|---|---|
| [handbook.c](../../examples/handbook.c) | Complete boot and sampling chain. The worker control helper assumes a single owner and a safe point with no held locks or unfinished transactions. |
| [task_notify.c](../../examples/task_notify.c) | Publish checked task identities before enabling the IRQ. The VALUE worker keeps the latest value. The separate exit protocol needs a target that reserves notification bit zero for shutdown. |
| [ipc.c](../../examples/ipc.c) | Prepare each object once. The private queue round trip assumes a single caller and an initially empty queue. Use the IRQ sender as a separate pattern. |
| [memory.c](../../examples/memory.c) | Fixed pools and descriptor ownership work without the heap. Guard general heap examples with `RTOS_CONFIG_USE_HEAP`. |
| [timer.c](../../examples/timer.c) | Initialize the timer service first. Keep the callback argument and timer alive through deletion and the fence. |
| [diagnostics.c](../../examples/diagnostics.c) | Freeze a diagnostic session and export complete records through a synchronous writer in a low-priority task. |
| [observation.c](../../examples/observation.c) | Check snapshot statuses and validity bits. Keep critical-section inputs independent and aligned. |
| [usb.c](../../examples/usb.c) | Prepare the actual device and host first. Compare returned byte counts with the intended transfer size. |

<a id="kernel"></a>
## Tasks, timing and observation

### Decide what can run

Priorities range from 0 through `RTOS_CONFIG_MAX_PRIORITIES - 1`. The ready bitmap supports 1 through 32 levels. Reserve time for the timer service and Idle. A high-priority loop calling yield can still starve every lower priority. Block on work, delay to a future release or reconsider priorities.

| Context | Suitable work | Avoid |
|---|---|---|
| After initialization, before scheduling | Initialize objects and create tasks | Waiting for a running owner or a service task |
| Running task | Calls whose contracts allow tasks, including bounded waits | Waiting while masked or holding a resource needed by the producer |
| Kernel-aware interrupt | Acknowledge the source, publish a short message with zero wait or give a semaphore | Mutex ownership, allocation scans on a tight deadline and unbounded logging |
| Higher-urgency or fault exception | Board-defined capture and handoff | Calling kernel APIs |
| Software timer callback | Publish bounded work and return promptly | Waiting for another callback on the same service task |

Scheduler suspension is nestable. Interrupts still occur, but kernel ticks and timeout processing pause. The outer resume can immediately preempt the caller, with no compensation for elapsed wall time. A critical section protects shared state against eligible interrupts. Pair entries and exits on every branch and never wait inside. Do not release a mask owned by an outer caller.

### Create and retire tasks

Use [static creation](api.md#api-rtos_task_create_static) when the task's lifetime and peak count are known. Use [dynamic creation](api.md#api-rtos_task_create) only with the heap and dynamic tasks enabled. Plan stack depth in 32-bit words. Minimums are 96 on Arm, 112 with MPU stack protection, 128 on RV32 and 256 on Xtensa. Add application calls, interrupt frames, optional floating-point state and margin. Measure the interrupt stack separately.

A TCB pointer is safe only while its lifetime is controlled. To post work from delayed callbacks, create a [checked handle](api.md#api-rtos_task_handle_create_static) and copy that value into each request. On `RTOS_ERR_DELETED`, discard the expired request. Looking up a fresh handle through an old address can select the replacement task.

For controlled shutdown, stop publishing new work, record the static task's ID while it is live, ask it to drain resources and let it exit. From a different task, call [rtos_task_check_exit](api.md#api-rtos_task_check_exit). Retry a busy result later. Reuse its TCB and stack only after success and after other users have stopped. A dynamic task that deletes itself leaves reclamation until execution has switched away. Allow Idle to run.

Suspension can abort a wait. On resumption, the original wait is not reconstructed. Avoid suspending a lock owner or deleting a worker that may own a queued block. Kernel cleanup cannot repair an incomplete peripheral transaction.

### Keep a transaction within one budget

A native tick is a wrapping 32-bit counter. At 1 kHz a finite relative wait can span about 24.86 days. This limit applies to a single wait. The scheduler continues through counter wrap. Use unsigned differences for elapsed intervals shorter than a full wrap.

| Interface | Zero | Above INT32_MAX |
|---|---|---|
| Relative IPC wait | Poll | Indefinite wait |
| `rtos_task_delay` | Yield | Can block indefinitely |
| `rtos_deadline_after` | Immediate attempt only | Only `RTOS_WAIT_FOREVER` remains infinite. Other oversized values become zero budget. |
| `rtos_deadline_at` | Absolute tick zero | Any absolute value can be valid. Only a forward distance of 1 through INT32_MAX is future. |
| Software timer period | Invalid | Invalid |

Create one [deadline](api.md#api-rtos_deadline_after) per request. Pass it by value to each supported `*_until` operation. Expiry prevents further waiting. An immediately available resource can still be acquired. Reject late work explicitly if an application requires a hard completion cutoff. Retire finite budgets before a full counter revolution.

In this forwarding function both queues contain `uint32_t` items. Initialize the caller-owned `has_pending` to `RTOS_FALSE`. If the output queue is full, retain the received word and flag across retries. Reusing the same deadline prevents a second full wait.

```c
rtos_status_t ai_example_forward_until(rtos_queue_t *input, rtos_queue_t *output,
                                       uint32_t *pending, rtos_bool_t *has_pending,
                                       rtos_deadline_t deadline)
{
    if (input == NULL || output == NULL || pending == NULL || has_pending == NULL) {
        return RTOS_ERR_NULL;
    }

    if (*has_pending == RTOS_FALSE) {
        const rtos_status_t status = rtos_queue_recv_until(input, pending, deadline);

        if (status != RTOS_OK) {
            return status;
        }

        *has_pending = RTOS_TRUE;
    }

    /* A timeout in the second stage must leave the received value available for retry. */
    const rtos_status_t status = rtos_queue_send_until(output, pending, deadline, RTOS_FALSE);

    if (status == RTOS_OK) {
        *has_pending = RTOS_FALSE;
    }

    return status;
}
```

For a periodic task, initialize a private phase variable with `rtos_sched_get_tick_count()` once and call [rtos_task_delay_until](api.md#api-rtos_task_delay_until) with a positive finite period. It skips missed phases. Record overruns separately if missing one release has a business cost.

### Choose a wakeup mechanism

A task notification stores one pending word. VALUE keeps the latest value, BIT accumulates flags, and INCREMENT adds one with unsigned wrap. A pending notification can be consumed immediately. Use [notify wait](api.md#api-rtos_task_notify_wait) only from the receiving task and read the value only on success. Use a queue if you must preserve the order and payload of each event.

For a one-shot or periodic callback, initialize a persistent [timer](api.md#api-rtos_timer_create). With `RTOS_CONFIG_USE_TIMERS=1` startup initializes the service. Otherwise explicitly initialize it after kernel initialization before using it. A relative start counts from service processing. [Absolute start](api.md#api-rtos_timer_start_at) preserves the intended first release across submission delay. A delayed periodic service skips missed phases.

### Shut down a timer without racing its callback

1. Block new commands and wait for in-flight producers. Ensure callbacks cannot create new work for the retiring timer.
2. Submit [delete](api.md#api-rtos_timer_delete) and check its status. Ordinary tasks can wait up to 100 ticks for queue space. Eligible ISRs never wait. The timer service processes its accepted prefix before applying a command from its own callback.
3. After successful deletion submission, issue a [fence](api.md#api-rtos_timer_fence_submit). On a full queue retry the fence, keeping the deletion state. The `delete_sent` argument in [timer.c](../../examples/timer.c) records this distinction.
4. [Poll](api.md#api-rtos_timer_fence_poll) the issued ticket from a task that lets the service run. A busy result requires another attempt. Use only a recent ticket issued in the same boot. Completion covers earlier commands and callback cleanup at the fence.
5. Join any independently queued work before reclaiming the timer, name or argument. A fence cannot cancel a peripheral transfer launched by a callback.

<a id="diagnostic-window"></a>
### Trace one business transaction

Enable `RTOS_CONFIG_USE_DIAG=1` consistently and include [rtos_diag.c](../../BitRTOS/Services/rtos_diag.c). Collection defaults to off. Use one session owner and select `RTOS_CONFIG_DIAG_CLOCK` according to the target.

| Clock | What to configure |
|---|---|
| `RTOS_DIAG_CLOCK_DWT` | Enable accessible CYCCNT and the performance monitor's DWT support. Check `SystemCoreClock`. |
| `RTOS_DIAG_CLOCK_CCOUNT` | Xtensa core counter, with a fixed core frequency. |
| `RTOS_DIAG_CLOCK_BSP` | Supply `RTOS_CONFIG_DIAG_HZ` and [a free-running counter](api.md#api-rtos_diag_counter). It must advance and remain readable while interrupts are masked. |
| `RTOS_DIAG_CLOCK_TICK` | Use threshold zero. Tick resolution supports coarse stage timing and counts, without a ranking of masked durations. |

From an unmasked task, [start a window](api.md#api-rtos_diag_start) with a limit in raw counts. At 1 MHz, 100 counts correspond to 100 microseconds. Use a nonzero flow ID and a sequence that uniquely identifies a request in the window. Add BEGIN at the request, IRQ in the interrupt, PUBLISH after submitting the message, TAKE after receiving it and DONE at downstream completion.

This excerpt assumes a queue of sequence numbers and application-owned counters. Preserve both submission failures and failures to record a mark.

```c
const rtos_status_t sent = rtos_queue_send(&queue, &sequence, 0U, RTOS_FALSE);

#if RTOS_CONFIG_USE_DIAG
if (rtos_diag_mark(1U, sequence, RTOS_DIAG_PUBLISH, sent) != RTOS_OK) {
    ++record_error;
}
#endif

if (sent != RTOS_OK) {
    ++rejected_samples;
}
```

[Stop](api.md#api-rtos_diag_stop) the session before exporting. Inspect [the snapshot](api.md#api-rtos_diag_snapshot), the clock state and overwritten count. Read the retained indices beginning at the overwritten count plus one. Do not start a new window during export. In a low-priority task with sufficient stack, use `ai_example_diag_export` from [diagnostics.c](../../examples/diagnostics.c). Save a single complete BD1 frame as UTF-8, up to 1 MiB, without interleaved logging.

```sh
python -B tools/bitrtos.py diagnose capture.txt --budget-us 2000
python -B tools/bitrtos.py diagnose capture.txt --budget-us 2000 --json --strict
```

A missing mark may mean a dropped record, a failed post or a stalled stage. Compare the returned statuses and loss counters before assigning a cause. A waiting consumer can preempt the publisher before the publisher records its return. Use the flow and sequence pair to correlate stages.

### Distinguish CPU load from useful progress

For inexpensive monitoring, read [basic task samples](api.md#api-rtos_perf_get_all_tasks_basic) and check actual row count and validity bits including `RTOS_PERF_VALID_CPU`. The full query scans stack patterns inside a protected interval. For incremental work, retain row index and task ID, set the cursor to zero and call [rtos_perf_scan_stack](api.md#api-rtos_perf_scan_stack) with a word budget. Retry a busy result with the updated cursor. Restart after a task or row change. A moving stack can make a multi-step estimate optimistic.

Use [a progress watchdog](api.md#api-rtos_watchdog_init) to monitor completed work. Report a new completion sequence only after the result has reached its destination. Check it from an independent observer using the same monotonically increasing clock. A duplicate sequence cannot extend the timeout. A late report cannot clear a latched fault. Capture state and quiesce both sides before rearming. A monitor running on the same stalled clock cannot detect that clock stopping.

<a id="ipc-memory"></a>
## IPC and memory

Choose the smallest mechanism that preserves the information your application needs. Keep control blocks aligned and separate from buffers. Initialize once before publication. The following examples are independent C snippets.

| Requirement | Mechanism | Information retained |
|---|---|---|
| One worker needs the latest word | Notification | One pending word per task |
| Count interchangeable completions | Semaphore | Tokens up to the configured limit |
| Protect a shared transaction | Recursive mutex | One owner, recursion depth and inherited priority |
| Preserve individual messages | Queue | Buffered items and any direct handoff to a waiting peer |
| Wait for a combination of conditions | Event group | Persistent flags until cleared |
| Transfer frequent large frames | Fixed pool plus descriptor queue | Bounded blocks with application-defined ownership |
| Allocate variable-size work buffers | Optional general heap | Aligned allocations until explicitly freed |

### Signal a task with a semaphore

Initialize this signal before enabling the device IRQ. A binary semaphore can merge notifications. A second give with one stored token and no waiting receiver reports overflow. Count or handle that case explicitly. If each measurement matters, use a counting semaphore with separately retained data or a queue.

```c
#include "rtos.h"

static rtos_sem_t s_measurement_ready;

rtos_status_t measurement_signal_init(void)
{
    return rtos_sem_init(&s_measurement_ready, 0U, 1U);
}

/* Called after the device handler acknowledges the IRQ and publishes its data. */
rtos_status_t measurement_signal_from_isr(void)
{
    return rtos_sem_give(&s_measurement_ready);
}

rtos_status_t measurement_wait(void)
{
    return rtos_sem_take(&s_measurement_ready, 20U);
}
```

A successful take consumes one token. With a waiting task, a give can grant it directly without increasing the observable count. [Count queries](api.md#api-rtos_sem_get_count) cannot predict whether another take will succeed.

### Protect an update with a mutex

A running task can recursively take a mutex. Pair each successful take with one give on every return path. Only the final give releases ownership. A blocked high-priority waiter can boost a lower-priority owner. This cannot prevent cyclic lock dependencies. Use one lock order and bounded critical work.

```c
#include "rtos.h"

static rtos_mutex_t s_counter_lock;
static uint32_t s_counter;

rtos_status_t counter_init(void)
{
    return rtos_mutex_init(&s_counter_lock);
}

rtos_status_t counter_increment(uint32_t *value)
{
    if (value == NULL) {
        return RTOS_ERR_NULL;
    }

    rtos_status_t status = rtos_mutex_take(&s_counter_lock, 10U);
    if (status != RTOS_OK) {
        return status;
    }
    s_counter++;
    *value = s_counter;
    return rtos_mutex_give(&s_counter_lock);
}
```

The counter update occurs before the give. A failed give requires investigating ownership and state. Retrying the whole operation could increment twice. Mutexes require a current task even when the timeout is zero.

### Queue a typed message

The backing array must hold `capacity * item_size` bytes with no overflow or overlap with the queue control block. Keep the source readable and stable and the destination exclusively writable until each call returns. Here the local ISR value is safe because the queue copies the structure during the zero-wait send.

```c
#include "rtos.h"

typedef struct {
    uint32_t sequence;
    uint16_t raw_value;
} sample_notice_t;

static rtos_queue_t s_notices;
static uint8_t s_notice_storage[8U * sizeof(sample_notice_t)];

rtos_status_t sample_notice_init(void)
{
    return rtos_queue_init(&s_notices, s_notice_storage, sizeof(sample_notice_t), 8U);
}

rtos_status_t sample_notice_from_isr(uint32_t sequence, uint16_t raw_value)
{
    const sample_notice_t notice = { .sequence = sequence, .raw_value = raw_value };
    return rtos_queue_send(&s_notices, &notice, RTOS_NO_WAIT, RTOS_FALSE);
}

rtos_status_t sample_notice_wait(sample_notice_t *notice)
{
    return rtos_queue_recv(&s_notices, notice, 20U);
}
```

A waiting receiver can receive a direct copy. If the queue is full, a blocking sender may lend its source buffer until a receiver frees a slot. A failed receive does not deliver a usable item. A front insertion can reorder normal traffic and repeated front insertions can starve older messages. Choose an explicit ordering policy.

### Wait for readiness flags

Use the low 24 bits with a nonzero mask. For ANY check `(snapshot & mask) != 0U`. For ALL check `(snapshot & mask) == mask`. Misses and timeouts can return unrelated flags. Test the predicate even when the result is nonzero.

```c
#include "rtos.h"

#define BOARD_CALIBRATED (1U << 0)
#define SENSOR_ONLINE (1U << 1)

static rtos_event_t s_ready;

rtos_status_t board_ready_init(void)
{
    return rtos_event_init(&s_ready);
}

void board_publish_calibrated(void)
{
    (void)rtos_event_set(&s_ready, BOARD_CALIBRATED);
}

void board_publish_sensor_online(void)
{
    (void)rtos_event_set(&s_ready, SENSOR_ONLINE);
}

rtos_bool_t board_wait_until_ready(void)
{
    const rtos_event_bits_t mask = BOARD_CALIBRATED | SENSOR_ONLINE;
    const rtos_event_bits_t snapshot = rtos_event_wait(&s_ready, mask, RTOS_EVENT_WAIT_ALL, 50U);
    return ((snapshot & mask) == mask) ? RTOS_TRUE : RTOS_FALSE;
}
```

These flags describe persistent state. Omit `RTOS_EVENT_CLEAR_ON_EXIT` when every reader should observe it. With clear-on-exit, a satisfied waiter snapshots the current word and then clears its requested bits. Later waiters can see fewer flags. Use tokens if the number of occurrences matters.

### Allocate from a fixed-block pool

Size the pool for work in progress as well as queued messages. Round each block stride up to a multiple of four and at least the size of a pointer. Reserve the rounded stride times the count. The pool uses part of a free block as a link. Never read a released block.

```c
#include "rtos.h"

#define PACKET_BYTES 64U
#define PACKET_COUNT 8U

static rtos_mempool_t s_packet_pool;
_Alignas(void *) static uint8_t s_packets[PACKET_COUNT * PACKET_BYTES];

rtos_status_t packet_pool_init(void)
{
    return rtos_mempool_init(&s_packet_pool, s_packets, PACKET_BYTES, PACKET_COUNT);
}

uint8_t *packet_acquire(void)
{
    return rtos_mempool_alloc(&s_packet_pool);
}

rtos_status_t packet_release(uint8_t *packet)
{
    return rtos_mempool_free(&s_packet_pool, packet);
}
```

Regular allocation pops one block. An ordinary free may scan the free list to reject duplicate returns. For predictable return time use [indexed initialization](api.md#api-rtos_mempool_init_indexed) with a separate writable array of `uint32_t` words. For 65 blocks reserve three words. Keep the bitmap and backing store alive. If monitoring registers a pool, retain its control block through the last memory query.

### Diagnose a variable-size allocation failure

Enable `RTOS_CONFIG_USE_HEAP=1` for this example. The allocator searches in address order and uses checkpoints to skip ranges known to be too small. Free accepts the original payload pointer and can merge with its right neighbor. Keep general allocation and capacity scans away from deadline-critical IRQs.

```c
#include "rtos.h"

typedef struct {
    uint32_t total_free;
    uint32_t largest_request;
} heap_failure_info_t;

void *work_buffer_alloc(uint32_t bytes, heap_failure_info_t *failure)
{
    void *buffer = rtos_heap_alloc(bytes);
    if ((buffer == NULL) && (failure != NULL) && (bytes != 0U)) {
        failure->total_free = rtos_heap_get_free();
        failure->largest_request = rtos_heap_get_max_alloc();
    }
    return buffer;
}

void work_buffer_free(void *buffer)
{
    rtos_heap_free(buffer);
}
```

A nonzero request can fail even with substantial total free bytes. Compare it with the largest contiguous request and allow for alignment, headers and concurrent changes. The two queries are separate snapshots. A scan can reclaim intervening header space when adjoining free blocks form a run. Avoid an unbounded retry loop. Drain outstanding work, use a reserved pool or reject the request.

### Interpret failure without losing ownership

| Status | What to do next |
|---|---|
| `RTOS_OK` | Apply the ownership change described by the operation. |
| `RTOS_ERR_PARAM` / `RTOS_ERR_NULL` | Verify arguments, object construction, alignment, range and generation. |
| `RTOS_ERR_NO_MEM` | Identify the depleted resource. A full mutex registry or USB table cannot be fixed by increasing the general heap. |
| `RTOS_ERR_TIMEOUT` | Distinguish a failed immediate poll from an elapsed wait. Retry within the original budget only if the operation is safe to repeat. |
| `RTOS_ERR_ISR` / `RTOS_ERR_SCHED` | Check execution context, interrupt masking, current task and scheduler suspension. Move waiting work into a runnable task. |
| `RTOS_ERR_ALREADY` | Inspect the operation. Repeated initialization, a duplicate return and a duplicate watchdog report require different responses. |
| `RTOS_ERR_OVERFLOW` | Check saturation or overwritten history. Preserve a counter for lost work. |
| `RTOS_ERR_DELETED` | Stop using the old identity or canceled wait. Account for a payload that never changed hands. |
| `RTOS_ERR_BUSY` | Keep state and storage alive. Let the component finish and retry the documented completion check. |

On shutdown, prevent new calls first. Wait for in-flight producers, drain owned data, arrange cancellation of blocked clients and confirm their exit. A deinitialized object can still have old users unwinding. Do not reuse an address as soon as a deinit call returns.

<a id="usb"></a>
## USB device integration

The supplied USB path targets an MCU device controller with CherryUSB. The ST-LINK virtual serial port is a separate connection. Use it for diagnostics and connect a data-capable cable to the target USB connector to verify enumeration and traffic.

### Assemble the stack

1. Select the device class set in [rtos_config.h](../../BitRTOS/Core/Inc/rtos_config.h). `RTOS_PROFILE_CDC` selects CDC without the HID and MSC classes. Review `RTOS_CONFIG_USB_USE_HID`, `RTOS_CONFIG_USB_USE_MSC` and the product descriptors.
2. Build [the adapter](../../BitRTOS/USB), CherryUSB device core `core/usbd_core.c`, CDC ACM and the selected class sources. Add the matching controller and board glue. ST DWC2 uses `port/dwc2/usb_dc_dwc2.c` and `port/dwc2/usb_glue_st.c`. Supply the class, controller, common, HAL and kernel include paths. Link one OS abstraction layer from [rtos_usb_osal.c](../../BitRTOS/USB/rtos_usb_osal.c).
3. Prepare the board clocks, USB pins, PHY, VBUS policy and an eligible interrupt priority. For F446, the supplied [FIFO configuration](api.md#api-dwc2_get_user_fifo_config) uses 320 words. Recalculate the FIFO and endpoint map for another controller. A high-speed macro alone cannot supply a PHY.
4. After `rtos_init()`, call [rtos_usb_init](api.md#api-rtos_usb_init) and then [rtos_usb_cdc_init](api.md#api-rtos_usb_cdc_init) with bus zero and the actual register base, such as `(uintptr_t)USB_OTG_FS` on the applicable board. Check each result before enabling dependent tasks.
5. Select exactly one IRQ dispatch path. Do not forward a single interrupt both through the ST glue and through `rtos_usb_cdc_isr`. Verify device descriptors, class enumeration, endpoint traffic, reset and reconnect on a real host.

Disabled USB helpers may expand to zero, NULL or even `RTOS_OK` and skip evaluating arguments. Verify your build first. A controller that initialized successfully may still have no attached host. [rtos_usb_cdc_is_connected](api.md#api-rtos_usb_cdc_is_connected) reflects configuration state. On a self-powered board physical disconnection may escape detection. Use a protocol handshake and a bounded response timeout.

### Echo a byte stream

Use a task with adequate stack and an initialized bus. This example makes one read and one write with separate 100 ms budgets. It can return a short count. A production protocol must decide how to recover partial frames and prevent accidental duplicate delivery.

```c
#include <stdint.h>

#include "rtos_usb.h"

/**
 * @brief Echo one CDC chunk from a task with a separate 100 ms budget per call.
 * @return Bytes sent, possibly fewer than received. Zero also covers disabled USB.
 */
int32_t usb_echo_once(void)
{
#if RTOS_CONFIG_USE_USB && RTOS_CONFIG_USB_DEVICE_MODE
    uint8_t buffer[64];
    const int32_t received = (int32_t)rtos_usb_cdc_read(0U, buffer, (uint32_t)sizeof(buffer), 100U);

    if (received <= 0) {
        return 0;
    }

    return (int32_t)rtos_usb_cdc_write(0U, buffer, (uint32_t)received, 100U);
#else
    return 0;
#endif
}
```

CDC is a byte stream. One write can be split across reads or combined with the next frame. Use lengths or delimiters and keep sequence numbers across retries. A write timeout can occur after a transfer has started. On reset or session change, discard incomplete application frames.

### Match the device class to the protocol

| Class | Behavior | Application responsibility |
|---|---|---|
| CDC ACM | Buffered receive stream and serialized, chunked transmit | Framing, timeout handling, reconnect and host-level acknowledgment |
| Custom HID | Single pending OUT report, bounded report length | Version and size each report. A short read discards any remaining bytes in the slot. |
| MSC | Volatile RAM disk with 512-byte sectors and a service task | Define exclusive media ownership, write policy and safe removal. A completed write does not survive power loss. |

### Budget adapter memory

The default adapter reserves eight semaphore slots, eight mutexes, four queues, four threads and eight timers. Each queue reserves 16 address-sized values and each thread normally reserves 512 stack words. The USB allocation pools hold 64 blocks of 64 bytes and eight of 512 bytes. Exhaustion of one size class does not fall back to the other. Include endpoint buffers, metadata and the RAM disk when reading the map.

The CherryUSB thread interface takes stack bytes and converts to words. The native USB adapter takes words and limits them to embedded storage. Check the actual capacity. Pair USB allocations only with the matching USB free operation. Keep logging and slow application I/O outside the IRQ path.

<a id="engineering"></a>
## Coding, review and troubleshooting

### Work from the active build

For a human or a coding assistant, begin with the target CPU, port, ABI, clock, interrupt priorities and effective configuration. A source file with two conditional branches can describe two different products. Record the actual compile flags with each investigation.

1. Find the exact symbol in the [API index](api.md#catalog) or [JSON index](../api_index.json). Read the header and implementation, including `provided_by` when the BSP supplies the definition. Read the contract before copying an example.
2. Write down the caller's context, permitted wait, parameter units, object lifetime, success condition and failure action. Prefer application APIs over port and scheduler internals. Never manipulate TCB fields, wait nodes or ready bits directly.
3. Define storage and shutdown order before starting producers. Explicitly account for failed sends, canceled waits, late interrupts, replaced tasks and callbacks that may still be running.
4. Compile with the project's actual toolchain. Inspect the linked vectors, port, map and memory ranges. Use a target or an appropriate emulator for runtime claims. A source checker alone cannot reproduce interrupt timing.

### Write reviewable embedded C

- Use fixed-width types where size matters. Express lengths in the name or type, for example `stack_words` and `payload_bytes`. Validate products before computing a buffer length. Keep each buffer and its declared capacity together.
- Keep interrupt paths short and bounded. Acknowledge hardware before signaling a task. Record a short status or counter on failure. Format text in a task.
- Return explicit status from fallible operations. Handle partial success and preserve the first error that matters for recovery. Keep allocation, I/O and state changes outside assertion expressions.
- Balance every lock, critical section and ownership transfer across early returns. Protect a whole shared transaction. `volatile` alone cannot make a multi-field update atomic.
- Keep examples independent of private kernel fields and board-only globals. Rebuild all users after changing configuration-dependent structure layouts.

<a id="ai-tools"></a>
### Use BitRTOS with a coding assistant

**Start with the skill.** Open the repository or a subdirectory in Codex. In a new session try `$bitrtos Review queue capacity, waits and failure handling in examples/handbook.c. Identify what still needs verification.` The [project skill](../../.agents/skills/bitrtos/SKILL.md) guides the assistant through contracts, ownership, interrupt call chains and [CLI checks](#contract-checks). The CLI needs only the Python 3.9+ standard library. MCP is optional.

If you work in a separate application repository, copy the entire `.agents/skills/bitrtos/` directory to the same location in your application and tell the assistant where to find the matching BitRTOS checkout. Copying the kernel alone leaves out the tools, index and API references. If the skill is missing, check that the hidden directory was copied, reopen the project and inspect the skill list.

#### Connect an editor to the tools

An MCP client can launch the [local server](../../tools/bitrtos_mcp.py) independently. For Codex, install `uv`, substitute the absolute script path and merge the following section into a trusted project's `.codex/config.toml`. The first launch may require network access to provision Python 3.10+ and the dependencies declared in the script. Other clients can use `stdio` with the same command and arguments.

```toml
[mcp_servers.bitrtos]
command = "uv"
args = ["run", "--no-project", "--script", "D:/src/BitRTOS/tools/bitrtos_mcp.py"]
startup_timeout_sec = 60
```

Run `uv run --no-project --script tools/bitrtos_mcp.py --help` from the BitRTOS root to check the environment. For offline use, provision a dedicated Python environment with `mcp>=1.30,<2` and `pydantic>=2.11,<3` in advance. Set `command` to the absolute Python executable path and `args` to `["-B", "D:/src/BitRTOS/tools/bitrtos_mcp.py"]`. Reload the client. The first four tools below should appear. Starting the server directly leaves it waiting for protocol messages on standard input.

| Tool | When to use it |
|---|---|
| `bitrtos_search` | Search a name, header, classification or contract text with `query`. The default is English. Use `lang="zh"` for Chinese or `checked_only=true` for symbols with machine-readable rules. |
| `bitrtos_lookup` | Supply the exact `name` and optional `lang` to locate declarations, implementations, constraints and examples. A `null` requirement means configuration evidence is missing. |
| `bitrtos_check` | Supply C function definitions in `source` or a list of `.c` or line-marked `.i` files in `files` for one target. Register callbacks with `irq`. Declare queues that transfer pool ownership with `transfer_queues`. Use `require_capacity=true` to flag unresolved capacities for review. |
| `bitrtos_diagnose` | Pass one complete [BD1 window](#diagnostic-window) in `capture` or specify a `.log`, `.txt` or `.bd1` path in `file`. Optionally provide a positive `budget_us`. |
| `bitrtos_resources` | Available only with a project root. Supply `elf` for the linked ELF32 and `budget` for the [target JSON budget](#resource-checks). Add a `baseline` ELF and individual GCC `.su` files in `stack_usage` for growth and frame checks. |

**Project file access is off by default.** The default server reads its own references and processes text supplied by the caller. To opt in, append `"--project-root", "D:/src/SensorApp"` after the script path in `args` and restart. Choose the smallest trusted directory and keep it stable during analysis. Use relative paths with forward slashes, for example `{"files":["App/irq.i","App/worker.i"],"snapshots":["build/irq.defs","build/worker.defs"]}`. Absolute paths, parent directories, hidden paths and links are rejected. Lists accept up to 16 items each. Each source file is limited to 4 MiB, all extracted units together to 1 MiB and a single capture to 1 MiB.

For lookup and source checks, use either `defines` or GCC `-dM -E` files from the same build in `snapshots`. Search, lookup and source checks verify the reference fingerprint. If the configuration header or manual differs from the index, keep your application changes, launch the server from a clean checkout of the same release and supply snapshots from the target build.

#### Review the path from an ADC interrupt to a task

Start in the default mode. Call `bitrtos_lookup` with `{"name":"rtos_sem_give","lang":"en"}`. Read the [semaphore contract](api.md#api-rtos_sem_give) for the allowed contexts and overflow behavior. If the count has reached its limit and no task is waiting, decide how the application will handle `RTOS_ERR_OVERFLOW`.

After enabling `--project-root`, call `bitrtos_check` on the actual callback. This example assumes `adc_ready` in `App/adc.c` runs in a Cortex-M interrupt. Supply your own file, entry point, logical priority and active configuration. If the callback calls wrappers in other files, include those files in `files` too.

```json
{
  "files": ["App/adc.c"],
  "irq": ["adc_ready:5"],
  "defines": [
    "RTOS_CONFIG_NVIC_PRIO_BITS=4",
    "RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY=0x50"
  ]
}
```

Use a logical priority in `irq` and the register encoding for the system-call threshold. With four implemented NVIC priority bits, logical priority 5 encodes as `0x50`, exactly at the permitted boundary. For `RTOS002`, follow `findings[].chain` and check the actual interrupt grouping, board settings and call constraints. Changing the input just to clear a warning can hide an integration error.

#### Interpret results and protect project data

- `FAIL` and `REVIEW` are valid analysis results. `isError=true` means the check did not complete. When `next_offset` appears, pass its value as `offset` with the other inputs unchanged. Each paged list holds up to 12 rows per page. Verdicts cover the full input. Some diagnostic messages are in Chinese. Use the rule ID, call chain and English lookup to interpret them.
- The server has no compile, flash or execution tool. For a combined source, architecture and heap symbol check, use the CLI below with `check --elf ... --budget ... --defines ...`. Static checks cannot establish timing or concurrency safety.
- The server opens no network listener. The client may send inputs and results to a model. Redact sensitive code, logs and build paths. The directory restriction applies to this server only. The host controls all other tools.

<a id="contract-checks"></a>
### Look up contracts and check application code

Run from the repository root with Python 3.9 or later. The tools use only the standard library. Omit `--lang en` to request the original Chinese lookup. The JSON schema, C names and anchor IDs are common to both editions.

```sh
python -B tools/bitrtos.py list rtos_timer_ --checked
python -B tools/bitrtos.py lookup rtos_queue_send --lang en
python -B tools/bitrtos.py lookup rtos_task_create --lang en -DRTOS_CONFIG_USE_HEAP=0 --json
python -B tools/bitrtos.py check examples --strict
python -B tools/bitrtos.py verify --strict --json
```

The index includes internal symbols as well as public calls. `list --checked` selects symbols with machine-readable rules. Lookup includes the document, anchor, source references, applicable configuration and example sites when available. Verification checks the reference material and shipped examples. For an application check, replace the following paths and callback names with the ones in your build.

```sh
python -B tools/bitrtos.py check App/irq.c App/publish.c --irq HAL_TIM_PeriodElapsedCallback --strict --json
```

Register callbacks that the source scanner cannot infer from handler names. For conditional code, preserve the CPU, include paths, ABI and macro flags of each translation unit. In the following PowerShell example, `@appFlags` and `@kernelFlags` are arrays containing those options without compilation, old output or dependency flags.

```powershell
arm-none-eabi-gcc @appFlags -E App/irq.c -o irq.i
arm-none-eabi-gcc @appFlags -dM -E App/irq.c -o irq.defs
arm-none-eabi-gcc @kernelFlags -dM -E BitRTOS/IPC/rtos_queue.c -o queue.defs
python -B tools/bitrtos.py check irq.i --defines irq.defs --defines queue.defs --irq EXTI0_IRQHandler:5 --strict --json
```

Keep GCC line markers. The scanner extracts main-file lines from preprocessed input. Pass wrapper source files separately. Also check the raw source because macro expansion can hide a call name. The IRQ suffix is a logical priority. Verify grouping, registers, vector destinations, indirect calls, assembly and header inlines separately.

<a id="resource-checks"></a>
### Check the linked firmware

Use a final, little-endian ELF32 executable for Arm, RISC-V or Xtensa. Adapt the [F446RE budget](../../examples/resources-f446re.json) to the actual linker regions. Match the application partition after any bootloader. Compare images built with the same layout, features and optimization goals.

```sh
python -B tools/bitrtos.py resources build/app.elf --budget examples/resources-f446re.json
python -B tools/bitrtos.py resources build/app.elf --budget app-budget.json --baseline previous/app.elf --stack-usage build --strict --json
python -B tools/bitrtos.py check build/app.i --defines build/app.defs --elf build/app.elf --budget app-budget.json --strict --json
```

- Give every region a unique name, origin, physical length and optional usage limit. Use `max_growth_bytes` with a baseline. RAM-resident initialized data can occupy both RAM and flash. BSS uses runtime space. A stack-top symbol alone reserves no bytes.
- Keep symbols when checking `forbid_heap_symbols`. Inspect custom allocators, inlined library paths and boot code independently. Account for shared physical memory behind aliased ESP regions.
- Compile all relevant units with `-fstack-usage`. A `max_frame_bytes` limit applies to a single GCC-reported frame. It cannot replace a call-chain budget, recursion bounds, nested exception costs or high-water measurements.
- In combined JSON output inspect `status`, `findings` and `resources.findings`. Standalone resource reports expose `findings` and `image.regions`. Keep the map and exact build configuration for a failing image.

### Diagnose failures in a useful order

| Symptom | Capture first | Next check |
|---|---|---|
| Startup returns or faults before the first task | Return code, vector table, initial MSP, stack alignment and linked port | Clock quotient, FPU access, SVC and PendSV entry disassembly |
| First task runs once | Two tick samples and the pending interrupt state | Tick owner, mask, scheduler suspension and task priority |
| UART or DMA completion never arrives | Peripheral status, NVIC enable and pending state, priority, BASEPRI and PRIMASK | Compare masks at critical entry and exit. Check whether the source was acknowledged or disabled. |
| A task is ready but never runs | Current and next task, effective priority and switch request | Higher-priority loops, cooperative scheduling and a masked switch |
| Messages disappear | Sequence, send status, queue depth and consumer status | Rejection, descriptor lifetime, overwritten notification or canceled wait |
| A timer fires late | Submission time, processing time and callback duration | FIFO backlog, timer task priority and callbacks waiting on one another |
| A fault appears only at one optimization level | Exact ELF, register frame, LR, MSP, PSP and fault status | Undefined behavior, stale objects, ABI mismatch and vector wrappers |
| Work stops while the tick continues | Independent completion sequence, [watchdog](api.md#api-rtos_watchdog_check) and [diagnostic window](#diagnostic-window) | Last successful stage, held resources and lost records |

When escalating a defect, include the smallest reproducible workload, expected behavior, observed status, last good sequence, exact target and configuration, and a time-ordered trace. Separate measurements from hypotheses and state which hardware paths remain unverified.
