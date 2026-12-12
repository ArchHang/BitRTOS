# 使用 BitRTOS 编写应用

1. 先看[接入指南](docs/developer/integration.md)，确认目标 MCU、[处理器端口](BitRTOS/Port/README.md)、浮点 ABI、中断优先级位数及 [rtos_config.h](BitRTOS/Core/Inc/rtos_config.h) 中实际启用的功能。
2. 在 [API 索引](docs/ai/api_index.json) 中按完整符号名检索。`header` 指向声明，`implementation` 指向实现，`document` 和 `anchor` 定位调用契约。若实现由 BSP 提供，检查 `provided_by`。
3. 核对参数单位、调用上下文、阻塞条件、返回值和失败时的输出。先阅读[示例](examples/README.md)再组合接口。应用只调用契约允许的入口，不修改 TCB、等待节点或调度器状态。
4. 检查对象、任务栈、消息和缓冲的存储寿命。通过队列传递指针时明确归属、发送失败处理及何时可复用。关闭对象前先停用生产者，等待在途访问结束。
5. 只在允许调用内核的 IRQ 中使用对应 ISR 接口。核对 NVIC 逻辑优先级与寄存器编码，离开临界区后再调用可能阻塞的接口。
6. 使用目标工程的工具链编译并检查最终链接的向量、端口和内存布局。排障时按[调试指南](docs/ai/debugging.md)区分调度状态、IRQ 屏蔽、对象等待和业务进展。

更多细节见 [AI 使用指南](docs/ai/README.md)、[开发手册](docs/developer/README.md)和[内核设计](docs/rtos_design.md)。
