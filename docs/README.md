# BitRTOS 文档

[开发手册](developer/README.md)介绍如何接入和使用各模块。[架构设计](rtos_design.md)解释内核的状态、数据结构和算法。

在手机或电脑上离线阅读，可下载[单文件 HTML 手册](BitRTOS-developer-handbook.html)并用浏览器打开。

## 从这里开始

| 想完成的工作 | 阅读入口 |
|---|---|
| 接入 MCU、选择端口、建立第一个任务 | [平台集成](developer/integration.md) · [端口选型](../BitRTOS/Port/README.md) |
| 把采样中断接到任务流水线 | [采样实战](developer/workflow.md) · [示例源码](../examples/README.md) |
| 了解调度、通知、定时器和看门狗 | [内核与服务](developer/kernel.md) |
| 选择通信对象或内存分配方式 | [IPC 与内存](developer/ipc-memory.md) |
| 添加 USB 设备功能 | [设备集成](developer/usb.md) |
| 排查启动、等待、中断和异常 | [编码与排障](developer/engineering.md) · [按症状定位](ai/debugging.md) |
| 阅读内核实现 | [源码导览](../BitRTOS/README.md) · [架构设计](rtos_design.md) |

## 查接口

在 [API 参考](developer/api-reference.md) 中按头文件查找符号，或按模块直接阅读调用契约。

- [初始化、任务、调度和移植](ai/contracts_kernel.md)
- [IPC、堆与内存池](ai/contracts_ipc_memory.md)
- [定时器、性能、看门狗和 USB](ai/contracts_services_usb.md)

代码助手可从 [AI 使用指南](ai/README.md)和 [api_index.json](ai/api_index.json) 定位声明、实现与调用限制。
