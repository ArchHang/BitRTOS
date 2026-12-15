# BitRTOS

面向单核 Arm Cortex-M 微控制器的实时操作系统内核。使用 Arm GNU GCC 编译，可直接集成到已有的 MCU 工程。

[快速开始](docs/README.md#integration) · [移植选型](BitRTOS/Port/README.md) · [应用示例](examples/README.md) · [API 参考](docs/api.md#catalog) · [内部架构](docs/rtos_design.md)

**离线阅读**　[下载单文件开发手册](https://raw.githubusercontent.com/ArchHang/BitRTOS/main/docs/BitRTOS-developer-handbook.html)，保存为 HTML 后用浏览器打开。章节、搜索和 API 契约均内嵌，查看仓库源码链接需要联网。

## 仓库内容

| 路径 | 用途 |
|---|---|
| [BitRTOS/](BitRTOS/README.md) | 内核源码、公共头文件、处理器端口和可选 USB 设备适配 |
| [examples/](examples/README.md) | 任务、采样流水线、IPC、内存、定时器、监视和 USB 用法 |
| [docs/](docs/README.md) | 开发与排障指南、API 参考、内部架构和离线手册 |
| [tools/bitrtos.py](tools/bitrtos.py) | 在主机上查询契约、检查应用和核对随附示例，使用 Python 3.9 及以上版本的标准库 |

从仓库根目录运行 `python -B tools/bitrtos.py lookup rtos_queue_send` 可直接查看发送契约和示例行号。
用 `python -B tools/bitrtos.py verify --strict` 核对参考资料与示例。工具无需加入固件构建，使用范围见[应用检查指南](docs/README.md#contract-checks)。

## 从旧版升级

**请使用同一套头文件和配置，全量重编内核、应用及依赖内核类型的库。** 等待节点与 TCB 的布局已变，旧版二进制不能混用。关闭 `RTOS_CONFIG_SEM_WAIT_BITMAP` 还会改变信号量及内嵌信号量的对象布局。

- 移植时移除旧的端口生成步骤，直接选择[目标内核的完整 port.c](BitRTOS/Port/README.md)。替换旧副本后检查异常向量，避免同一个端口编译两次。
- 原开发指南与 AI 文档已合并到[开发手册](docs/README.md)和[API 参考](docs/api.md)。自动化脚本读取 [docs/api_index.json](docs/api_index.json)，注意符号的配置要求和调用角色。

## 接入已有工程

板级工程提供启动文件、链接脚本、系统时钟、异常向量及外设驱动。只需引入 `BitRTOS/` 下的所需模块。获取当前版本可运行

```sh
git clone --depth 1 https://github.com/ArchHang/BitRTOS.git
```

### 1. 选择源文件

以下路径从仓库根目录算起。首次接入建议先关闭 USB，在所有编译单元统一定义 `RTOS_CONFIG_USE_USB=0`。

**无堆接入**　统一定义 `RTOS_CONFIG_USE_HEAP=0`，用 `rtos_task_create_static()` 创建任务。
固定块池、队列和软件定时器可继续使用。默认配置保留动态任务与应用堆。
只想禁止动态创建任务时，单独设置 `RTOS_CONFIG_USE_DYNAMIC_TASKS=0`。
详见[存储模式与迁移步骤](docs/README.md#heapless)。

| 工程设置 | 添加内容 |
|---|---|
| 公共头文件路径 | `BitRTOS/Core/Inc` |
| 内核私有头文件路径 | `BitRTOS/Core/Private` |
| C 源文件 | `BitRTOS/Core/Src`、`BitRTOS/IPC`、`BitRTOS/Memory`、`BitRTOS/Services` 下的全部 `.c` |
| 处理器端口 | 从 `BitRTOS/Port/GCC` 中直接复制或引用目标内核的 `port.c` |

**每个端口目录都提供完整实现，工程只编译其中一个。** 例如使用硬件浮点的 STM32F446 可选择 [ARM_CM4F](BitRTOS/Port/GCC/ARM_CM4F/port.c)，
并统一使用 `-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard`。
M0、M0+、M3、M4、M7、M23、M33 及对应浮点选项见[完整端口表](BitRTOS/Port/README.md)。

### 2. 配置时钟与中断

- 在 [rtos_config.h](BitRTOS/Core/Inc/rtos_config.h) 中选取配置。所有单元使用一致的配置、浮点 ABI 和中断优先级位数，修改后全量重编。
- 板级代码在启动前更新 `SystemCoreClock`，设置 PendSV 和 SysTick 为最低优先级，主线内核的 SVC 建议设为最高可配置优先级。
- 连接 PendSV、SysTick 及所选端口需要的 SVC。PendSV 与 SVC 直接映射到端口入口，或用汇编尾跳保留异常现场。与 HAL 共用 SysTick 时，核对[节拍归属](docs/README.md#检查异常向量和-tick-的所有者)。

### 3. 启动任务

应用包含 `rtos.h`。先调用 `rtos_init()`，再建立通信对象与任务，最后调用 `rtos_start()`。
每一步检查返回值。调度器启动成功后由首任务接管，启动函数不会返回。

- **第一个任务**　按[最小静态任务](docs/README.md#最小静态任务)提供 GPIO 翻转函数，了解任务栈、优先级和相对延时。
- **完整数据通路**　加入 [handbook.c](examples/handbook.c) 和 [ai_examples.h](examples/ai_examples.h)。完成板级初始化后调用 `ai_example_handbook_start()`，由它初始化内核并创建生产者和消费者。具体过程见[采样流水线](docs/README.md#workflow)。

## 按需求选功能

| 需求 | 可用机制 |
|---|---|
| 周期控制与调度 | [固定优先级调度、任务通知、绝对周期、软件定时器](docs/README.md#kernel) |
| 任务间传递数据或同步 | [队列、信号量、优先级继承互斥锁、事件组](docs/README.md#ipc-memory) |
| 管理有限 RAM | [静态任务、固定块池、带检查点的线性堆](docs/README.md#ipc-memory) |
| 定位任务无进展或异常 | [进度看门狗、性能快照与故障排查](docs/README.md#engineering) |
| 接入 USB 设备 | [CherryUSB、CDC ACM、HID 与 MSC](docs/README.md#usb)，需配置目标控制器及其 BSP |
| 使用代码助手 | [AI 开发入口](AGENTS.md)和[机器可读 API 索引](docs/api_index.json) |
