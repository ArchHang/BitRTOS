/**
 * @file ai_examples.h
 * @brief Independent documentation examples; not part of the application build.
 *
 * Preconditions and lifetime rules are specified in the adjacent README.
 * Include bool/types before rtos.h so its existing USB-OFF macros have types.
 */
#ifndef RTOS_DOCS_AI_EXAMPLES_H_
#define RTOS_DOCS_AI_EXAMPLES_H_

#include <stdbool.h>
#include <stdint.h>

#include "rtos.h"

/** @brief Create one persistent worker after rtos_init, before IRQ publication.
 * @return Actual static-task creation result; no IRQ may use a failed object.
 */
rtos_status_t ai_example_prepare_worker(void);
/** @brief Notify that worker from a legal syscall IRQ after successful creation.
 * @param value [in] Latest value; repeated VALUE notifications may overwrite it.
 * @return The actual notification status; this is not a counted message queue.
 */
rtos_status_t ai_example_notify_from_irq(uint32_t value);

/**
 * @brief Forward one word in thread context, retaining it on backpressure.
 * @param input Live queue of uint32_t items.
 * @param output Separate live queue of uint32_t items.
 * @param pending Caller-owned word kept across retries.
 * @param has_pending Caller-owned state, initially RTOS_FALSE. Serialize both fields.
 * @param deadline Single budget for receive and send, passed by value.
 * @return RTOS_OK after delivery, or the first failing queue status.
 */
rtos_status_t ai_example_forward_until(rtos_queue_t *input, rtos_queue_t *output,
                                       uint32_t *pending, rtos_bool_t *has_pending,
                                       rtos_deadline_t deadline);

/**
 * @brief Request shutdown and check one static task for up to ten one-tick waits.
 * @param [in] task Live static worker that exits on notification bit 0. No other
 *        task may reuse the storage. Run from a different, blockable task.
 * @return RTOS_OK once the worker has switched out. Keep the storage on timeout
 *         or any error returned by the identity, notification or exit API.
 */
rtos_status_t ai_example_request_exit(rtos_tcb_t *task);

/** @brief 开启唯一采样中断前，在启动线程初始化一次 64 槽单生产者、单消费者环。
 * @return 成功返回 RTOS_OK，重复初始化返回 RTOS_ERR_ALREADY。
 */
rtos_status_t ai_example_sample_init(void);
/** @brief 仅由同一可调用内核的 IRQ 发布单个样本。禁止其他生产者。
 * @param[in] sample 本次采样值。
 * @return 成功返回 RTOS_OK，环满时返回 RTOS_ERR_OVERFLOW 且不覆盖旧值。
 */
rtos_status_t ai_example_sample_push_irq(uint32_t sample);
/** @brief 仅由一个长期存活的任务调用。环空时等待，有数据时按 FIFO 读取一批。
 * @param[out] output 至少能容纳 capacity 个 uint32_t 的缓冲。
 * @param[in] capacity 输出容量，以样本数计。
 * @param[out] received 成功时写入实际读取的数量，失败保持原值。
 * @return 成功返回 RTOS_OK，其他情况返回参数、上下文或等待错误。
 */
rtos_status_t ai_example_sample_read(uint32_t *output, uint32_t capacity, uint32_t *received);

/** @brief Initialize the private queue once, before publishing it to callers.
 * @return Actual queue initialization result.
 */
rtos_status_t ai_example_prepare_queue(void);
/** @brief Send then receive on a private, exclusively owned empty queue.
 * @param sample [in] Value copied by the queue.
 * @param received [out] Valid output; unchanged if either operation fails.
 * @return Actual queue status. Concurrent producers/consumers are not supported here.
 */
rtos_status_t ai_example_queue_roundtrip(uint32_t sample, uint32_t *received);
/** @brief Attempt a queue send from a legal syscall IRQ; never waits.
 * @param sample [in] Value to copy; a full queue returns TIMEOUT.
 * @return Actual queue status; the caller decides its drop/retry policy.
 */
