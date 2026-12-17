# BitRTOS kernel design

[简体中文](../rtos_design.md) · [Developer guide](README.md) · [API contracts](api.md) · [Project home](../../README.en.md)

This guide follows the state that the kernel owns, the transitions it must serialize and the cost of maintaining each invariant. It describes the single-core implementation. For build settings and application examples, use the [integration guide](README.md#integration).

## 1. Source map and ownership

| Layer | Implementation | Responsibility |
|---|---|---|
| Public boundary | [rtos.h](../../BitRTOS/Core/Inc/rtos.h), [configuration](../../BitRTOS/Core/Inc/rtos_config.h), [types](../../BitRTOS/Core/Inc/rtos_types.h) | Feature selection, units, public layouts and status codes |
| Kernel lifecycle | [rtos_kernel.c](../../BitRTOS/Core/Src/rtos_kernel.c) | Startup order, Idle and optional services |
| Task lifecycle | [rtos_task.c](../../BitRTOS/Core/Src/rtos_task.c) | Identity, stack and TCB ownership, publication, notifications and deletion |
| Scheduling | [rtos_sched.c](../../BitRTOS/Core/Src/rtos_sched.c), [tick arithmetic](../../BitRTOS/Core/Private/rtos_tick_internal.h) | Ready queues, timeouts, current task and candidate selection |
| Shared waits | [rtos_wait.c](../../BitRTOS/Core/Src/rtos_wait.c), [private interface](../../BitRTOS/Core/Private/rtos_internal.h) | Intrusive nodes, wait ordering and cancellation |
| IPC | [Semaphore](../../BitRTOS/IPC/rtos_sem.c), [mutex](../../BitRTOS/IPC/rtos_mutex.c), [queue](../../BitRTOS/IPC/rtos_queue.c), [event](../../BitRTOS/IPC/rtos_event.c) | Admission, ownership transfer and object-specific completion |
| Memory | [Heap](../../BitRTOS/Memory/rtos_heap.c), [pools](../../BitRTOS/Memory/rtos_mempool.c) | Variable-size first-fit allocation and fixed-size leases |
| Services | [Timers](../../BitRTOS/Services/rtos_timer.c), [performance](../../BitRTOS/Services/rtos_perf.c), [diagnostics](../../BitRTOS/Services/rtos_diag.c), [watchdog](../../BitRTOS/Services/rtos_watchdog.c) | Deferred callbacks, measurement and progress monitoring |
| CPU boundary | [rtos_port.h](../../BitRTOS/Core/Inc/rtos_port.h), [GCC ports](../../BitRTOS/Port/GCC) | Saved context, interrupt masking, tick source and switch commit |
| USB boundary | [Device](../../BitRTOS/USB/rtos_usb_device.c), [OS adapter](../../BitRTOS/USB/rtos_usb_osal.c), [storage](../../BitRTOS/USB/rtos_usb_msc.c), [CherryUSB](../../BitRTOS/lib/third/CherryUSB) | Device sessions, endpoints, adapter object pools and block media |

The build shares concrete C layouts across these layers. A feature that removes a TCB counter or adds a semaphore bitmap can change the layout of a containing object. The declaration, the port and the code allocating that storage must agree at compile time.

## 2. Scheduler state and dispatch

`rtos_kernel` distinguishes the task whose context is live from a candidate selected for a future switch. A task control block (TCB) binds its stack, saved context, base and effective priorities, lifecycle, scheduling links, wait state and notification word. The port and scheduler agree on the saved context layout. The scheduler owns list membership.

```text
                         selected and restored
    create -> READY  ---------------------------> RUNNING
                ^                                    |
                |       preemption or yield          |
                +------------------------------------+
                |                                    |
                |      signal, transfer or expiry    | wait
                +------------- WAITING <-------------+
                |                                    |
                +-- resume --- SUSPENDED <-----------+ suspend

    deletion -> unlink and invalidate identity -> reclaim when safe
```

WAITING in this diagram covers object waits and time-based delays. A task can occupy an object wait list and the timeout list simultaneously. Running tasks normally remain members of a ready ring. A suspended task cannot simply resume an old object transaction.

### Ready selection

There is a circular doubly linked ready list per priority and a 32-bit bitmap. A set bit means its list is nonempty. The least significant set bit selects the most urgent priority. The head selects a task. With the configured limit of 32 priorities, selection and known-node insertion or removal have constant cost.

A new peer normally joins the tail. Yield rotates eligible peers before selecting the highest ready priority again. Preemptive time slicing can rotate peers on ticks. In cooperative mode a runnable application task normally keeps the CPU until it yields or blocks. A voluntary switch can be requested before a later IRQ makes a more urgent candidate ready. The commit path must honor the latest eligible choice.

### Decision and commit

```text
peripheral IRQ -> object operation -> waiter becomes ready
                                          |
                               scheduler selects candidate
                                          |
                            port requests a deferred switch
                                          |
                     save outgoing context and commit choice
                                          |
                               restore incoming context
```

The interval between selection and commit is observable. For example, a task can register a wait and be signaled before the pending switch executes. Reconsidering eligibility prevents a stale candidate from overriding the wakeup. Deleting a selected task must also invalidate its pending selection. This distinction explains why a deletion flag alone is insufficient for stack reuse.

## 3. Object waits, time and cancellation

For a task trying to take an empty semaphore for 100 ticks, the critical transition has four parts.

1. Recheck the live object and available token under protection. A successful immediate operation never needs a wait node.
2. On a miss, check the budget and whether execution may switch. A poll times out. A caller unable to block must not be left registered on a list.
3. Link the task's wait node to the semaphore in priority order. Remove it from readiness and register its finite expiry on the scheduler's time-ordered list. A permanent wait needs no finite expiry.
4. Publish a coherent blocked state before releasing protection. The port can now switch away.

The object side and time side race to finish **one** wait. A give removes the object membership, cancels the timeout and grants a token. An expiry removes the timeout membership and detaches the object node without granting the token. A close or suspension cancels outstanding registration and performs object-specific cleanup. Once completion wins, another path must find no live second claim. Ready and wait links have separate roles so cancellation can remove a known node without searching for its predecessor.

The shared wait node stores data specific to the active operation. A blocked queue sender lends a source address. A receiver lends a destination. An event waiter records a mask, mode and return snapshot. Mutex waits connect the waiter to the owner for priority inheritance. A task can wait on only one such object at a time.

### Wrap and deadline arithmetic

Finite relative waits use at most INT32_MAX ticks. A 32-bit modular difference within the unambiguous half range orders two nearby timestamps across zero. The scheduler keeps running through wrap. A timeout budget is a duration bound, independent of system uptime.

A deadline stores enough information to compute the remaining budget from one origin. Each until operation tries immediate progress first and computes the remainder when it would register a wait. Elapsed queueing time therefore reduces the budget available for a later lock. A finite origin cannot identify how many complete counter revolutions have elapsed. Retire the budget before a full revolution. See the [range rules](README.md#kernel) for the different meanings of oversized relative and deadline arguments.

Scheduler suspension freezes tick processing and expiry while interrupts can still arrive. Resume reconsiders runnable work. It does not replay all elapsed wall time. Use an independent timebase for detecting a stopped kernel clock.

## 4. Exception frames and interrupt protection

### Cortex-M

For an ordinary task exception, hardware saves the basic exception frame, including R0–R3, R12, LR, PC and xPSR. The switch handler preserves the software-saved registers and the exception return information needed by the selected port. Floating-point ports preserve the extra context when required. An initial stack is built to look like a restorable task frame with an entry point, argument and task-return path.

Thread tasks execute on PSP and exception code uses MSP. Mainline ports enter the first task through SVC. Baseline ports start directly from privileged thread mode. PendSV runs at low urgency. A C call wrapper can push a frame or overwrite LR before the naked handler executes. Direct vector binding or a tail branch preserves the architectural entry state.

Counted critical sections save the incoming mask at the outside level. Local leaf operations retain their own mask tokens and unwind in reverse order. BASEPRI-capable configurations can raise protection without weakening a stronger caller mask. The port guards sensitive mask updates with a short PRIMASK transaction. Baseline ports use PRIMASK. Code that unconditionally clears the mask at an inner exit could expose half-updated lists.

The CPU exception frame does not restore every interrupt-mask register automatically. Inspect both pending IRQ state and mask registers when a peripheral stops completing while other code still runs. A legal higher-urgency IRQ can preempt kernel code only if it stays out of kernel state.

### ESP

The [RV32](../../BitRTOS/Port/GCC/ESP_RV32/port.c) and [Xtensa](../../BitRTOS/Port/GCC/ESP_XTENSA/port.c) ports share the scheduler and wait algorithms. They use their own trap or exception return conventions, per-core masks, vector placement and dedicated interrupt stacks. RV32 reserves machine ECALL and uses an integer register frame. Xtensa accounts for register windows and the selected scalar FP layout. A peripheral callback executes on the interrupt stack with nesting disabled. See [ESP startup](README.md#esp-start) for memory placement and reserved resources.

### Power, memory protection and cache boundaries

When enabled on a supported Arm configuration, tickless idle can combine idle periods. The board owns clock and wakeup behavior. Replacing the weak idle hook also replaces its default low-power path. Coordinate HAL timekeeping and wake compensation before enabling it.

The optional MPU stack guard protects a region near the current task's stack limit on supported mainline targets. It requires exclusive MPU planning. Large jumps over the region, DMA writes, other stacks and MSP need separate defenses. On cache-equipped MCUs, a software queue transfer cannot make a DMA buffer coherent. Choose accessible RAM and implement the board's cache maintenance and ownership transitions before publishing a descriptor.

## 5. Task identity and storage

A static task reserves a nonoverlapping TCB and stack before becoming visible. Dynamic creation obtains separate heap blocks. Construction must finish before a live lookup or ready selection can succeed. Once published, a newly created higher-priority child can run and even exit before its creator resumes.

A raw address can be reused. A checked handle carries identity information so the kernel can reject an old generation while resolving the operation. Looking up an identity through a pointer after reuse merely identifies the new occupant. Capture an identity while the owner still controls the original lifetime.

Deletion detaches the task from scheduler and object state, updates donation paths, handles owned mutexes, invalidates live registration and clears obsolete selection. A deletion hook runs under protection. A dynamic task cannot free its own executing stack. The kernel defers that reclamation and Idle can drain it. Static storage stays with the application, which can use the original ID and [exit check](api.md#api-rtos_task_check_exit) before reuse.

A task notification has one pending state and one word. Several writers may replace, combine or increment that word. Only a task waiting for this notification is made ready on that path. A notification arriving after a timed-out wait can remain pending for the next call.

## 6. Synchronization and transfer

### Semaphores and queues

A give with waiters grants the token to the highest-priority eligible waiter. Incrementing and exposing a global count first would let another task steal the token. The optional semaphore bitmap is supplementary. The ordered list head determines the recipient.

A queue has an item-sized ring and distinct sender and receiver wait lists. A sender can copy straight to a waiting receiver, fill a ring slot, return immediately on a poll miss or register a stable source for later copying. A receiver can remove a buffered item and admit a blocked sender to the newly free space in the same protected operation. The returned capacity can therefore remain zero even after a successful receive.

A transfer of a pointer-sized descriptor copies only that descriptor. The task that successfully submitted it can lose access before the API returns. On cancellation no such handoff occurs. The [sampling pipeline](README.md#workflow) shows how these rules determine buffer release.

### Mutex inheritance

The effective priority of an owner is the most urgent of its base priority and relevant donations. Suppose task H at priority 4 waits for A held by L at 15. L is blocked on B held by D at 16. Raising L alone cannot release B. The donation propagates to D.

The common path skips recalculation when a weaker arrival cannot strengthen the owner or when removing a donation cannot lower an owner already at base. More complex changes follow the affected owner chain.

1. Mark each affected task with a temporary slot. Each task has at most one outgoing wait dependency, so traversal stops at an endpoint or a repeated slot.
2. Initialize candidates from base priorities. Collect external donations from ordered mutex wait lists, excluding stale contributions from the marked path itself.
3. Propagate the best priority forward. For a cycle, propagate its best value back through the cycle only. A path leading into the cycle does not inherit from its successors.
4. Publish the final effective priorities and move only changed tasks to the proper ready or wait positions. Clear temporary numbering.

Final unlock hands off ownership under protection before a waiter can run. Timeout, close, deletion and reprioritization must remove obsolete contributions. Priority inheritance limits inversion but cannot resolve a circular lock dependency.

### Event groups

A set operation computes the newly available flags. With no waiters the word is updated directly. Identical conditions can be tested once. An unsatisfied identical group requires no per-waiter matching. A consuming match can satisfy just the first waiter, while a persistent match can wake the whole group.

For mixed conditions a summary of requested masks can rule out an irrelevant update. Otherwise the kernel examines individual conditions in order. Each satisfied waiter captures the full current word before applying its own clear mask. Later waiters observe what remains. Once no newly added bits remain, no further condition that was previously false can become true. The setter receives the final word. Worst-case work still grows with affected waiters.

## 7. Memory allocation

### Linear heap with three scan hints

Physical blocks form an implicit address-ordered chain. An eight-byte header contains a marker and a size with a free flag. The physical size includes the header. The next offset follows by adding the masked size. An allocated payload starts eight bytes after its header.

```text
low address                                                high address
[used][used][small free][used][free][free][used][free ...]
            ^                 ^
      live prefix ends    possible checkpoint
            |---- maximum earlier free run ----|
```

For a nonzero request the aligned physical need is `max(16, align8(bytes) + 8)`. The minimum physical block and the minimum configured heap have different thresholds. Initialization requires at least 24 usable bytes. Splitting also requires a remainder of at least 24 bytes. A smaller remainder stays with the allocation.

| State | Meaning | Why it is safe to skip work |
|---|---|---|
| `s_live_prefix_end` | End of the consecutive allocated prefix | There is no free candidate before this address. |
| `s_scan_offset` | Checkpoint at a previously selected run, or an end-of-heap summary | An internal checkpoint begins at a physical boundary with no free run crossing from the left. |
| `s_scan_prefix_max` | Maximum free run before the checkpoint, measured in physical bytes | A request **strictly larger** than this value cannot fit earlier. Equality requires searching the earlier range. |

The three 32-bit fields occupy 12 bytes of static state. The search still implements address-order first fit. A smaller request can return to the first possible hole even after repeated large requests hit a later checkpoint.

1. Reject zero, oversized or uninitialized requests. Select a start using the proven live prefix and the earlier maximum.
2. Validate the header, aligned length and remaining extent before advancing. Combine adjacent free lengths conceptually during the scan. A run too small for this request need not be physically rewritten.
3. Commit only the first sufficient run. Recover the bytes of absorbed headers, account for any split and update successful allocation counters and scan hints under the same protection.
4. A complete failed scan leaves the layout and success count unchanged. It can cache the largest run at the heap end when doing so does not discard a more useful internal checkpoint. Otherwise a later maximum query can rescan the suffix. An incomplete or corrupt walk invalidates the scan assumptions.

Free computes the header directly from the payload, checks the range and marker and merges at most one immediately adjacent free block on the right. It retreats the live-prefix boundary if necessary and invalidates a checkpoint whose skipped prefix has changed. This keeps free O(1). Allocation and an uncached capacity query remain O(number of physical blocks).

For example, two adjacent free 64-byte payloads separated by one reclaimable header can serve a 136-byte payload when coalesced. The stored free payload before merging can be only 128 bytes. A split introduces a header and consumes capacity. Total free payload, largest possible request and committed block extent therefore answer different questions.

### Fixed-block pools

A free block carries the link to the next available block. Pop is constant time. Returning an ordinary block can require a duplicate scan. The indexed variant uses one occupancy bit per block and computes the index from its aligned address. The cost is a separate `ceil(count / 32)` array of 32-bit words. This makes duplicate checking constant time while the allocation generation remains unchanged. An address alone cannot detect an old owner after reuse.

## 8. Software timers

One service task owns the active expiry order and executes callbacks serially. A command identifies its timer generation. Ordinary callers submit to a bounded queue. The service applies a bounded FIFO prefix between expiry checks so continuous arrivals cannot extend one batch indefinitely.

An expired timer leaves the active list before its callback. A callback command first processes the previously accepted prefix, then executes synchronously. The service checks for deletion, stop or replacement before automatic periodic reinsertion. Periodic deadlines advance from the intended phase and skip missed releases. Relative starts are based on application of the command. Absolute starts retain the requested tick.

A fence ticket orders completion after the preceding commands and cleanup of a callback active at the fence. A newer producer can enqueue after that boundary. Correct reclamation therefore requires producer quiescence, successful delete and fence submission, confirmed fence completion and separate completion of any downstream work.

## 9. Observability and progress

The performance registry is a bounded observation structure. It can omit live tasks when full and reorder entries on deletion. The live task registry remains authoritative for identity and lifecycle. A basic snapshot avoids a protected stack walk. A full snapshot uses a common sample point, then converts measurements in caller-owned output. Incremental scans bound work per call but cannot freeze every task's stack across calls.

Optional diagnostic collection records outer critical windows and application stage marks in bounded storage. Session identity separates captures, and overwrite accounting distinguishes a lost record from a retained event. Tick-only timing cannot resolve a mask interval during which the tick itself cannot run. A free-running counter and a known frequency are needed for finer analysis.

A progress watchdog checks time ordering and expiry before accepting a newer completion sequence. Repeated sequence numbers never buy more time. Once the threshold is reached the timeout latches until controlled reinitialization. This captures an important failure mode in which scheduling continues while useful output stops.

## 10. USB device boundary

The controller glue turns device interrupts into CherryUSB callbacks. The adapter maps USB objects to bounded kernel resources. CDC receives stream bytes into a ring and uses a notification to wake readers. A session check guards the transition from checking availability to registering a wait. A reset can end a wait without delivering bytes from a later session. Transmission serializes callers and shares one timeout across its stages.

HID uses a report slot. MSC serves the supplied RAM disk through block callbacks. USB allocations use independent fixed-size pools. These limits remain independent of the general heap. The board supplies pins, clocking, FIFO layout and the physical device connection.

## 11. Review invariants

- A ready bit agrees with ring membership. A pending candidate remains eligible at commit.
- One wait has one completion. Its other memberships and donations disappear before reuse.
- A successful transfer has one owner. Cancellation leaves no deferred copy to retired storage.
- Every critical path restores its caller's protection. A blocking operation can reach a switch point.
- A skipped heap prefix has a valid size bound. Free payload accounting includes every split and every recovered header exactly once.
- An object generation, a timer command, an observation row and a business sequence have different lifetimes. Validate the identity relevant to the operation.
