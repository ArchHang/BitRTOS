# 可编译调用示例

**简体中文** · [English example guide](../docs/en/README.md#examples)

应用从 [ai_examples.h](ai_examples.h) 引用示例声明。按功能选用相应的 C 文件，
将 `BitRTOS/Core/Inc` 和本目录加入头文件搜索路径。示例依赖同版内核及目标 BSP。
`ai_example_*` 为应用示例函数，内核接口见 [API 索引](../docs/api_index.json)。

第一次接入可先照 [最小静态任务](../docs/README.md#最小静态任务) 配好时基和异常，
再用 [handbook.c](handbook.c) 串起生产者、队列和消费者。

[resources-f446re.json](resources-f446re.json) 供主机端 `resources` 和 `check --elf` 使用，不参与编译。移植时先核对链接脚本和预留空间，再按[资源检查指南](../docs/README.md#resource-checks)设置上限和增长预算。

| 文件 | 用途及调用前提 |
|---|---|
| [handbook.c](handbook.c) | 一次启动的queue/mutex/event业务链、周期任务及替代启动；下文说明其失败/寿命协议 |
| [task_notify.c](task_notify.c) | 在 `rtos_init` 后创建静态任务，成功后再启用使用安全句柄的 IRQ。VALUE 通知只保留最新值。`ai_example_forward_until` 用同一份预算收发两个字队列，发送失败时保留已取出的消息供重试。 |
| [ipc.c](ipc.c) | queue/sem/mutex/event各自初始化一次后再发布；普通等待及mutex更新在运行任务中调用；`*_from_irq`必须在合法系统调用IRQ，或由合法任务调用。另含 `ai_example_sample_*` 单核采样示例，先初始化，再由唯一合法 IRQ 写入、唯一任务按批次取走，满 64 项时拒绝新样本。见[使用约束](../docs/README.md#采样中断频繁时如何减少逐条唤醒) |
| [memory.c](memory.c) | `RTOS_CONFIG_USE_HEAP=1` 时提供堆示例，函数内完成借还。固定池用法在无堆模式下也可用，池和底层数组保持有效，池只初始化一次 |
| [timer.c](timer.c) | 定时器子系统已初始化，配置开启时`rtos_init`会自动完成；关闭该自动初始化时须先显式调用`rtos_timer_init`；对象/回调参数终身有效，delete后不立即释放或重建 |
| [diagnostics.c](diagnostics.c) | 开启 `RTOS_CONFIG_USE_DIAG` 时，任务冻结窗口后调用 `ai_example_diag_export`。回调同步复制数据，终端或 AI 用 [diagnose](../docs/README.md#diagnostic-window) 还原各阶段。 |
| [observation.c](observation.c) | 正常任务读取perf输出，检查每次状态；两份快照不是联合事务；临界区示例不阻塞、不打印，保持成对退出 |
| [usb.c](usb.c) | 板级时钟/引脚/IRQ/设备栈初始化及真实主机连接由业务完成；函数返回实际字节数，调用者核对是否完整；关闭配置的示例返回0，不表示USB成功 |

## 集成顺序和互斥使用

`timer.c` 的 `ai_example_timer_first_frame` 用于指定首次绝对期限。关停时由同一个管理者
先停止所有命令源，并等待在途调用退出。将 `delete_sent` 初始化为 false，提交
`ai_example_timer_retire`，若只提交了删除，保留该标志并稍后重试。成功取得票号后改用
`ai_example_timer_poll`。屏障不替代回调派生工作的完成确认，也不允许回收后再提交旧指针。

1. 板级准备，检查`rtos_init()`结果。
2. 只初始化所选示例的私有对象，逐个检查prepare返回值；多个prepare不是事务，失败时
   不得启动引用失败对象的执行者。局部初始化演示各自独立，应用负责自己的回滚策略。
3. 创建worker成功后公布TCB；IRQ优先级满足门槛后才使能对应中断。
4. 调用`rtos_start()`。在运行任务里使用等待、互斥锁、perf和USB业务入口。

`ai_example_queue_roundtrip`要求私有队列初始为空且整个调用由唯一执行者使用，用来说明
按值复制和输出检查；它不能与`ai_example_queue_send_from_irq`或其他消费者并发使用。
IRQ发送例子供另一种集成方式选择，接收逻辑应在本示例文件内使用私有队列，或由应用
按此模式建立自己可访问的队列；当前示例没有导出该静态队列句柄。不要把这些入口
全部同时调用后假定它们构成已验证的生产数据管线。

事件等待返回位快照而非错误码。仅当`(result & 3U) == 3U`时条件满足，其他结果不能
直接等同于超时或某一种错误。二值信号量已满时give返回OVERFLOW，业务须按事件合并
或计数需求处理，不能把所有非OK都无条件重试。

`task_notify.c` 的 `ai_example_request_exit` 是独立的静态任务关停示例。目标任务需专用通知位 0
表示退出，收到后停止接收工作、清理业务资源并自删。上文的持久 worker 使用 VALUE 通知，
不能直接作此示例的目标。管理任务须独占任务生命周期，在允许目标退出前记录其编号。
示例最多执行十次一 Tick 延时，实际完成时间还受调度影响。超时或错误时继续保留静态存储。

`timer.c` 的 `ai_example_watchdog_sample` 可独立使用，无需初始化软件定时器。
监控任务首次传入 `initialize=true`，之后每 5 ms 同步读取一次业务完成计数并传入
`initialize=false`。示例允许最多 50 ms 无进展，恰好 50 ms 即锁存超时。
业务完成计数只在整笔事务提交后递增。多通道监控时，只有所有必需通道均返回
`RTOS_OK` 才允许喂硬件看门狗。超时后先记录故障并执行恢复策略，禁止循环重置监测基线。

没有示例替代对象关闭协议、硬件初始化、USB物理互操作或存储寿命同步。
任务函数不会返回；控制块/栈和池均有静态寿命；临界区示例要求target/previous自然对齐、
可访问且不重叠。示例不实现自动任务删除清理或撤销裸指针。

## 用索引池和短描述符传递采样帧

[memory.c](memory.c) 使用 8 个 128 字节块、1 个 32 位占用字和 4 个队列槽。
在 F446 上，每个描述符是 4 字节指针加 4 字节长度。队列仅复制描述符。

1. 调用 `ai_example_frame_prepare`，成功后再启用生产者和消费者。池、位图和队列均常驻。
2. 生产者调用 `ai_example_frame_publish`。无空闲块时收到 `RTOS_ERR_NO_MEM`。
   申请成功后先在队列临界区外复制载荷，再零等待提交。队列满时归还块，并返回
   `RTOS_ERR_TIMEOUT`。若归还异常，优先返回归还错误，由应用停止生产并核查账本。
3. 队列接纳描述符后，生产者不得再碰该块，即使消费者已抢占并归还。消费者任务以
   `ai_example_frame_consume` 等待至多十拍，成功取得描述符后求字节和并归还。
4. 关停时先停生产端，等在途生产者退出，再排空队列、等待消费者归还。不得强删仍持块的
   任务或直接销毁非空队列。位图能拦截未复用块的双重释放，不能识别复用后的旧地址。

只有系统调用级 IRQ 可发布。F446 默认逻辑优先级 5 至 15。ISR 仍要承担最多 128 字节的
复制成本，若时限更紧，应改由任务提交。优先级 0 至 4 的中断不能进入上述 RTOS API。

[observation.c](observation.c) 中的 `ai_example_observe_basic` 读取不扫栈的基础快照。
检查状态和实际条数后，再依 `RTOS_PERF_VALID_CPU` 判读 CPU 百分比。需要水印时单独调用
`rtos_perf_get_task` 或 `rtos_perf_get_all_tasks`。

## 采样流水线的使用协议

本目录的演示函数按文件维护，以下为 handbook.c 的 8 个调用入口。

1. 先准备 BSP 时钟、向量、FPU 和内存。由板级 main 调用 `ai_example_handbook_start()`，
   它依次初始化内核和流水线、建立周期生产者并启动调度器。成功后不返回，应用无需重复初始化。
2. 所有控制块、消息存储、TCB与8字节对齐栈永久存活。初始化仅一次，在调度/IRQ发布前完成；
   ready此后不变。初始化失败不回滚已经建立的静态对象，禁止继续start、放行来源或直接重试，
   由应用执行启动错误处理/复位。这是明确的fail-stop策略，不是可热重启组件。
3. 周期生产者优先级12、消费者10，各256字栈；默认timer/idle另计。生产每20tick调用一次，
   有限发送使用10tick等待预算，失败跳过并置错误hint；ISR发送NO_WAIT，其调用者必须处理拒收。
4. 每消息复制sequence/sample两字段；阻塞发送的局部消息保持到函数返回。sequence模2^32递增，
   与是否接纳独立；接多个源时须自行规定来源/序号命名空间，不将其当作全消息账本。
5. consumer在mutex下更新最后结果，processed_count饱和；read_result用锁取得一致快照，
   无首次结果或失败时不写输出。结果仅是最后值，不保证每一条处理结果独立交付。
6. RESULT_READY是合并提示，wait_hint清这个位而不清FAILED。返回完整快照可能仅有FAILED=2，
   必须按RESULT_READY掩码判断；结果mutex负责数据一致性，event不替代它。
7. control_worker只适用于单一生命周期控制者持有的、已到安全点且无持锁/未完成等待的worker，
   正常任务上下文使用。它不保留原先已挂起状态，也不回滚资源/外设事务，不作为通用暂停协议。

本例不演示动态关闭、事务补偿、自动重传、物理外设配置或强制删除后的业务恢复。
相关对象生命周期、数据交接与错误处理见[设计手册](../docs/rtos_design.md)和[采样实战](../docs/README.md#workflow)。
