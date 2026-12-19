# BitRTOS

**简体中文** · [English](README.en.md)

面向单核 MCU 的实时操作系统内核。提供 Arm Cortex-M、乐鑫 RV32 和 Xtensa 的 GCC 端口。双核 ESP 型号只使用一个应用核。

[快速开始](docs/README.md#integration) · [移植选型](BitRTOS/Port/README.md) · [应用示例](examples/README.md) · [API 参考](docs/api.md#catalog) · [内部架构](docs/rtos_design.md)

**离线阅读**　[下载单文件开发手册](https://raw.githubusercontent.com/ArchHang/BitRTOS/main/docs/BitRTOS-developer-handbook.html)，保存为 HTML 后用浏览器打开。章节、搜索和 API 契约均内嵌，查看仓库源码链接需要联网。

## 仓库内容

| 路径 | 用途 |
|---|---|
| [BitRTOS/](BitRTOS/README.md) | 内核源码、公共头文件、处理器端口和可选 USB 设备适配 |
| [examples/](examples/README.md) | 任务、采样流水线、IPC、内存、定时器、监视和 USB 用法 |
| [docs/](docs/README.md) | 开发与排障指南、API 参考、内部架构和离线手册 |
| [tools/bitrtos.py](tools/bitrtos.py) | 查询契约、检查应用、分析诊断窗口和核对固件资源，使用 Python 3.9 及以上版本的标准库 |
| [BitRTOS Skill](.agents/skills/bitrtos/SKILL.md) · [可选 MCP 服务](tools/bitrtos_mcp.py) | 让代码助手按项目契约审查应用，见[接入与权限说明](docs/README.md#ai-tools) |

在 Codex 中打开本仓库，用 `$bitrtos 审查 examples/handbook.c 中的队列容量、等待条件和失败处理` 即可开始。Skill 可以直接使用命令行工具。支持 MCP 的编辑器也可以单独接入本地只读服务，服务使用独立的 Python 3.10 及以上版本环境。

从仓库根目录运行 `python -B tools/bitrtos.py lookup rtos_queue_send` 可直接查看发送契约和示例行号。

定位偶发延迟时，参照[窗口诊断指南](docs/README.md#diagnostic-window)开启诊断并导出一次采集。运行 `python -B tools/bitrtos.py diagnose capture.txt --budget-us 2000` 查看各阶段耗时和临界区入口，加 `--json` 可交给自动化工具读取。
用 `python -B tools/bitrtos.py verify --strict` 核对参考资料与示例。工具无需加入固件构建，使用范围见[应用检查指南](docs/README.md#contract-checks)。

检查数组容量后，可用 `python -B tools/bitrtos.py resources build/app.elf --budget examples/resources-f446re.json` 查看最终固件的 Flash、SRAM 和主要静态对象。其他芯片按实际链接布局调整预算。基线比较、无堆检查和 GCC 单帧限制见[资源检查指南](docs/README.md#resource-checks)。

## 从旧版升级

**升级时请全量重编内核、应用及依赖内核类型的库。** 任务控制块和事件组的内部字段发生变化，即使结构体大小相同，也不能混用新旧目标文件。各编译单元须使用相同版本的头文件和配置。改变 `RTOS_CONFIG_SEM_WAIT_BITMAP` 还会影响信号量及内嵌信号量的对象布局。

- 移植时移除旧的端口生成步骤，直接选择[目标内核的完整 port.c](BitRTOS/Port/README.md)。替换旧副本后检查异常向量，避免同一个端口编译两次。
- 使用固定源文件清单的工程应同步 `Core/Inc/rtos_diag.h` 和 `Services/rtos_diag.c`。诊断默认关闭。开启时所有编译单元统一设置 `RTOS_CONFIG_USE_DIAG=1`，再按目标选择时钟。
- 原有等待接口继续可用。多步操作需要共享一次超时预算时，用 [rtos_deadline_after](docs/api.md#api-rtos_deadline_after) 创建截止时间，传给支持该参数的 `*_until` 接口。
- 任务会删除和重建时，异步请求可保存[任务句柄](docs/api.md#api-rtos_task_handle_create_static)。回调携带原请求的句柄，收到 `RTOS_ERR_DELETED` 后按过期请求处理。
- 周期监控可用 [rtos_perf_scan_stack](docs/api.md#api-rtos_perf_scan_stack) 限制每次扫描的字数。读取 CPU 和栈统计时先核对有效位。
- 使用自动化脚本时一起更新 `tools/`、[API 参考](docs/api.md)、[契约索引](docs/api_index.json)和示例，避免混用不同版本的规则与声明。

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

ESP32-C2/C3/C6/H2 选择 [ESP_RV32](BitRTOS/Port/GCC/ESP_RV32/port.c)，ESP32/S2/S3 选择 [ESP_XTENSA](BitRTOS/Port/GCC/ESP_XTENSA/port.c)。按 [ESP 裸机接入清单](BitRTOS/Port/README.md#esp)配置目标宏、ABI、向量和时基。后文的 NVIC、SVC、PendSV 和 SysTick 设置只适用于 Cortex-M。

### 2. 配置时钟与中断

- 在 [rtos_config.h](BitRTOS/Core/Inc/rtos_config.h) 中选取配置。所有单元使用一致的配置、浮点 ABI 和中断优先级位数，修改后全量重编。
- 启动前更新 `SystemCoreClock`。ESP 由端口安装向量和时基，外设中断交给 [`rtos_esp_irq_handler`](docs/api.md#api-rtos_esp_irq_handler)。Cortex-M 将 PendSV 和 SysTick 设为最低优先级，主线内核的 SVC 建议设为最高可配置优先级。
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
| 使用代码助手 | [Skill 与 MCP](docs/README.md#ai-tools)、[AI 开发入口](AGENTS.md)和[机器可读 API 索引](docs/api_index.json) |