rtos_status_t ai_example_queue_send_from_irq(uint32_t sample);
/** @brief Initialize a binary semaphore once before use.
 * @return Actual semaphore initialization result.
 */
rtos_status_t ai_example_prepare_signal(void);
/** @brief Give the signal from a legal syscall IRQ; OVERFLOW is not success.
 * @return Actual give result; the caller handles saturation according to its policy.
 */
rtos_status_t ai_example_signal_from_irq(void);
/** @brief Wait up to ten ticks for one signal from normal task context.
 * @return Actual take result, including timeout or cancellation.
 */
rtos_status_t ai_example_wait_signal(void);
/** @brief Initialize a mutex before use.
 * @return Actual mutex initialization result.
 */
rtos_status_t ai_example_prepare_mutex(void);
/** @brief Update a private value while holding its mutex in a running task.
 * @param value [in] Replacement value; no update occurs if take fails.
 * @return take failure or the subsequent give result.
 */
rtos_status_t ai_example_mutex_update(uint32_t value);
/** @brief Initialize an event object before use.
 * @return Actual event initialization result.
 */
rtos_status_t ai_example_prepare_event(void);
/** @brief Set the low two event bits from a legal syscall IRQ.
 * @return Actual post-operation event snapshot, not a status code.
 */
rtos_event_bits_t ai_example_set_event_from_irq(void);
/** @brief Wait for both low bits, clearing consumed bits, for at most ten ticks.
 * @return Snapshot; test (result & 3U) == 3U to determine condition satisfaction.
 */
rtos_event_bits_t ai_example_wait_event(void);

#if RTOS_CONFIG_USE_HEAP
/** @brief Allocate, use and return one heap buffer within this call.
 * @param bytes [in] Positive byte count, subject to available heap capacity.
 * @param last_byte [out] Valid output; unchanged on invalid input/allocation failure.
 * @return NULL/PARAM/NO_MEM or OK; caller owns no heap pointer on return.
 */
rtos_status_t ai_example_heap_use(uint32_t bytes, uint32_t *last_byte);
#endif

/** @brief Initialize one persistent four-block memory pool once.
 * @return Actual pool initialization result.
 */
rtos_status_t ai_example_prepare_pool(void);
/** @brief Borrow, fill and return one block; pool control/storage stay alive.
 * @return NO_MEM if empty, otherwise the actual block-return result.
 */
rtos_status_t ai_example_pool_use(void);

/**
 * @brief Initialize a persistent frame pool and descriptor queue before publication.
 * @return First initialization error or RTOS_OK. Do not publish on failure.
 */
rtos_status_t ai_example_frame_prepare(void);

/**
 * @brief Copy and submit one frame from a task or legal syscall IRQ without waiting.
 * @param[in] data Stable input for the duration of the call.
 * @param[in] size Payload length from 1 to 128 bytes.
 * @return NULL/PARAM, NO_MEM on pool exhaustion, or queue status. A failed cleanup
 *         takes precedence. On success only the consumer may access the queued block.
 */
rtos_status_t ai_example_frame_publish(const uint8_t *data, uint32_t size);

/**
 * @brief Consume one frame in a task, waiting for at most ten ticks.
 * @param[out] checksum Sum of payload bytes. Valid only on success.
 * @return NULL, receive failure or the actual block-return status.
 */
rtos_status_t ai_example_frame_consume(uint32_t *checksum);

/** @brief Create a persistent timer after its subsystem has been initialized.
 * @return Actual timer creation result; this does not start the timer.
 */
rtos_status_t ai_example_prepare_timer(void);
/** @brief Submit start; OK means command accepted, not callback already executed.
 * @return Actual timer-start result.
 */
