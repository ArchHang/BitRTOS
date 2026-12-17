/**
 * @file    rtos_config.h
 * @brief   RTOS 配置参数定义
 *
 * @details 本文件集中定义 RTOS 内核的编译期可配置参数。用户可根据目标芯片
 *          的实际资源(Flash/RAM 大小、任务规模、Tick 频率等)在此处裁剪内核。
 *          所有数值均为编译期常量，不占用运行时 RAM。
 *
 *          本 RTOS 仅提供内核与移植层源码，不捆绑启动文件/链接脚本/Makefile/
 *          时钟配置。这些属于目标 SDK(如 STM32CubeMX 生成的工程)的职责。
 *          SDK 工程应加入 Core、Port、IPC、Memory、Services 及所选外设适配。
 *
 *          从 Port/GCC 选择一个匹配目标和浮点 ABI 的 port.c。
 *          硬件能力从编译选项推导，所有编译单元须使用相同的选项和配置。
 *
 *          配置原则:
 *            - 任务优先级数与栈大小直接影响 RAM 占用，需按实际任务数评估。
 *            - Tick 频率越高，调度精度越高但 CPU 开销越大。常用 1kHz。
 *            - 关闭未使用的功能模块可在资源紧张时节省 Flash。
 */
#ifndef RTOS_CONFIG_H_
#define RTOS_CONFIG_H_

#include <stdint.h>

/* ESP 单核端口按编译器架构选择，具体芯片由 port.c 校验。 */
#if defined(__riscv) || defined(__XTENSA__)
#define RTOS_PORT_ESP 1
#if defined(__riscv) && ((__riscv_xlen != 32) || defined(__riscv_32e) || \
    defined(__riscv_flen) || defined(__riscv_vector) || !defined(__riscv_float_abi_soft))
#error "BitRTOS ESP requires RV32 integer registers and the ILP32 soft-float ABI"
#endif
#if defined(__XTENSA__) && !defined(__XTENSA_WINDOWED_ABI__)
#error "BitRTOS ESP requires the Xtensa windowed ABI"
#endif
#else
#define RTOS_PORT_ESP 0
#endif

/* 内联临界区也需了解架构。全工程必须使用同一组编译选项。 */
#if defined(__ARM_ARCH_6M__) || defined(__ARM_ARCH_8M_BASE__)
#define RTOS_PORT_BASELINE 1
#else
#define RTOS_PORT_BASELINE 0
#endif
#if defined(__ARM_ARCH_8M_BASE__) || defined(__ARM_ARCH_8M_MAIN__)
#define RTOS_PORT_ARMV8M 1
#else
#define RTOS_PORT_ARMV8M 0
#endif

#if RTOS_PORT_ARMV8M && defined(__ARM_FEATURE_CMSE) && ((__ARM_FEATURE_CMSE & 2) != 0)
#error "Select a single Non-secure image, Secure context switching is not supported"
#endif

/* 保留演示工程默认值。配置影响结构布局，全工程必须使用同一套宏并完整重编。 */
#define RTOS_PROFILE_DEMO 0
#define RTOS_PROFILE_SMALL 1
#define RTOS_PROFILE_CONTROL 2
#define RTOS_PROFILE_CDC 3
#define RTOS_PROFILE_TRACE 4
#ifndef RTOS_CONFIG_PROFILE
#if RTOS_PORT_BASELINE
#define RTOS_CONFIG_PROFILE RTOS_PROFILE_SMALL
#elif defined(__ARM_ARCH_7M__) || RTOS_PORT_ARMV8M || RTOS_PORT_ESP
#define RTOS_CONFIG_PROFILE RTOS_PROFILE_CONTROL
#else
#define RTOS_CONFIG_PROFILE RTOS_PROFILE_DEMO
#endif
#endif
#if (RTOS_CONFIG_PROFILE < RTOS_PROFILE_DEMO) || (RTOS_CONFIG_PROFILE > RTOS_PROFILE_TRACE)
#error "Invalid RTOS_CONFIG_PROFILE"
#endif

/** @brief 仅在板级时基满足移植层契约时启用空闲 Tick 合并。 */
#ifndef RTOS_CONFIG_TICKLESS_IDLE
#define RTOS_CONFIG_TICKLESS_IDLE (0)
#endif

