/**
 * @file    rtos_task.h
 * @brief   任务管理接口与 TCB 定义
 *
 * @details 提供任务创建、删除、挂起、恢复、延时、优先级修改及任务通知等功能。
 *          任务控制块(TCB)是内核最核心的数据结构，调度器通过 TCB 链表管理
 *          所有任务的状态切换。本实现采用优先级位图就绪表，O(1) 选取最高
 *          优先级任务。
 */
#ifndef RTOS_TASK_H_
#define RTOS_TASK_H_

#include <stdint.h>
#include "rtos_config.h"
#include "rtos_types.h"
#include "rtos_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================== TCB 定义 ============================== */

/**
 * @struct rtos_tcb
 * @brief  任务控制块。每个任务对应一个 TCB 实例。
 *
 * @details 字段排列顺序考虑了缓存友好性: 调度热路径字段(top_of_stack,
 *          priority, state, ready_list)集中在前部。
 *          栈顶指针是上下文切换最先访问的字段，必须位于偏移 0 处
 *          (与 PendSV 汇编代码约定的偏移一致)。
 */
struct rtos_tcb {
    /* ---- 上下文切换热字段 (偏移 0, 与汇编一致) ---- */
    rtos_stack_t *top_of_stack; /**< 当前栈顶(PendSV 第一访问)。 */
    rtos_stack_t *stack_base; /**< 栈底(用于溢出检测)。 */
    uint32_t stack_size; /**< 栈容量(字数)。 */

    /* ---- 调度字段 ---- */
    rtos_prio_t priority; /**< 当前优先级(0 最高)。 */
    rtos_prio_t base_priority; /**< 基础优先级(互斥锁优先级继承用)。 */
    rtos_task_state_t state; /**< 任务状态。 */
    rtos_bool_t is_static; /**< 是否静态分配(决定删除时是否回收 TCB)。 */
    rtos_bool_t is_creating_task; /**< 正在创建子任务，使用原有对齐间隙。 */
    uint8_t pi_slot; /**< 临界区内的继承路径临时编号，零表示不在当前路径。 */

    /* ---- 就绪表链表(同一优先级) ---- */
    struct rtos_tcb *next_ready; /**< 同优先级就绪链表后继。 */
    struct rtos_tcb *prev_ready; /**< 同优先级就绪链表前驱。 */
    struct rtos_tcb *next_all; /**< Live task registry, independent of performance monitoring. */

    /* ---- 阻塞字段 ---- */
    rtos_wait_node_t wait_node; /**< 等待节点(挂入对象等待链表)。 */
    rtos_tick_t wake_tick; /**< 唤醒时刻(用于 delay/超时)。 */
    void *blocked_on; /**< 阻塞所在对象(信号量/队列等)。 */
    rtos_status_t wait_result; /**< 唤醒结果(成功/超时)。 */

    /* ---- 任务通知(轻量级同步) ---- */
    volatile uint32_t notify_value; /**< 通知值。 */
    volatile uint8_t notify_state; /**< 通知状态(空闲/待处理/已接收)。 */

    /* ---- 标识与统计 ---- */
    char name[RTOS_CONFIG_MAX_TASK_NAME_LEN]; /**< 任务名。 */
    uint16_t task_epoch; /**< 任务编号的高位代次，复用名称数组后的对齐空隙。 */
    uint32_t task_id; /**< 非零任务编号，回绕时递增 task_epoch。 */
    uint32_t switch_count; /**< 被调度次数。 */

#if RTOS_CONFIG_CHECK_FOR_STACK_OVERFLOW
    uint32_t stack_magic; /**< 栈底魔数(溢出检测)。 */
#endif

#if RTOS_CONFIG_PERF_HOTPATH_STATS
    /* ---- 性能监视器字段(条件编译, 关闭时零开销) ---- */
    volatile uint32_t perf_run_cycles; /**< 累计运行周期数(DWT)或 Tick 数(回退)。 */
    volatile uint32_t perf_window_run_base; /**< 窗口起始运行周期数(算 CPU% 用)。 */
#endif
};

/**
 * @brief 任务身份值。只可由内核签发，在本次系统启动中按值复制使用。
 * @note 不包含任务指针。零初始化无效。字段仅供内核核验，不可自行拼装。
 */
typedef struct rtos_task_handle {
    uint32_t task_id;
    uint16_t epoch;
#if RTOS_CONFIG_TASK_REGISTRY_BUCKETS > 65536U
    uint32_t bucket;
#else
    uint16_t bucket;
#endif
} rtos_task_handle_t;