rtos_status_t ai_example_start_timer(void);
/** @brief Start at a specified absolute Tick. */
rtos_status_t ai_example_timer_first_frame(rtos_tick_t deadline);
/** @brief Start with delete_sent=false. Keep it across retries after closing all sources. */
rtos_status_t ai_example_timer_retire(bool *delete_sent, uint32_t *ticket);
/** @brief Poll a successfully issued ticket later from the owning task. */
rtos_status_t ai_example_timer_poll(uint32_t ticket);
/** @brief Submit stop; this is not a generic callback-completion barrier.
 * @return Actual timer-stop result.
 */
rtos_status_t ai_example_stop_timer(void);
/** @brief Submit delete while keeping all timer storage alive permanently.
 * @return Actual timer-delete result; no storage is released on OK.
 */
rtos_status_t ai_example_request_timer_delete(void);

/**
 * @brief Sample a completed-work counter from a periodic supervisor.
 * @param [in,out] watchdog Storage owned by the supervisor.
 * @param [in] now Monotonic time in milliseconds.
 * @param [in] completed Sequence of completed transactions.
 * @param [in] initialize True only at startup or after explicit fault recovery.
 * @return RTOS_OK while healthy, RTOS_ERR_TIMEOUT once overdue or an input error.
 */
rtos_status_t ai_example_watchdog_sample(rtos_watchdog_t *watchdog, uint32_t now,
                                         uint32_t completed, bool initialize);

/** @brief Query system then memory snapshots in task context.
 * @param system [out] Valid system snapshot storage.
 * @param memory [out] Valid memory snapshot storage.
 * @return First failure; the two outputs are not an atomic combined snapshot.
 */
rtos_status_t ai_example_observe(rtos_perf_system_t *system, rtos_perf_memory_t *memory);

/**
 * @brief Read registered tasks in Thread context without scanning stack watermarks.
 * @param[out] rows Output records. Check RTOS_PERF_VALID_CPU before using CPU values.
 * @param[in] capacity Number of available records, greater than zero.
 * @param[out] written Actual number of records, possibly truncated. May be NULL.
 * @return Actual snapshot status, including RTOS_ERR_PARAM if monitoring is disabled.
 */
rtos_status_t ai_example_observe_basic(rtos_perf_task_t *rows, uint32_t capacity,
                                       uint32_t *written);

/**
 * @brief Scan one stack segment per monitoring period from task context.
 * @param[in] index Original row index in the registered task snapshot.
 * @param[in] row Stable snapshot row at the same index.
 * @param[in,out] cursor_words Start at zero. Retain progress only on RTOS_ERR_BUSY.
 * @param[out] free_bytes Valid only on RTOS_OK. Must be separate from cursor_words.
 * @return Snapshot status. Refresh the task list on RTOS_ERR_DELETED.
 */
rtos_status_t ai_example_scan_stack(uint32_t index, const rtos_perf_task_t *row,
                                    uint32_t *cursor_words, uint32_t *free_bytes);

/** @brief Send CDC bytes on an initialized device from normal task context.
 * @param busid [in] Valid initialized bus.
 * @param data [in] Readable bytes, valid throughout this call.
 * @param bytes [in] Positive accessible byte count, at most INT32_MAX.
 * @return Actual byte count; zero is ambiguous. USB-OFF sample returns zero.
 */
int32_t ai_example_cdc_write(uint8_t busid, const uint8_t *data, uint32_t bytes);
/** @brief Exchange one word inside a balanced, nonblocking critical section.
 * @param target [in,out] Naturally aligned accessible word.
 * @param value [in] Replacement value.
 * @param previous [out] Distinct naturally aligned accessible word.
 * @return NULL/PARAM or OK; legal task/syscall-IRQ contexts only.
 */
rtos_status_t ai_example_critical_exchange(volatile uint32_t *target, uint32_t value,
    uint32_t *previous);