/** @brief 独占 Cortex-M MPU，保护运行任务栈底。与已有 MPU 配置互斥。 */
#ifndef RTOS_CONFIG_MPU_STACK_GUARD
#define RTOS_CONFIG_MPU_STACK_GUARD (0)
#endif
#if RTOS_CONFIG_MPU_STACK_GUARD && (RTOS_PORT_BASELINE || RTOS_PORT_ARMV8M)
#error "Stack guard requires an Armv7-M MPU with RASR"
#endif

/* ============================== 调度器配置 ============================== */

/** @brief 内核 Tick 频率(Hz)。可通过构建参数覆盖，所有编译单元须一致。 */
#ifndef RTOS_CONFIG_TICK_RATE_HZ
#define RTOS_CONFIG_TICK_RATE_HZ (1000U)
#endif
#if (RTOS_CONFIG_TICK_RATE_HZ < 1) || (RTOS_CONFIG_TICK_RATE_HZ > UINT32_MAX)
#error "RTOS_CONFIG_TICK_RATE_HZ must be a positive uint32_t frequency"
#endif

/** @brief 支持的最大任务优先级数(0 ~ N-1)。数值越大 RAM 中就绪表越大。 */
#ifndef RTOS_CONFIG_MAX_PRIORITIES
#define RTOS_CONFIG_MAX_PRIORITIES (32U)
#endif
#if (RTOS_CONFIG_MAX_PRIORITIES < 1) || (RTOS_CONFIG_MAX_PRIORITIES > 32)
#error "Ready bitmap supports 1..32 priorities"
#endif

/** @brief 抢占模式下，是否在 Tick 中轮转同优先级任务。1=启用，0=禁用。 */
#ifndef RTOS_CONFIG_USE_TIME_SLICING
#define RTOS_CONFIG_USE_TIME_SLICING (1)
#endif

/** @brief 1 启用抢占，0 由应用任务主动让出或阻塞。空闲任务始终可被替换。 */
#ifndef RTOS_CONFIG_USE_PREEMPTION
#define RTOS_CONFIG_USE_PREEMPTION (1)
#endif

/* ============================== 任务配置 ============================== */

/** @brief 建议任务栈字数，每字 4 B。ESP 同时将此值作为任务创建下限。 */
#if defined(__XTENSA__)
#define RTOS_CONFIG_MINIMAL_STACK_SIZE (256U)
#else
#define RTOS_CONFIG_MINIMAL_STACK_SIZE (128U)
#endif

/** @brief 空闲任务栈大小(单位: 字)。 */
#if RTOS_PORT_ESP
#define RTOS_CONFIG_IDLE_TASK_STACK_SIZE (384U)
#else
#define RTOS_CONFIG_IDLE_TASK_STACK_SIZE (128U)
#endif

/** @brief 系统空闲时调用的钩子函数开关。1=启用 rtos_idle_hook()。 */
#define RTOS_CONFIG_USE_IDLE_HOOK (1)

/** @brief 任务删除时的清理钩子开关。1=启用 rtos_task_delete_hook()。 */
#define RTOS_CONFIG_USE_DELETE_HOOK (0)

/** @brief 任务名最大长度(含结束符)。 */
#define RTOS_CONFIG_MAX_TASK_NAME_LEN (16U)

/* ============================== 内存配置 ============================== */

/** @brief 兼容旧配置。静态和动态创建可并用，由创建 API 决定。 */
#define RTOS_CONFIG_USE_STATIC_ALLOCATION (1)

/** @brief 性能登记表的容量基数，并非任务创建上限。 */
#ifndef RTOS_CONFIG_MAX_TASKS
#define RTOS_CONFIG_MAX_TASKS (16U)
#endif

/** @brief 启用 BitRTOS 通用堆。关闭时不保留堆缓冲，固定块池仍可独立使用。 */
#ifndef RTOS_CONFIG_USE_HEAP
#define RTOS_CONFIG_USE_HEAP (1)
#endif
#if (RTOS_CONFIG_USE_HEAP != 0) && (RTOS_CONFIG_USE_HEAP != 1)
#error "RTOS_CONFIG_USE_HEAP must be 0 or 1"
#endif