/* ============================== API ============================== */

#if RTOS_CONFIG_USE_DYNAMIC_TASKS
/**
 * @brief 创建任务(动态分配 TCB 与栈)。
 * @note 仅在 RTOS_CONFIG_USE_DYNAMIC_TASKS=1 时提供。
 * @details 默认创建方式: TCB 与栈均从 RTOS 堆分配, 删除任务时自动回收。
 *          适合大多数场景。
 *
 *          分配的内存:
 *            - TCB: sizeof(rtos_tcb_t) 字节
 *            - 栈:  stack_size * sizeof(rtos_stack_t) 字节
 *          任一次分配失败时，先尝试回收已切出的动态自删任务；有回收才重试一次。
 *          回收按进入时记录的数量设限，每项在同一临界区内摘链并释放 TCB 与栈。
 *          堆空间不足时返回 RTOS_ERR_NO_MEM，回收本次已分配内存且不修改 tcb_out。
 *
 * @param tcb_out    输出参数, 接收新建 TCB 指针(不可为 NULL)。
 * @param stack_size 栈大小(字数, 4 字节/字)。建议 >= RTOS_CONFIG_MINIMAL_STACK_SIZE。
 * @param entry      任务入口函数。
 * @param arg        传递给入口函数的参数(可为 NULL)。
 * @param priority   任务优先级(0=最高)。
 * @param name       任务名(可空, 会被复制到 TCB 内部缓冲区)。
 * @return RTOS_OK 或错误码。在创建任务的过程中重入返回 RTOS_ERR_BUSY。
 */
rtos_status_t rtos_task_create(rtos_tcb_t **tcb_out, uint32_t stack_size, rtos_task_func_t entry,
                               void *arg, rtos_prio_t priority, const char *name);

/** @brief 动态创建任务。在新任务可抢占之前发布身份，失败保持输出不变。 */
rtos_status_t rtos_task_handle_create(rtos_task_handle_t *handle_out, uint32_t stack_size,
                                      rtos_task_func_t entry, void *arg, rtos_prio_t priority,
                                      const char *name);
#endif

/**
 * @brief 创建任务(静态分配栈与 TCB)。
 * @details 用户提供 TCB 与栈存储, 内核不分配堆内存。删除任务时不回收 TCB/栈
 *          (由用户管理其生命周期)。适用于确定性内存布局、无堆场景。
 *          TCB 与栈须互不重叠，且不得覆盖其他存活或构造中的任务存储。
 *
 * @param tcb        静态 TCB 存储指针(不可为 NULL, 需 4 字节对齐)。
 * @param stack_buf  静态栈存储(不可为 NULL, 需 8 字节对齐)。
 * @param stack_size 栈大小(字数)。
 * @param entry      任务入口函数。
 * @param arg        传递给入口函数的参数。
 * @param priority   任务优先级(0=最高)。
 * @param name       任务名(可空)。
 * @return 成功为 RTOS_OK，范围非法为 RTOS_ERR_PARAM，已登记为 RTOS_ERR_ALREADY，
 *         在创建任务的过程中重入为 RTOS_ERR_BUSY。
 */
rtos_status_t rtos_task_create_static(rtos_tcb_t *tcb, rtos_stack_t *stack_buf, uint32_t stack_size,
                                      rtos_task_func_t entry, void *arg, rtos_prio_t priority,
                                      const char *name);

/**
 * @brief 静态创建并发布安全句柄，失败保持输出不变。
 * @note handle_out 必须独立于 TCB 和栈，其他参数同 rtos_task_create_static。
 */
rtos_status_t rtos_task_handle_create_static(rtos_task_handle_t *handle_out, rtos_tcb_t *tcb,
                                             rtos_stack_t *stack_buf, uint32_t stack_size,
                                             rtos_task_func_t entry, void *arg,
                                             rtos_prio_t priority, const char *name);

/** @brief 仅限线程。将寿命已受保护的活任务转换为句柄，NULL 指当前任务。 */
rtos_status_t rtos_task_get_handle(const rtos_tcb_t *task, rtos_task_handle_t *handle_out);

/* 以下操作在同一临界区完成身份核验与访问。无效格式返回 RTOS_ERR_PARAM，
 * 已注销的身份返回 RTOS_ERR_DELETED。句柄不续延任务或其业务对象的寿命。 */