/** @brief Last completed pipeline result; processed_count saturates at UINT32_MAX. */
typedef struct ai_example_handbook_result {
    uint32_t processed_count;
    uint32_t sequence;
    int32_t sample;
} ai_example_handbook_result_t;

#define AI_EXAMPLE_HANDBOOK_RESULT_READY ((rtos_event_bits_t)1U)
#define AI_EXAMPLE_HANDBOOK_OPERATION_FAILED ((rtos_event_bits_t)2U)

/** @brief Initialize persistent pipeline objects/worker once before rtos_start.
 * @return Actual initialization status; a failed startup requires application recovery/reset.
 * @note rtos_init must have succeeded. No concurrent caller/IRQ may use this pipeline yet.
 */
rtos_status_t ai_example_handbook_pipeline_init(void);
/** @brief Publish a copied message from a running task, waiting at most ten ticks.
 * @param sequence [in] Application message identity; wrap policy belongs to the application.
 * @param sample [in] Value copied into the message; no borrowed payload pointer.
 * @return Actual queue status; TIMEOUT means this message was not accepted.
 */
rtos_status_t ai_example_handbook_publish(uint32_t sequence, int32_t sample);
/** @brief Attempt one copied send from a legal syscall IRQ after pipeline publication.
 * @param sequence [in] Message identity assigned by this producer.
 * @param sample [in] Value copied during the call.
 * @return Actual queue status; caller must count/drop/retry a rejected message appropriately.
 */
rtos_status_t ai_example_handbook_publish_from_isr(uint32_t sequence, int32_t sample);
/** @brief Read the last completed result under a mutex from a running task.
 * @param result [out] Accessible snapshot; unchanged on failure or before the first result.
 * @return OK, TIMEOUT before a result/after lock timeout, or the actual lock error.
 */
rtos_status_t ai_example_handbook_read_result(ai_example_handbook_result_t *result);
/** @brief Wait for a coalesced result hint, clearing only the ready bit when satisfied.
 * @param timeout [in] Tick budget, NO_WAIT or FOREVER; normal finite limit applies.
 * @return Raw event snapshot; test RESULT_READY explicitly. FAILED alone is not completion.
 * @note Running task context only. The result mutex, not this hint, protects snapshot access.
 */
rtos_event_bits_t ai_example_handbook_wait_hint(rtos_tick_t timeout);
/** @brief Periodic producer task; never returns and uses a twenty-tick phase.
 * @param argument [in] Unused, may be NULL; queue storage must remain alive.
 */
void ai_example_handbook_periodic(void *argument);
/** @brief Alternative application entry after BSP preparation; starts this example only.
 * @return Initialization/creation error; successful scheduler start never returns.
 * @note Once only, before any RTOS-dependent application IRQ is enabled. Not daily main.c.
 */
rtos_status_t ai_example_handbook_start(void);
/** @brief Suspend/change priority/resume a caller-owned worker at a safe application boundary.
 * @param worker [in,out] Live, non-idle, non-current worker with persistent storage.
 * @param priority [in] New valid base priority.
 * @return Actual failure, otherwise OK; this is not a transactional business rollback.
 * @note One controller owns lifecycle. Worker is quiescent, holds no resource and is not waiting.
 *       No concurrent suspend/delete/resume is permitted. Originally suspended state is not kept.
 */
rtos_status_t ai_example_handbook_control_worker(rtos_tcb_t *worker, rtos_prio_t priority);

#if RTOS_CONFIG_USE_DIAG
/** @brief 任务同步写出一行，含 CRLF。返回前必须复制完数据。 */
typedef rtos_status_t (*ai_example_diag_write_t)(const char *line, uint32_t size);

/** @brief 输出一个已冻结的诊断窗口。写入失败后丢弃该次不完整输出。 */
rtos_status_t ai_example_diag_export(ai_example_diag_write_t write_line);
#endif

#endif /* RTOS_DOCS_AI_EXAMPLES_H_ */