/** @brief 允许动态创建任务。可单独关闭，仅为应用保留通用堆。 */
#ifndef RTOS_CONFIG_USE_DYNAMIC_TASKS
#define RTOS_CONFIG_USE_DYNAMIC_TASKS RTOS_CONFIG_USE_HEAP
#endif
#if (RTOS_CONFIG_USE_DYNAMIC_TASKS != 0) && (RTOS_CONFIG_USE_DYNAMIC_TASKS != 1)
#error "RTOS_CONFIG_USE_DYNAMIC_TASKS must be 0 or 1"
#endif
#if RTOS_CONFIG_USE_DYNAMIC_TASKS && !RTOS_CONFIG_USE_HEAP
#error "Dynamic tasks require RTOS_CONFIG_USE_HEAP=1"
#endif

/** @brief 通用堆静态缓冲区大小，单位为字节。无堆模式不接受非零预留。 */
#ifndef RTOS_CONFIG_HEAP_SIZE
#if RTOS_CONFIG_USE_HEAP
#define RTOS_CONFIG_HEAP_SIZE ((RTOS_CONFIG_PROFILE == RTOS_PROFILE_SMALL ? 2U : 32U) * 1024U)
#else
#define RTOS_CONFIG_HEAP_SIZE (0U)
#endif
#endif
#if !RTOS_CONFIG_USE_HEAP
#if RTOS_CONFIG_HEAP_SIZE != 0
#error "Remove RTOS_CONFIG_HEAP_SIZE or set it to zero when the heap is disabled"
#endif
#endif

/** @brief 活跃任务哈希表桶数。必须为 2 的幂，缩小会增加碰撞，不限制任务数。 */
#ifndef RTOS_CONFIG_TASK_REGISTRY_BUCKETS
#define RTOS_CONFIG_TASK_REGISTRY_BUCKETS (16U)
#endif
#if (RTOS_CONFIG_TASK_REGISTRY_BUCKETS < 1) || \
    ((RTOS_CONFIG_TASK_REGISTRY_BUCKETS & (RTOS_CONFIG_TASK_REGISTRY_BUCKETS - 1U)) != 0)
#error "RTOS_CONFIG_TASK_REGISTRY_BUCKETS must be a positive power of two"
#endif

/* ============================== 通信机制配置 ============================== */

/** @brief 维护信号量等待优先级观测位图。唤醒始终取有序链首，不依赖此位图。 */
#ifndef RTOS_CONFIG_SEM_WAIT_BITMAP
#define RTOS_CONFIG_SEM_WAIT_BITMAP (1)
#endif
#if (RTOS_CONFIG_SEM_WAIT_BITMAP != 0) && (RTOS_CONFIG_SEM_WAIT_BITMAP != 1)
#error "RTOS_CONFIG_SEM_WAIT_BITMAP must be 0 or 1"
#endif

/** @brief 兼容旧配置。用户提供信号量存储，内核不据此限额。 */
#define RTOS_CONFIG_MAX_SEMAPHORES (8U)

/** @brief 最大互斥锁数量(静态分配时)。 */
#define RTOS_CONFIG_MAX_MUTEXES (8U)

/** @brief 兼容旧配置。队列数量由用户存储决定。 */
#define RTOS_CONFIG_MAX_QUEUES (8U)

/** @brief 兼容旧配置。事件组数量由用户存储决定。 */
#define RTOS_CONFIG_MAX_EVENT_GROUPS (8U)

/** @brief 是否启用软件定时器。1=启用。 */
#ifndef RTOS_CONFIG_USE_TIMERS
#define RTOS_CONFIG_USE_TIMERS (RTOS_CONFIG_PROFILE != RTOS_PROFILE_SMALL)
#endif
#if RTOS_CONFIG_USE_TIMERS && (RTOS_CONFIG_MAX_PRIORITIES < 2)
#error "Timer and idle priorities require at least two levels"
#endif

/** @brief 服务命令队列容量，单位为条。缩小前须核对突发命令和屏障的返回值。 */
#ifndef RTOS_CONFIG_TIMER_QUEUE_LENGTH
#define RTOS_CONFIG_TIMER_QUEUE_LENGTH (16U)
#endif
#if RTOS_CONFIG_TIMER_QUEUE_LENGTH < 1
#error "RTOS_CONFIG_TIMER_QUEUE_LENGTH must be positive"
#endif

