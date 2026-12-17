# BitRTOS 源码导览

**简体中文** · [English source map and design](../docs/en/rtos_design.md)

按符号查调用约束请看 [API 参考](../docs/api.md)，按业务查用法请看[应用示例](../examples/README.md)。
公共头还声明了内核内部接口与移植入口，调用前请核对各符号的分类。

自研实现按共享状态的归属组织，公共头文件统一保留在 `Core/Inc/`。源码目录分别对应内核机制、IPC 对象、内存、后台服务、USB 适配和处理器端口；第三方 CherryUSB 保留独立边界。

```text
BitRTOS/
├── Core/
│   ├── Inc/                       # 公共 API、公共类型、配置和端口接口
│   ├── Private/
│   │   ├── rtos_internal.h        # 模块间私有协议
│   │   └── rtos_tick_internal.h   # 32 位 Tick 距离及半区间规则
│   └── Src/
│       ├── rtos_kernel.c          # 初始化编排、启动入口、版本和默认弱钩子
│       ├── rtos_sched.c           # 就绪/延时结构、tick、调度决策和切换提交
│       ├── rtos_task.c            # TCB 生命周期、通知、挂起/恢复和延期回收
│       └── rtos_wait.c            # 共用等待链、阻塞登记、唤醒和优先级重挂
├── IPC/
│   ├── rtos_sem.c                 # 信号量计数与令牌授予
│   ├── rtos_mutex.c               # 互斥所有权、递归与传递优先级继承
│   ├── rtos_queue.c               # 环形队列、阻塞发送/接收与单次拷贝交接
│   └── rtos_event.c               # 事件位条件、ANY/ALL 和消费式清位
├── Memory/
│   ├── rtos_heap.c                # 通用堆、按地址 first-fit 和前向合并
│   └── rtos_mempool.c             # 固定块池；公共头文件仍为 rtos_mem.h
├── Services/
│   ├── rtos_timer.c               # 软件定时器命令队列和服务任务
│   ├── rtos_watchdog.c            # 业务进度和锁存超时检查
│   ├── rtos_diag.c                # 可裁剪的临界区、业务标记与时基诊断
│   └── rtos_perf.c                # DWT 记账、观察注册表和统计查询
├── USB/
│   ├── rtos_usb_osal.c            # RTOS 句柄封装、对象池、USB 堆与 usb_osal_*
│   ├── rtos_usb_device.c          # 复合设备描述符、CDC/HID、F446 FIFO 策略
│   └── rtos_usb_msc.c             # MSC RAM 盘后端与扇区统计
├── Port/                          # 处理器选型与移植说明
│   ├── GCC/ARM_*/port.c            # 按 Cortex-M 内核和浮点 ABI 选择
│   ├── GCC/ESP_RV32/port.c         # ESP32-C2/C3/C6/H2 主核
│   └── GCC/ESP_XTENSA/port.c       # ESP32/S2/S3 窗口 ABI，单应用核
└── lib/third/CherryUSB/           # 裁剪后的第三方设备栈及 DWC2 驱动
```

## 模块为什么这样划分

`rtos_kernel.c` 负责把系统建立起来，`rtos_sched.c` 负责运行中的时间和调度，`rtos_task.c` 持有任务地址登记链及延迟释放链。任务通知直接操作 TCB，并依赖任务身份校验，因此继续放在任务模块。`rtos_wait.c` 提取原本散在任务模块中的共用等待机制，供 IPC、超时清理和优先级继承使用。

信号量、互斥锁、队列和事件组共享等待协议，但分别管理令牌、所有权、消息和位条件，继续保留四个实现文件。合并这些对象会扩大单文件职责，不能消除它们的语义差异。通用堆和固定块池同属内存管理，但分配算法、元数据与时延不同，因此只归入共同目录，不合成一个分配器。

`RTOS_CONFIG_USE_HEAP=0` 时可省略 `Memory/rtos_heap.c`，也可保留在源文件清单中。
静态任务、固定块池和 IPC 不依赖该实现。保留堆并禁用动态任务时只需设置
`RTOS_CONFIG_USE_DYNAMIC_TASKS=0`。切换配置后全量重编。

`rtos_heap.c` 实现 `rtos_heap.h` 声明的通用堆 API。分配按地址 first-fit 搜索，检查点可跳过
已知不足的前缀。释放最多合并紧邻的高地址空闲块，申请较大空间时按需合并连续空闲块。
[通用堆契约](../docs/api.md#api-rtos_heap_init) · [固定池与所有权](../docs/README.md#ipc-memory)

就绪环与延时链共同复用 TCB 链接字段，到期处理直接把任务送回就绪集合，仍由调度器统一维护；本次不为减少文件行数增加新的热路径接口。USB 的两层 OSAL 封装合并到一个文件；CDC/HID 共享设备会话、描述符和回调状态，保持在设备文件中；MSC 存储后端单列，便于替换为实际介质。

Tick 的模距离、到期判断和有限上限由私有 Tick 头集中定义。调度器负责延时链，软件定时器负责活跃链，队列在登记等待时按同一规则换算绝对截止时间。

```mermaid
flowchart TB
    app["应用：包含 Core/Inc 中的公共头文件"]
    objects["IPC / Memory / Services / USB"]
    task["任务生命周期与通知：rtos_task.c"]
    wait["共用等待协议：rtos_wait.c"]
    sched["就绪与延时、调度提交：rtos_sched.c"]
    port["异常与寄存器现场：Port/GCC"]
    app --> objects
    app --> task
    objects --> wait
    task --> wait
    wait --> sched
    sched -->|请求切换| port
    port -->|tick / 提交切换| sched
```

箭头说明主要协作，不表示严格无环的依赖图。对象模块也会读写 TCB；任务删除需协调互斥锁和堆；初始化入口调用服务模块。内部协作声明集中在 `Core/Private/rtos_internal.h`，共享状态和保护规则见[设计手册](../docs/rtos_design.md)。

## 建议阅读顺序

1. 从 [rtos.h](Core/Inc/rtos.h)、[rtos_types.h](Core/Inc/rtos_types.h) 与 [rtos_task.h](Core/Inc/rtos_task.h) 建立 API、TCB 和等待节点模型。
2. 读 [rtos_kernel.c](Core/Src/rtos_kernel.c) 的初始化顺序，再读 [rtos_sched.c](Core/Src/rtos_sched.c) 的 `rtos_sched_start/schedule/commit_context_switch`。
3. 对照 [处理器端口](Port/README.md) 与 [rtos_port.h](Core/Inc/rtos_port.h)，区分调度候选、临界区解除和实际异常切换。
4. 沿 [rtos_sem.c](IPC/rtos_sem.c) 的一次 `take/give` 跟进 [rtos_wait.c](Core/Src/rtos_wait.c)，再追踪 tick 超时及 task 的挂起、删除、改优先级路径。
5. 按业务继续读互斥继承、队列交接、事件位、定时器及内存；USB 从 OSAL、设备会话到 MSC 后端依次阅读。

## 添加到应用工程

将 `Core/Inc` 作为公共包含路径，内核另需 `Core/Private`。
编译 `Core/Src`、`IPC`、`Memory` 和 `Services` 的 C 文件，按
[处理器端口表](Port/README.md) 选择一个完整的 `port.c` 编译。首次接入建议定义
`RTOS_CONFIG_USE_USB=0`，关闭 USB 适配。需要 USB 时请按[设备接入指南](../docs/README.md#usb)补齐组件与板级资源。

应用通过 `rtos.h` 使用公共接口。更换端口、升级内核或修改配置后要完整重编，
以免任务控制块、内存池或性能快照结构的布局不一致。