/** @brief 查询有效优先级，失败保持输出不变。允许合规 ISR。 */
rtos_status_t rtos_task_handle_get_priority(rtos_task_handle_t handle, rtos_prio_t *priority_out);

/** @brief 对匹配的任务调级，继承与等待重排规则同 rtos_task_set_priority。 */
rtos_status_t rtos_task_handle_set_priority(rtos_task_handle_t handle, rtos_prio_t priority);

/** @brief 向匹配的任务发送通知，允许合规 ISR。 */
rtos_status_t rtos_task_handle_notify(rtos_task_handle_t handle, uint32_t value,
                                      rtos_notify_type_t type);

/** @brief 挂起匹配的任务，合规 ISR 只能挂起其他任务。 */
rtos_status_t rtos_task_handle_suspend(rtos_task_handle_t handle);

/** @brief 恢复匹配的任务，允许合规 ISR。 */
rtos_status_t rtos_task_handle_resume(rtos_task_handle_t handle);

/** @brief 仅限线程。删除匹配的任务，显式自身仍按自删处理。 */
rtos_status_t rtos_task_handle_delete(rtos_task_handle_t handle);

/**
 * @brief 删除任务。若删除自身，调度器立即切换。
 * @details 其他动态任务的 TCB 与栈在删除过程中释放；动态自删则先挂延期回收链，
 *          实际切出后由 Idle 或堆分配失败的动态任务创建路径逐项摘链并释放。
 *          每项摘链和两块存储释放受同一临界区保护；项间不额外维持该保护。
 *          无外层屏蔽且调度运行时，项与项之间允许 IRQ 与任务抢占。
 *          静态任务不回收(由用户管理)，静态自删也须等实际切出才能重用存储。
 *          动态任务删除后不得使用旧指针。静态任务可用 rtos_task_check_exit 确认切出。
 * @param [in] tcb 任务 TCB。NULL 表示删除当前任务。
 * @return 成功为 RTOS_OK。目标正创建任务时返回 RTOS_ERR_BUSY，不改变目标状态。
 *         中断、无目标、非法任务、自删不能切出分别返回 RTOS_ERR_ISR、RTOS_ERR_NULL、
 *         RTOS_ERR_PARAM、RTOS_ERR_SCHED。
 */
rtos_status_t rtos_task_delete(rtos_tcb_t *tcb);

/**
 * @brief 从已发布且存活的任务取得本次创建的编号，不转移所有权。
 * @param [in] task 任务地址。调用方保证对象在查询期间有效。
 * @param [out] id_out 成功时写入任务编号，失败保持原值。
 * @return 成功为 RTOS_OK，空指针为 RTOS_ERR_NULL，未发布或已删除为 RTOS_ERR_PARAM，
 *         中断中为 RTOS_ERR_ISR。
 * @note 仅 Thread 调用，不阻塞。编号为 32 位，不能跨复位或整圈分配依赖其唯一性。
 */
rtos_status_t rtos_task_get_id(const rtos_tcb_t *task, uint32_t *id_out);

/**
 * @brief 非阻塞确认指定代次的静态任务已删除且不再使用其栈。
 * @param [in] task 已成功创建的静态任务。查询前须保持 TCB 与栈有效、禁止并发复用。
 * @param [in] task_id 任务存活时通过 rtos_task_get_id 记录的编号。
 * @return 已切出为 RTOS_OK，未退出为 RTOS_ERR_BUSY，空指针为 RTOS_ERR_NULL，
 *         非静态或代次不符为 RTOS_ERR_PARAM，中断中为 RTOS_ERR_ISR。
 * @note 仅 Thread 调用。不得从删除钩子调用，不得传入已释放的动态任务地址。
 *       仅确认任务退出，不回收业务资源。应用须在复用存储前撤销全部外部引用。
 */
rtos_status_t rtos_task_check_exit(const rtos_tcb_t *task, uint32_t task_id);

/**
 * @brief 主动让出 CPU(触发一次调度)。
 * @details 当前任务移至同优先级队尾，调度器选择最高优先级就绪任务。
 *          合作模式下，只有为不同候选实际请求 PendSV 后，才保留本次让出许可；
 *          PendSV 提交时按最新就绪集合重选，覆盖期间 IRQ 唤醒或挂起候选的情况。
 *          调度暂停会取消该许可；普通 IRQ/Tick 仍不抢占运行中的合作式应用任务。
 * @note  中断或非运行状态下调用无操作。
 */