/** @brief 软件定时器任务栈大小(字)。 */
#if RTOS_PORT_ESP
#define RTOS_CONFIG_TIMER_TASK_STACK_SIZE (512U)
#else
#define RTOS_CONFIG_TIMER_TASK_STACK_SIZE (256U)
#endif

/** @brief 软件定时器任务优先级(建议较高)。 */
#define RTOS_CONFIG_TIMER_TASK_PRIORITY ((RTOS_CONFIG_MAX_PRIORITIES - 2U))

/* ============================== 调试与统计 ============================== */

/** @brief 是否启用 CPU 利用率统计(基于空闲任务运行计数)。 */
#define RTOS_CONFIG_GENERATE_RUN_TIME_STATS (1)

/** @brief 是否启用栈溢出检测。0=关闭, 1=方法1(快速), 2=方法2(更全面)。 */
#define RTOS_CONFIG_CHECK_FOR_STACK_OVERFLOW (2)

/** @brief 是否启用断言。调试阶段建议启用，发布时关闭以节省开销。 */
#ifndef RTOS_CONFIG_ASSERT_ENABLED
#define RTOS_CONFIG_ASSERT_ENABLED (1)
#endif

/** @brief 断言失败处理宏。可重定向到自定义处理器。 */
#if RTOS_CONFIG_ASSERT_ENABLED
#define RTOS_ASSERT(cond)                                                                          \
    do {                                                                                           \
        if (!(cond))                                                                               \
            rtos_assert_fail(#cond, __FILE__, __LINE__);                                           \
    } while (0)
#else
#define RTOS_ASSERT(cond) ((void)0)
#endif

/* ============================== 性能监视器 ============================== */

/** @brief 是否启用性能监视器(1=启用, 0=关闭)。
 *         启用后提供 CPU 使用率/任务运行时间/切换频率/调度延迟等指标的实时查询。
 *         关闭时所有性能 API 编译为空, 零开销。 */
#ifndef RTOS_CONFIG_USE_PERF_MONITOR
#define RTOS_CONFIG_USE_PERF_MONITOR (RTOS_CONFIG_PROFILE != RTOS_PROFILE_SMALL)
#endif

/** @brief 仅在确认 CYCCNT 存在且允许访问时启用。关闭后以 Tick 计时。 */
#ifndef RTOS_CONFIG_PERF_USE_DWT
#if RTOS_PORT_BASELINE || RTOS_PORT_ARMV8M || RTOS_PORT_ESP || defined(__ARM_ARCH_7M__)
#define RTOS_CONFIG_PERF_USE_DWT (0)
#else
#define RTOS_CONFIG_PERF_USE_DWT (1)
#endif
#endif
#if RTOS_PORT_BASELINE && RTOS_CONFIG_PERF_USE_DWT
#error "Baseline ports require Tick timing instead of DWT CYCCNT"
#endif

/* 生产诊断独立裁剪，所有预设默认关闭。修改配置后全工程重编。 */
#ifndef RTOS_CONFIG_USE_DIAG
#define RTOS_CONFIG_USE_DIAG 0
#endif

#define RTOS_DIAG_CLOCK_TICK 0
#define RTOS_DIAG_CLOCK_DWT 1
#define RTOS_DIAG_CLOCK_CCOUNT 2
#define RTOS_DIAG_CLOCK_BSP 3

#ifndef RTOS_CONFIG_DIAG_CLOCK
#if RTOS_CONFIG_USE_PERF_MONITOR && RTOS_CONFIG_PERF_USE_DWT
#define RTOS_CONFIG_DIAG_CLOCK RTOS_DIAG_CLOCK_DWT
#elif defined(__XTENSA__)
#define RTOS_CONFIG_DIAG_CLOCK RTOS_DIAG_CLOCK_CCOUNT
#else
#define RTOS_CONFIG_DIAG_CLOCK RTOS_DIAG_CLOCK_TICK
#endif
#endif

#ifndef RTOS_CONFIG_DIAG_CAPACITY
#define RTOS_CONFIG_DIAG_CAPACITY 16U
#endif

#if RTOS_CONFIG_USE_DIAG != 0 && RTOS_CONFIG_USE_DIAG != 1
#error "RTOS_CONFIG_USE_DIAG must be 0 or 1"
#endif
#if RTOS_CONFIG_USE_DIAG
#if RTOS_CONFIG_DIAG_CAPACITY < 1 || RTOS_CONFIG_DIAG_CAPACITY > 256
#error "Diagnostic capacity must be 1..256 records"
#endif
#if RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_DWT
#if !RTOS_CONFIG_USE_PERF_MONITOR || !RTOS_CONFIG_PERF_USE_DWT
#error "DWT diagnostics require an initialized performance counter"
#endif
#elif RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_CCOUNT
#if !defined(__XTENSA__)
#error "CCOUNT is specific to Xtensa"
#endif
#elif RTOS_CONFIG_DIAG_CLOCK == RTOS_DIAG_CLOCK_BSP
#if !defined(RTOS_CONFIG_DIAG_HZ) || RTOS_CONFIG_DIAG_HZ < 1 || RTOS_CONFIG_DIAG_HZ > UINT32_MAX
#error "BSP diagnostics require RTOS_CONFIG_DIAG_HZ and rtos_diag_counter()"
#endif
#elif RTOS_CONFIG_DIAG_CLOCK != RTOS_DIAG_CLOCK_TICK
#error "Unknown diagnostic counter"
#endif
#endif

/** @brief 性能监视器任务注册表容量(>= RTOS_CONFIG_MAX_TASKS)。
 *         用于支持遍历所有任务统计。 */
#define RTOS_CONFIG_PERF_TASK_REGISTRY_SIZE (RTOS_CONFIG_MAX_TASKS + 2U)

/** @brief 性能监视器内存池注册表容量(用户注册的自定义内存池数上限)。 */
#define RTOS_CONFIG_PERF_POOL_REGISTRY_SIZE (8U)

/** @brief 是否在任务创建时填充栈为固定模式以支持栈高水位检测。
 *         1=填充 0xA5A5A5A5, 可测量历史最大栈使用量;
 *         0=不填充(仅测量当前栈指针位置, 开销更小)。 */
#define RTOS_CONFIG_PERF_STACK_WATERMARK (1)

/** @brief [perf P-3] 上下文切换热路径统计开关。
 *         1 = 全量统计(任务运行周期/CPU 占比/切换频率/调度延迟分布):
 *             每次切换额外付出 ~25 周期(DWT 读 + prev 累计 + 3 项延迟 RMW),
 *             每次切换请求 +4 周期(pend 时刻记录)。
 *         0 = 零开销: 切换路径无任何统计指令, rtos_perf_get_system 的
 *             cpu_usage/调度延迟、get_task 的 run_time_us 返回 0;
 *             uptime/任务数/内存/栈水位等非热路径统计不受影响。
 *         默认 0(性能优先)。 */
#ifndef RTOS_CONFIG_PERF_HOTPATH_STATS
#define RTOS_CONFIG_PERF_HOTPATH_STATS (RTOS_CONFIG_PROFILE == RTOS_PROFILE_TRACE)
#endif

/** @brief [guard G-3] ISR-API 优先级违约断言。
 *         优先级数值 < MAX_SYSCALL(0x50, 即 NVIC 优先级 0-4)的中断调用
 *         内核 API 时, BASEPRI 屏蔽失效, 内核数据结构会被静默破坏
 *         (随机 HardFault, 无从排查)。FreeRTOS 以 vPortValidateInterruptPriority
 *         在每次 FromISR 调用时捕获。本断言仅在 RTOS_CONFIG_ASSERT_ENABLED
 *         时生效(发布版零开销), 在允许 ISR 调用的 API 入口检查。 */
#if RTOS_CONFIG_ASSERT_ENABLED
#if RTOS_PORT_ESP
/* ESP 只在不可嵌套的端口分派器内执行 IRQ 回调。 */
#define RTOS_ASSERT_ISR_STATE_OK(in_isr) \
    RTOS_ASSERT(((in_isr) == RTOS_FALSE) || (rtos_port_get_interrupt_mask() != 0U))
#else
/** @brief 使用入口处已读取的 ISR 状态，保留完整的系统调用优先级检查。
 *  @param in_isr 当前执行上下文是否为 ISR；调用者必须传入已求值的状态。
 */
#define RTOS_ASSERT_ISR_STATE_OK(in_isr)                                                  \
    RTOS_ASSERT(((in_isr) == RTOS_FALSE) ||                                              \
                (rtos_port_isr_priority() >= RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY))
#endif
#define RTOS_ASSERT_ISR_OK() RTOS_ASSERT_ISR_STATE_OK(RTOS_PORT_IN_ISR())
#else
#define RTOS_ASSERT_ISR_STATE_OK(in_isr) ((void)0)
#define RTOS_ASSERT_ISR_OK() ((void)0)
#endif

/* ============================== USB 子系统 ============================== */

/** @brief 是否启用 USB 子系统(1=启用, 0=关闭)。
 *         启用后提供 USB OSAL 适配层, 可对接 CherryUSB 等外部 USB 协议栈。
 *         关闭时所有 USB API 编译为空, 零代码零 RAM, 不影响其他模块。 */
#ifndef RTOS_CONFIG_USE_USB
#define RTOS_CONFIG_USE_USB ((RTOS_CONFIG_PROFILE == 0) || (RTOS_CONFIG_PROFILE >= 3))
#endif

/** @brief USB 设备模式适配(1=允许创建设备栈线程/对象, 0=禁用)。 */
#define RTOS_CONFIG_USB_DEVICE_MODE (1)
/** @brief USB 主机模式适配(1=允许创建主机栈线程/对象, 0=禁用)。 */
#define RTOS_CONFIG_USB_HOST_MODE (0)

/** @brief USB OSAL 信号量对象池容量。 */
#define RTOS_CONFIG_USB_OSAL_SEM_COUNT (8U)
/** @brief USB OSAL 互斥锁对象池容量。 */
#define RTOS_CONFIG_USB_OSAL_MUTEX_COUNT (8U)
/** @brief USB OSAL 消息队列对象池容量。 */
#define RTOS_CONFIG_USB_OSAL_MQ_COUNT (4U)
/** @brief USB OSAL 线程对象池容量(每个对象含内嵌栈, 勿设过大以免浪费 RAM)。 */
#define RTOS_CONFIG_USB_OSAL_THREAD_COUNT (4U)
/** @brief USB OSAL 定时器对象池容量。 */
#define RTOS_CONFIG_USB_OSAL_TIMER_COUNT (8U)

/** @brief USB 线程内嵌栈大小(字, 4 字节/字)。建议 >= 512 (2KB)。
 *         CherryUSB hub/class 线程通常需 1~2KB 栈。 */
#ifndef RTOS_CONFIG_USB_THREAD_STACK_SIZE
#define RTOS_CONFIG_USB_THREAD_STACK_SIZE (512U)
#endif

/** @brief USB 线程默认优先级(建议中等, 低于实时控制任务)。
 *         0=最高。设为 MAX_PRIORITIES/2 为中等。 */
#define RTOS_CONFIG_USB_THREAD_PRIORITY (RTOS_CONFIG_MAX_PRIORITIES / 2U)

/** @brief USB 消息队列默认深度(条数)。CherryUSB mq 传递 uintptr_t 事件。 */
#define RTOS_CONFIG_USB_MQ_DEPTH (16U)

/** @brief USB ISR 注册表容量(支持的中断号映射数, 通常 = USB 控制器数)。 */
#define RTOS_CONFIG_USB_ISR_TABLE_SIZE (2U)

/** @brief 是否启用 MSC 大容量存储(与 CDC 组成复合设备, 1=启用, 0=仅 CDC)。
 *         启用后单个 USB 设备同时枚举出虚拟串口 + U盘(复合设备)。 */
#ifndef RTOS_CONFIG_USB_USE_MSC
#define RTOS_CONFIG_USB_USE_MSC (RTOS_CONFIG_PROFILE != RTOS_PROFILE_CDC)
#endif

/** @brief 是否启用 HID 人机接口设备(自定义厂商定义报告, 64B IN/OUT)。
 *         与 CDC/MSC 组成复合设备: 虚拟串口 + U盘 + HID 设备三合一。
 *         注意: CDC+MSC+HID 共需 4 个 IN 端点 FIFO, 已通过 DWC2 自定义
 *         FIFO 划分适配 F446 OTG_FS(320 字 FIFO, 端点号 <= 5)。 */
#ifndef RTOS_CONFIG_USB_USE_HID
#define RTOS_CONFIG_USB_USE_HID (RTOS_CONFIG_PROFILE != RTOS_PROFILE_CDC)
#endif

/** @brief MSC RAM 盘大小(字节, 必须是 512 的整数倍)。
 *         上电后主机可将其格式化为 FAT 等文件系统(断电丢数据)。 */
#define RTOS_CONFIG_USB_MSC_RAM_DISK_SIZE (32U * 1024U)

/** @brief MSC 是否只读(1=主机侧只读, 写请求返回失败; 0=可读写)。 */
#define RTOS_CONFIG_USB_MSC_READONLY (0)

/** @brief USB 堆总大小(字节), 用于 rtos_usb_malloc / usb_osal_malloc。
 *         分配 URB / 描述符缓冲 / class 结构等大小不一的对象。
 *         内部采用双档固定块池实现: 小块(<=64B)与大块(<=512B), O(1) 无碎片。 */
#define RTOS_CONFIG_USB_HEAP_SIZE (8U * 1024U)

/* ============================== 对齐与临界区 ============================== */

/** @brief 任务栈顶按 ABI 对齐。栈容量按 32 位字计。 */
#if RTOS_PORT_ESP
#define RTOS_CONFIG_STACK_ALIGNMENT (16U)
#ifndef RTOS_CONFIG_ESP_ISR_STACK_WORDS
#define RTOS_CONFIG_ESP_ISR_STACK_WORDS (512U)
#endif
#if (RTOS_CONFIG_ESP_ISR_STACK_WORDS < 256U) || (RTOS_CONFIG_ESP_ISR_STACK_WORDS % 4U)
#error "ESP interrupt stack needs at least 256 words and 16-byte alignment"
#endif
#else
#define RTOS_CONFIG_STACK_ALIGNMENT (8U)
#endif

/** @brief M0、M0+、M23 只允许 0，使用 PRIMASK。主线端口默认使用 BASEPRI。 */
#ifndef RTOS_CONFIG_USE_BASEPRI
#define RTOS_CONFIG_USE_BASEPRI (!RTOS_PORT_BASELINE && !RTOS_PORT_ESP)
#endif
#if RTOS_PORT_BASELINE && RTOS_CONFIG_USE_BASEPRI
#error "Baseline ports have no BASEPRI"
#endif

#if RTOS_PORT_ESP
#if RTOS_CONFIG_USE_BASEPRI || RTOS_CONFIG_MPU_STACK_GUARD || RTOS_CONFIG_PERF_USE_DWT || \
    RTOS_CONFIG_TICKLESS_IDLE || RTOS_CONFIG_USE_USB
#error "ESP single-core ports require BASEPRI, MPU guard, DWT, tickless and USB disabled"
#endif
#else
/** @brief 全工程设为目标设备的 __NVIC_PRIO_BITS，避免依赖器件头包含顺序。 */
#ifndef RTOS_CONFIG_NVIC_PRIO_BITS
#if RTOS_PORT_BASELINE
#define RTOS_CONFIG_NVIC_PRIO_BITS (2U)
#else
#define RTOS_CONFIG_NVIC_PRIO_BITS (4U)
#endif
#endif
#if (RTOS_CONFIG_NVIC_PRIO_BITS < 2) || (RTOS_CONFIG_NVIC_PRIO_BITS > 8)
#error "Invalid NVIC priority width"
#endif

/** @brief 已左对齐的系统调用阈值。PRIMASK 端口同样保留 ISR 入口契约。 */
#ifndef RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY
#if RTOS_CONFIG_NVIC_PRIO_BITS < 4
#define RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY (0x40U)
#else
#define RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY (0x50U)
#endif
#endif
#if (RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY == 0) || \
    (RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY > 255) || \
    ((RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY & \
      ((1U << (8U - RTOS_CONFIG_NVIC_PRIO_BITS)) - 1U)) != 0)
#error "Set a nonzero system call priority aligned to the implemented NVIC bits"
#endif
#endif /* !RTOS_PORT_ESP */
#if RTOS_CONFIG_PERF_HOTPATH_STATS && !RTOS_CONFIG_USE_PERF_MONITOR
#error "Hot-path statistics require the performance monitor"
#endif
#if RTOS_CONFIG_USE_USB && (RTOS_CONFIG_USB_THREAD_STACK_SIZE < RTOS_CONFIG_MINIMAL_STACK_SIZE)
#error "USB thread stack too small"
#endif

#endif /* RTOS_CONFIG_H_ */
