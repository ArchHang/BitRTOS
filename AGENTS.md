# 使用 BitRTOS 编写应用

**简体中文** · [English contributor and AI guide](docs/en/README.md#engineering)

仓库级 [`$bitrtos`](.agents/skills/bitrtos/SKILL.md) 提供接入与审查流程。[本地 MCP 服务](docs/README.md#ai-tools)按需启用。选择与目标版本对应的工具和契约，遵守用户选定的读取范围。若 MCP 返回 `next_offset`，继续分页直至读完需要的记录。工具报错与发现应用缺陷应分开报告。

1. 先看[接入指南](docs/README.md#integration)，确认目标 MCU、[处理器端口](BitRTOS/Port/README.md)、浮点 ABI、中断优先级位数及 [rtos_config.h](BitRTOS/Core/Inc/rtos_config.h) 中实际启用的功能。
2. 在 [API 索引](docs/api_index.json) 中按完整符号名检索。`header` 指向声明，`implementation` 指向实现，`document` 和 `anchor` 定位调用契约。若实现由 BSP 提供，检查 `provided_by`。
3. 核对参数单位、调用上下文、阻塞条件、返回值和失败时的输出。先阅读[示例](examples/README.md)再组合接口。应用只调用契约允许的入口，不修改 TCB、等待节点或调度器状态。
4. 检查对象、任务栈、消息和缓冲的存储寿命。通过队列传递指针时明确归属、发送失败处理及何时可复用。关闭对象前先停用生产者，等待在途访问结束。
5. 只在允许系统调用的 IRQ 中使用对应 ISR 接口。Cortex-M 核对 NVIC 逻辑优先级与寄存器编码。ESP 按[裸机端口表](BitRTOS/Port/README.md#esp)选择芯片宏和 ABI，外设只从 `rtos_esp_irq_handler` 调用允许的接口，禁止嵌套。可能阻塞的调用须移到临界区外的任务中。
6. 使用目标工程的工具链编译并检查最终链接的向量、端口和内存布局。排障时按[调试指南](docs/README.md#engineering)区分调度状态、IRQ 屏蔽、对象等待和业务进展。

## 从需求到可验证的修改

在仓库根目录运行以下命令。只使用 Python 3.9 及以上版本的标准库。先查实际调用的少数符号，按返回的 `implementation` 和 `examples` 定位代码。

```powershell
python -B tools/bitrtos.py list rtos_queue_
python -B tools/bitrtos.py lookup rtos_queue_send --json
python -B tools/bitrtos.py check examples --strict --json
python -B tools/bitrtos.py verify --strict --json
```

- 改应用时把 `examples` 换成**同一目标**的入口和包装函数所在文件或目录。显式添加 `--irq HAL_TIM_PeriodElapsedCallback` 等非标准回调。用目标编译器的 `-E` 和 `-dM -E` 分别生成活动源码和宏快照，见[应用检查指南](docs/README.md#contract-checks)。
- 根据 `findings[].chain` 找调用方，打开 `document` 核对前提和失败处理。保留背压、释放与错误上报。禁止为消除告警而机械改成零等待、删掉返回值检查或屏蔽断言。
- 核对 `requires`、`effective_when` 和 `parameter_limits`。从 `capacities` 检查实际可用量、所需量和单位。`UNRESOLVED` 单独列出，优先传入带行标记的 `.i`。模块要求容量全部可核实时加 `--require-capacity`。
- 拿到目标 ELF 后，按[资源检查指南](docs/README.md#resource-checks)运行 `python -B tools/bitrtos.py resources build/app.elf --budget app-budget.json --strict --json`。预算来自目标链接脚本，示例以 F446RE 为准。基线和单帧报告可用 `--baseline`、`--stack-usage` 指定。
- 联合执行 `check ... --elf build/app.elf --budget app-budget.json --json` 时先读总状态，再分别看 `findings` 与 `resources.findings`。逐区报告跨度、增长和余量。不得将单帧、未检查或历史水印表述为全路径栈安全证明。
- `REVIEW` 需要给出人工判定依据。`ERROR` 表示检查本身没有完成。缺少 `contract` 的入口要读原文。`verify` 只核对仓库参考版本和随附示例，不覆盖外部应用。
- 交付时分别列出源码检查、交叉编译、最终链接、仿真和真机验证。写清本次实际执行、失败及跳过的步骤。不要借用历史板测结果代替本次证据。

## 定位调用契约

分析业务超时时先读[分段诊断](docs/README.md#diagnostic-window)。给定一个 BD1 窗口后运行 `python -B tools/bitrtos.py diagnose capture.txt --json`。先确认传输校验、时钟状态和覆盖数，再按业务编号和请求号定位异常。仅在业务有明确时限时添加 `--budget-us`。保留事件返回码、源码位置和证据缺口。区间重叠不能证明因果，缺少完成标记也不能单独证明任务崩溃。

生成任务和内存代码前检查全工程宏与索引中的 `requires`。未显式配置时，动态任务跟随通用堆开关。
`RTOS_CONFIG_USE_HEAP=0` 时使用 `rtos_task_create_static` 和调用方存储，固定块池仍可用。
`RTOS_CONFIG_USE_DYNAMIC_TASKS=0` 也可以单独关闭动态创建。详见[存储模式](docs/README.md#heapless)。

[API 参考](docs/api.md)按公共头文件列出符号及调用角色，详细契约分为[内核与端口](docs/api.md#contracts-kernel)、[IPC 与内存](docs/api.md#contracts-ipc-memory)、[服务与 USB](docs/api.md#contracts-services-usb)。例如查 `rtos_queue_send` 时，先在索引中按 `name` 精确匹配，再组合 `document`、`#` 和 `anchor`，打开[发送契约](docs/api.md#api-rtos_queue_send)。核对阻塞时缓冲区由谁保管、何时可复用，以及发送超时后调用者应做什么。

- 公开声明涵盖应用入口、内核协作、异常入口和钩子。先看 `classification`，再核对当前宏分支的 `source_forms`。CherryUSB 只收录与 BitRTOS 对接的部分。
- `SystemCoreClock` 在 BSP 中定义。端口实现链接以兼容入口为例，实际行为以目标工程选中的 `port.c`、编译参数和最终向量为准。
- 区分调用者必须满足的条件与实现实际执行的检查。关闭断言后，非法 IRQ 调用不一定返回错误。若文档和代码不一致，指出相关配置和具体分支，保留失败处理与对象寿命保护。

参数、上下文和数据归属见[开发指南](docs/README.md#读取参数之前先核对约定)，内核不变量见[内部架构](docs/rtos_design.md)。