void rtos_task_yield(void);

/**
 * @brief 阻塞当前任务若干 Tick。
 * @param ticks 阻塞时长。RTOS_NO_WAIT 等价于 yield。
 * @note  不可在中断中调用(ISR 中调用为空操作)。
 */
void rtos_task_delay(rtos_tick_t ticks);

/**
 * @brief 按周期推进唤醒时刻；落后时跳过错失周期并等待下个时刻。
 * @param [in,out] last_wake_tick 上次计划时刻，首次取当前 Tick。因挂起、恢复而提前
 *        返回后，下一次调用仍等原来的未来时刻。两次调用间隔须小于半圈。
 * @param period 非零周期，单位 Tick；须遵守有限等待范围约束。
 * @note  不可在中断中调用(ISR 中调用为空操作)。
 */
void rtos_task_delay_until(rtos_tick_t *last_wake_tick, rtos_tick_t period);

/** @brief 获取当前任务 TCB。 */
rtos_tcb_t *rtos_task_get_current(void);

/** @brief 获取任务优先级。 */
rtos_prio_t rtos_task_get_priority(const rtos_tcb_t *tcb);

/** @brief 设置任务优先级(可能触发立即抢占)。 */
rtos_status_t rtos_task_set_priority(rtos_tcb_t *tcb, rtos_prio_t prio);

/**
 * @brief 挂起任务(不参与调度)。
 * @note  合法系统调用中断可挂起其他任务；ISR 挂起当前任务返回 RTOS_ERR_ISR。
 */
rtos_status_t rtos_task_suspend(rtos_tcb_t *tcb);

/**
 * @brief 恢复挂起的任务。
 * @note  可在中断中调用(典型用法: ISR 中唤醒等待数据的任务)。
 *        若恢复任务优先级更高，中断退出后自动切换。
 */
rtos_status_t rtos_task_resume(rtos_tcb_t *tcb);

/**
 * @brief 通知任务(发送值/位/计数)。
 * @note  可在中断中调用(典型用法: ISR 中通知任务有事件发生)。
 *        这是 ISR→任务同步的最快路径(无独立对象，直接写 TCB)。
 */
rtos_status_t rtos_task_notify(rtos_tcb_t *tcb, uint32_t value, rtos_notify_type_t type);

/**
 * @brief 等待通知。
 * @note  不可在中断中调用(会阻塞)。
 */
rtos_status_t rtos_task_notify_wait(rtos_tick_t timeout, uint32_t *recv_value);

/** @brief 仅限线程。用剩余预算等待当前任务的通知，只有成功时才能使用输出值。 */
rtos_status_t rtos_task_notify_wait_until(rtos_deadline_t deadline, uint32_t *recv_value);

/** @brief 申请空闲钩子(用户可重新定义 rtos_idle_hook)。 */
void rtos_idle_hook(void);

/** @brief 空闲任务主体(内部使用)。 */
void rtos_idle_task(void *arg);

/**
 * @brief 栈溢出检测钩子(用户可重定义，默认无限循环)。
 * @details Idle 周期巡检后，逐项在临界区复核任务仍登记且栈仍异常，再暂停调度。
 *          钩子在该临界区外的 Idle/Thread 上下文执行，硬件 IRQ 保持开放，
 *          RTOS Tick 与到期处理暂停且不补偿；钩子返回后由内核恢复调度。
 * @param tcb 仍存活且栈异常的借用 TCB，仅本次回调期间有效，不是字段一致快照。
 * @note  仅做短小非阻塞诊断或复位；不得等待其他任务、RTOS Tick 或阻塞式日志。
 *        不得自行控制调度、删除/释放传入 TCB 及其栈、长期保存指针。
 *        IRQ 开放不代表任意 RTOS API 都可安全调用；异常现场仍可能已损坏。
 */
void rtos_stack_overflow_hook(rtos_tcb_t *tcb);

/** @brief 任务删除钩子(仅在 RTOS_CONFIG_USE_DELETE_HOOK=1 时调用, 用户可重定义)。 */
void rtos_task_delete_hook(rtos_tcb_t *tcb);

/** @brief 断言失败处理(用户可重定义)。 */
void rtos_assert_fail(const char *cond, const char *file, int line);

#ifdef __cplusplus
}
#endif

#endif /* RTOS_TASK_H_ */
