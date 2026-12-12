# BitRTOS 文档导航

应用开发从[开发手册](developer/README.md)开始。涉及实现细节时，结合源码、[内部架构设计](rtos_design.md)和逐项 API 契约。
历史日志记录当时的修改与有限验证，不应作为当前固件已经复测的证明。

| 阅读目标 | 入口 |
|---|---|
| 开发 BitRTOS 应用、查阅 API 或移植 | [开发手册](developer/README.md) · [网页和手机离线版](website/README.md) |
| 快速了解工程与源码职责 | [工程说明](../README.md)、[内核源码导览](../BitRTOS/README.md) |
| 维护内核和移植层，理解数据结构、不变式与异常时序 | [内部架构设计](rtos_design.md) |
| 让AI检索API、编写与检查调用 | [AGENTS.md](../AGENTS.md)、[AI指南/契约/示例](ai/README.md) |
| 定位运行错误、IRQ 屏蔽、等待问题及异常现场 | [编码与排障](developer/engineering.md) · [HardFault 寄存器参考](hardfault_debug.md) |
| 查看测试覆盖、判据和测量局限 | [测试参考](rtos_testing_report.md)、[性能参考](rtos_performance_report.md) |
| 执行验证或编译示例 | [HIL方法与夹具](../hil/README.md)、[资料/示例静态验证](../hil/ai_docs/README.md) |
| 查发布范围和归档决策 | [BitRTOS 交付报告](logs/2026-12-12.md#bitrtos-release)、[升级步骤](logs/2026-12-12.md#upgrade-guide)、[复核记录](logs/2026-12-12.md#release-replay) |
| 学习编译与其他内核设计 | [编译链接原理](compilation_pipeline.md)、[FreeRTOS分析](freertos_design.md) |
| 了解为何保留单核，以及何时值得重新评估多核 | [多核方案备忘（暂缓，未实现）](logs/2026-12-12.md#multicore-decision) |
| 更新设计插图 | [图片维护说明](images/README.md)、[图源校验/渲染脚本](gen_diagrams.ps1) |

<a id="daily-logs"></a>
## 更新日志

同一天的工作集中在一个`logs/YYYY-MM-DD.md`中，新增工作追加当天文件；长期手册原位
更新，不按每次执行生成叙述报告，不把未实现方案写成已有功能。

| 日期 | 内容 |
|---|---|
| [2026-10-12](logs/2026-10-12.md) | 审计修复、两阶段性能试验、失败与测量方法 |
| [2026-10-13](logs/2026-10-13.md) | 交付汇总、16任务/双IRQ压力与负向对照 |
| [2026-10-25](logs/2026-10-25.md) | BASEPRI共享槽位竞争、出口ISB缺口及回归 |
| [2026-10-26](logs/2026-10-26.md) | 传递继承、对象销毁窗口、递归上限及复杂等待 |
| [2026-10-27](logs/2026-10-27.md) | 源码职责重组、构建迁移与历史验收 |
| [2026-10-28](logs/2026-10-28.md) | AI资料、编译验证、目录清理及[工程交付报告](logs/2026-10-28.md#delivery-report) |
| [2026-10-29](logs/2026-10-29.md) | 设计手册重写、设计细节/API样例扩充及实际ARM编译验证 |
| [2026-11-11](logs/2026-11-11.md) | 异常入口、USB 修复、结构优化、双板边界与交错回归，以及[健壮性加固交付报告](logs/2026-11-11.md#hardening-release) |
| [2026-11-12](logs/2026-11-12.md) | 可选分桶堆、F446 碎片与时延对照、并发回归 |
| [2026-11-13](logs/2026-11-13.md) | 堆边界、业务轨迹、分配器对照、检查点优化与 TIM5 实测，[交付记录](logs/2026-11-13.md#heap-release)、[F446 堆实测证据](../hil/evidence/2026-11-13/README.md)和 [H743 原生库对照](logs/2026-11-13.md#h743-native-newlib) |
| [2026-12-02](logs/2026-12-02.md#developer-audit) | RTOS 源码审查、F446 对照和并发回归、[综合业务长压](logs/2026-12-02.md#production-soak)及[网页版手册](logs/2026-12-02.md#web-handbook) |
| [2026-12-12](logs/2026-12-12.md#bitrtos-release) | [BitRTOS 交付报告](logs/2026-12-12.md#bitrtos-release)、F446 内核加固、串口异常追查、端口拆分、[多核备忘](logs/2026-12-12.md#multicore-decision)、[更名与清理](logs/2026-12-12.md#bitrtos-rename) |

仓库内保留现行夹具、复测工具、[按日期保存的原始证据](../hil/evidence/)和每日日志。
旧的本地构建目录已清理，板卡备份与未入库记录单独保存在本机。历史材料的保留范围见
[早期清理记录](logs/2026-11-11.md#delivery-report)和[更名归档](logs/2026-12-12.md#bitrtos-rename)。
