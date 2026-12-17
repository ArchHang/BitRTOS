# BitRTOS 处理器端口

**简体中文** · [English port selection and setup](../../docs/en/README.md#ports)

根据架构选择 [ESP 单核裸机接入](#esp) 或 [Arm Cortex-M](#arm)。工程只编译一份端口。

启用[诊断窗口](../../docs/README.md#diagnostic-window)时先核对计数源。Cortex-M 只在性能监视器已启用且 DWT 可用时默认读 CYCCNT，Xtensa 默认读 CCOUNT，RV32 默认仅用 Tick。若要测量屏蔽期间的耗时，可显式选 `RTOS_DIAG_CLOCK_BSP` 并由板级提供独立递增的 32 位 [rtos_diag_counter](../../docs/api.md#api-rtos_diag_counter) 和固定频率。先在稳定工作负载和空闲唤醒两种情况下检查 clock_state，再解释阶段耗时。

<a id="arm"></a>
## Arm Cortex-M

适用范围为 Arm GNU GCC、小端、单核、特权线程和内核时钟驱动的 SysTick。
同一颗 MCU 可以按是否启用硬件浮点选择端口。下表的型号用于选型，具体器件的
Flash、SRAM、时钟与外设由工程提供。接入前请核对下方的 BSP 清单。

每个目录的 `port.c` 都包含该目标的启动、异常汇编、任务栈初始化与时钟处理，可直接复制到工程，无需代码生成工具。内核和端口使用同一版本的头文件。

### 按内核和浮点选项选择一个端口

| 处理器 | 入口 | `-mcpu` | 浮点选项 | 选型示例 |
|---|---|---|---|---|
| Cortex-M0 | [ARM_CM0](GCC/ARM_CM0/port.c) | `cortex-m0` | soft | STM32F0 的 M0 型号 |
| Cortex-M0+ | [ARM_CM0PLUS](GCC/ARM_CM0PLUS/port.c) | `cortex-m0plus` | soft | STM32G0、STM32L0 |
| Cortex-M3 | [ARM_CM3](GCC/ARM_CM3/port.c) | `cortex-m3` | soft | [STM32F103](https://www.st.com/en/microcontrollers-microprocessors/stm32f103.html) |
| Cortex-M4 | [ARM_CM4](GCC/ARM_CM4/port.c) | `cortex-m4` | soft | M4 整数固件 |
| Cortex-M4F | [ARM_CM4F](GCC/ARM_CM4F/port.c) | `cortex-m4` | `fpv4-sp-d16` | STM32F446、nRF52840 |
| Cortex-M7 | [ARM_CM7](GCC/ARM_CM7/port.c) | `cortex-m7` | soft | M7 整数固件 |
| Cortex-M7F | [ARM_CM7F](GCC/ARM_CM7F/port.c) | `cortex-m7` | `fpv5-d16` 或 `fpv5-sp-d16` | STM32H743，按实际 FPU 区分单双精度 |
| Cortex-M23 | [ARM_CM23](GCC/ARM_CM23/port.c) | `cortex-m23` | soft | [SAM L10/L11](https://developerhelp.microchip.com/xwiki/bin/view/products/mcu-mpu/32bit-mcu/sam/l10-l11/overview/) 的单一非安全配置 |
| Cortex-M33 | [ARM_CM33](GCC/ARM_CM33/port.c) | `cortex-m33` | soft | M33 整数固件 |
| Cortex-M33F | [ARM_CM33F](GCC/ARM_CM33F/port.c) | `cortex-m33` | `fpv5-sp-d16` | [STM32U575](https://www.st.com/en/microcontrollers-microprocessors/stm32u575-585.html) 的单一非安全配置 |

已有 F446 和 H743 工程可直接保留 [ARM_CM4F_CM7F](GCC/ARM_CM4F_CM7F/port.c)。
该兼容端口也包含完整实现，适合已有工程。新工程优先选表中对应的型号。所有目标需要 `-mthumb`。
上表 soft 表示 `-mfloat-abi=soft`，全工程包括库和中断函数都不能使用浮点指令。
浮点入口按器件选择 `-mfpu=...`，同时用 `-mfloat-abi=hard` 或 `softfp`，
BSP 应在第一条浮点指令前开放 CP10 和 CP11。`softfp` 也会产生硬件浮点指令。
链接的库必须匹配调用约定。编译器可检查 ISA 和硬件浮点开关，无法凭相同的
Armv7E-M 宏区分 M4 和 M7，也无法识别实际焊接的芯片。

## 加入已有工程

1. 从上表打开对应文件，复制到你的 SDK 源码目录，或直接将原文件加入构建。以 STM32F446 硬浮点为例，复制 [ARM_CM4F/port.c](GCC/ARM_CM4F/port.c)，所有编译单元使用 `-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard`。
2. 编译 `BitRTOS/Core/Src`、`BitRTOS/IPC`、`BitRTOS/Memory` 和 `BitRTOS/Services` 下的 C 文件。应用和内核都要能找到 `BitRTOS/Core/Inc`，内核和端口还需 `BitRTOS/Core/Private`。首次集成可统一定义 `RTOS_CONFIG_USE_USB=0`。
3. 按下表配置 BSP 和异常向量。CubeIDE 的 Debug、Release 等每种配置都只编译一个 `port.c`。复制文件后须排除原文件和其他端口，避免符号重复。
4. 更换 MCU、浮点 ABI 或内核版本时，重新选择对应文件，核对编译选项并完整重编。检查链接映射中只有一份端口实现。

## BSP 核对清单

| 项目 | 要求 |
|---|---|
| 编译配置 | 确认 `RTOS_CONFIG_NVIC_PRIO_BITS` 与设备头 `__NVIC_PRIO_BITS` 相同。M0/M0+/M23 默认 2，其他默认 4。三位设备统一加 `-DRTOS_CONFIG_NVIC_PRIO_BITS=3`。 |
| 优先级 | BSP 将 PendSV、SysTick 都设为最低，SVC 设为 0。CMSIS 使用逻辑值，最低为 `(1U << __NVIC_PRIO_BITS) - 1U`。支持分组的内核优先使用全部抢占位。 |
| IRQ 许可 | `RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY` 是左对齐的寄存器值。2、3、4 位的默认阈值分别为 `0x40`、`0x40`、`0x50`，对应逻辑级 1、2、5。允许调用 RTOS 的 IRQ 数值须不小于阈值。阈值的子优先级位必须为零。 |
| 启动栈 | MSP 初始地址对齐 8 字节，保证异常入口满足 AAPCS 对齐，核对适用器件的 STKALIGN。通过特权 Thread、MSP 调用 `rtos_start()`，不持有临界区。 |
| Tick | 更新 `SystemCoreClock`。每 tick 的整数时钟数范围为 2 到 16777216。若共享 HAL 时基，确认一次 SysTick 只推进一次内核，HAL 毫秒增量与实际时间一致。 |
| 时基与内存 | 基线默认 SMALL，M3、M33 默认 CONTROL，Armv7E-M 保留 DEMO。检查堆、所有任务栈、MSP 和链接映射。DWT 不存在、锁定或访问受限时设 `RTOS_CONFIG_PERF_USE_DWT=0`。 |
| 可选保护 | 栈底 MPU 保护仅用于有空闲 Armv7-M MPU 的主线配置且要求独占。Tick 合并默认关闭，开启前实现板级时基补偿并核验低功耗唤醒。 |

将向量表的 PendSV、SysTick 直接映射至 `rtos_port_pend_sv_handler` 和
`rtos_port_sys_tick_handler`。主线核还需将 SVC 映射至 `rtos_port_svc_handler`。
基线核由特权线程直接启动，保留的 SVC 入口用于捕获误调用。若启动文件必须保留原有
Handler 名称，优先使用汇编尾跳，保持 LR 与 MSP。Thumb-1 可用 `ldr r0, =目标符号`
再 `bx r0`，避免窄分支超范围。不要用普通 C 包装器调用 PendSV 或 SVC。

## 实现与边界

- 每份 `port.c` 都负责构造任务帧、校验优先级、配置 SysTick，
  内联临界区仍由 [rtos_port.h](../Core/Inc/rtos_port.h) 提供。调度器经私有接口保存和
  回滚启动屏蔽值。失败时先检查 `rtos_start()` 返回码，再查看 [启动契约](../../docs/api.md#api-rtos_start)。
- [基线实现（M0 示例）](GCC/ARM_CM0/port.c) 使用 PRIMASK，以低寄存器搬运 R8–R11，
  对齐字访问优先级字段。M0、M0+、M23 都不执行 BASEPRI、FAULTMASK 或 FPU 指令。
- [主线实现（M4F 示例）](GCC/ARM_CM4F/port.c) 使用 SVC 启动。仅浮点端口包含
  S16–S31 保存与恢复。M7 早期修订版须结合芯片勘误复核屏蔽切换时序。
- Armv8-M 限于无安全扩展或纯 Non-secure 运行。基本帧返回码为 `0xFFFFFFBC`。
  不支持安全任务、跨安全域线程调用、Secure 工程或每任务 PSPLIM。
  M33 要求启动时 PSPLIM 为零。参见 [Arm 异常模型](https://documentation-service.arm.com/static/64c7832738511951cb7a246e#page=27) 与 [Arm 安全扩展指南](https://documentation-service.arm.com/static/67936b5127eda361ad4e5c0d#page=74)。
- 移植范围不含多核调度、其他指令集、IAR/Keil 专用汇编、启动文件、时钟树、USB 控制器和外设驱动。
  每个新板都应重新核对最终向量和反汇编，再验证任务交接、抢占、挂起中断、浮点现场和错误返回。

<a id="esp"></a>
## ESP 单核裸机接入

| SoC 与主核 | 选择的源文件 | 编译器前缀 | 全工程目标宏 |
|---|---|---|---|
| ESP32-C2、C3，RV32IMC | [ESP_RV32](GCC/ESP_RV32/port.c) | `riscv32-esp-elf-` | `CONFIG_IDF_TARGET_ESP32C2` 或 `CONFIG_IDF_TARGET_ESP32C3` |
| ESP32-C6、H2，RV32IMAC | [ESP_RV32](GCC/ESP_RV32/port.c) | `riscv32-esp-elf-` | `CONFIG_IDF_TARGET_ESP32C6` 或 `CONFIG_IDF_TARGET_ESP32H2` |
| ESP32，Xtensa LX6 | [ESP_XTENSA](GCC/ESP_XTENSA/port.c) | `xtensa-esp32-elf-` | `CONFIG_IDF_TARGET_ESP32` |
| ESP32-S2、S3，Xtensa LX7 | [ESP_XTENSA](GCC/ESP_XTENSA/port.c) | `xtensa-esp32s2-elf-` 或 `xtensa-esp32s3-elf-` | `CONFIG_IDF_TARGET_ESP32S2` 或 `CONFIG_IDF_TARGET_ESP32S3` |

每个架构使用一个完整的 `port.c`。只定义所选芯片的宏，值为 1，其他目标宏保持未定义。可直接用编译选项定义，不依赖 SDK 生成头文件。C2 还需按实际晶振定义 `CONFIG_XTAL_FREQ_26=1` 或 `CONFIG_XTAL_FREQ_40=1`。表中目标只覆盖主核。低功耗核、ESP8266、ESP32-P4、双核调度和 ESP-IDF 默认的 FreeRTOS 启动流程不在范围内。

### 工程清单

1. BSP 提供复位、时钟、存储区、链接脚本、看门狗策略和 `SystemCoreClock` 定义。双核型号只启动一个应用核。复位时保留 SDK 必需的早期异常处理，启动 BitRTOS 前关闭其他内核、无关定时器及未处理的中断。不能从正在运行的 FreeRTOS 任务内调用 `rtos_start()`。
2. 编译 `Core/Src`、`IPC`、`Memory`、`Services` 和一个端口，加入 `Core/Inc`、`Core/Private` 头文件目录。使用 GNU C11。RV32 采用 ILP32 整数 ABI，Xtensa 使用窗口 ABI。所有源文件和库保持一致。
3. 在链接脚本中把 `.text.rtos_esp` 连同向量放入可执行的内部 RAM，保留其输入对齐和 Xtensa 文字池。该规则放在通配的 `.text.*` 之前。用 map 和反汇编确认 `rtos_esp_vectors` 在 RV32 上按 256 B 对齐，在 Xtensa 上按 1024 B 对齐。数据、任务栈和中断栈使用可按字节访问的内部 RAM。若运行中会关闭 Flash Cache，整个可达调用链、只读数据及回调也要驻留内部 RAM，或在此期间停用相关操作。
4. 初始化 `.data`、清零 `.bss`，提供 16 B 对齐的启动栈。RV32 在 M 模式建立 `gp`、`tp`，使用非松弛的 `gp` 初始化。Xtensa 先建立正常窗口环境及启动期窗口向量，在任何浮点指令前开放 CP0。任务初始线程指针沿用创建者的值。应用不能依赖按任务自动分配的 TLS 或 C 库重入状态。
5. 使用 `rtos_init()` 创建内核服务，检查 IPC 和任务创建结果，最后调用 `rtos_start()`。启动成功后端口接管向量和时基。应用不要再连接 Cortex-M 的 SysTick、PendSV 或 SVC。若启动返回，记录错误码并停在安全状态。

以 C3 和 S3 为例，以下选项分别用于对应架构。芯片名宏和架构选项必须传给每个编译单元。

```text
riscv32-esp-elf-gcc -march=rv32imc_zicsr_zifencei -mabi=ilp32 -DCONFIG_IDF_TARGET_ESP32C3=1
xtensa-esp32s3-elf-gcc -mlongcalls -mtext-section-literals -DCONFIG_IDF_TARGET_ESP32S3=1
```

C6 与 H2 使用 `-march=rv32imac_zicsr_zifencei`。RV32 不保存 F、D 或向量扩展。ESP32 和 S3 保存标量浮点寄存器、浮点控制与状态，S2 使用无 FPU 布局。S3 的 PIE 向量扩展及额外协处理器状态不随任务切换，应用和库须避免使用。

### 时基、中断与栈

| 资源 | RV32 | Xtensa |
|---|---|---|
| 入口 | `mtvec` 向量模式，32 个槽，保留端口的 M 态 ECALL | `VECBASE`、窗口向量、`EXCSAVE1` 和端口的 SYSCALL |
| 默认 Tick | SYSTIMER UNIT0 / TARGET0，CPU 线 5，电平，优先级 1，阈值 1 | CCOUNT / CCOMPARE0，一级 CPU 线 6 |
| 基准频率 | 16 MHz，C2 使用 26 MHz 晶振时为 10.4 MHz | 启动时的 `SystemCoreClock`，运行中须固定 |
| 单次异常帧预算 | 128 B | 448 B，含 ABI 预留区 |
| 任务创建下限 | 128 个 32 位字 | 256 个 32 位字 |

默认 Tick 为 1 kHz。频率必须整除时基，每拍至少 1024 个时基计数。Xtensa 每拍最多 `INT32_MAX` 个周期。长时间屏蔽会合并节拍，端口不补算漏掉的全部周期。BSP 不得让其他设备占用时基、复写向量或擅自改变屏蔽状态。RV32 自定义板级时基可改用 `RTOS_ESP_BSP_TICK_IRQ=n` 代替内置目标宏，取本核 1 至 31 号中断。BSP 同时实现以下两个函数，保证初始化失败时不留下已启用的中断。

```c
rtos_status_t rtos_esp_tick_init(uint32_t rate_hz);
void rtos_esp_tick_ack(void);
```

外设路由由 BSP 配置。覆盖 [`rtos_esp_irq_handler(uint32_t line)`](../../docs/api.md#api-rtos_esp_irq_handler)，按本核中断号确认中断源。仅调用允许在 ISR 中使用的接口并传入零等待。Xtensa 只允许一级中断，禁止开放嵌套。不可屏蔽中断、调试异常和未接管的高等级向量不提供业务处理能力。调试同步异常时读取端口内的 `s_fault_pc` 和 `s_fault_cause`。未知 IRQ 的默认钩子记录中断号并停机。

ESP 默认使用 CONTROL 配置，支持静态任务和可选堆。禁用 BASEPRI、DWT、MPU 栈保护、Tickless Idle 与现有 USB 适配。每核独立中断栈由 `RTOS_CONFIG_ESP_ISR_STACK_WORDS` 指定，默认 512 字，至少 256 字且为 4 的倍数。栈顶向下对齐到 16 B。分别按任务最深调用链加异常帧，以及分派器加最深回调来预算两类栈。任务水位不统计中断栈。
