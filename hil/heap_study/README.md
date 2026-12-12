# F446 堆业务轨迹和 TIM5 对照

在 PowerShell 7 中从工程根目录执行。构建脚本复用 `hil/build_fw.ps1` 的 GNU Tools for STM32 11.3 和 Make 默认路径。若 CubeIDE 安装在其他位置，传入 `-ToolchainDirectory`（含 `arm-none-eabi-gcc.exe` 的目录）和 `-MakeExecutable`（`make.exe` 的完整路径）。每个 `-Tag` 建立独立构建目录，重复执行时使用新标签。

```powershell
pwsh -NoProfile -File hil/heap_study/build.ps1 -Backend current -Phase industry -Tag current_industry
pwsh -NoProfile -File hil/heap_study/build.ps1 -Backend zephyr -Phase irq -Tag zephyr_irq
pwsh -NoProfile -File hil/heap_study/build.ps1 -Backend current -Phase irq_direct -Tag current_irq_direct
pwsh -NoProfile -File hil/heap_study/build.ps1 -Backend zephyr -Phase periodic -Tag zephyr_periodic
pwsh -NoProfile -File hil/heap_study/build.ps1 -Backend current -Phase periodic_direct -Tag current_periodic_direct
```

| `-Phase` | 负载 | 串口完成标志 |
|---|---|---|
| `industry` | 固定大小、遥测、突发、会话和碎片业务轨迹 | `HIB\|DONE` |
| `irq` | TIM5 单次比较中断，包含空闲、成功、失败、释放，以及屏蔽阈值两侧的优先级 | `HILIRQ\|DONE` |
| `irq_direct` | 与 `irq` 相同，并在堆本地临界区边界插桩 | `HILIRQ\|DONE` |
| `periodic` | 同一组业务轨迹运行期间触发周期 TIM5 中断 | `HIB\|DONE` |
| `periodic_direct` | 与 `periodic` 相同，并在堆本地临界区边界插桩 | `HIB\|DONE` |

每个阶段均支持两个后端，使用 `-O2`、BASEPRI、32 KiB 测试区和 8 字节载荷对齐。`current` 将生产堆源码以独立符号再编译一次，每条轨迹重新初始化专用测试区。`zephyr` 使用 Zephyr v4.2.0 `sys_heap`，通过 `sys_heap_aligned_alloc` 请求 8 字节对齐，并在分配和释放时使用同一套 RTOS 本地中断屏蔽原语。Zephyr 兼容配置开启运行统计和常规断言，保留三次候选探测，关闭监听器和 MSAN。单次和周期阶段的 `*_direct` 测量含探针开销，记录中断响应时使用对应的无插桩镜像。

Zephyr 构建自动从 v4.2.0 标签下载 [heap.c](https://raw.githubusercontent.com/zephyrproject-rtos/zephyr/v4.2.0/lib/heap/heap.c)、[heap.h](https://raw.githubusercontent.com/zephyrproject-rtos/zephyr/v4.2.0/lib/heap/heap.h) 和 [Apache-2.0 许可证](https://raw.githubusercontent.com/zephyrproject-rtos/zephyr/v4.2.0/LICENSE)。离线构建可传入 `-ZephyrSource`，该目录需直接包含这三个文件。两种路径均在编译前检查 `build.ps1` 固定的 SHA-256。

ELF、MAP、构建日志和源码身份记录位于 `hil/logs/heap_study/<tag>/` 下。选用现有 HIL 入口刷写并采集，`-Port` 使用板子实际串口。同时连接多块 ST-LINK 时，传入 `-Probe` 选择目标。`run_hil.ps1` 沿用工程既有的 CubeProgrammer CLI 默认路径。若 CubeIDE 安装在其他位置，可用本机 CLI 刷写并使用自己的串口采集器。

```powershell
pwsh -NoProfile -File hil/run_hil.ps1 `
    -Elf hil/logs/heap_study/zephyr_irq/project/Debug/BitRTOS.elf `
    -Tag zephyr_irq -Port COM3 -Seconds 60 `
    -Terminator '(?m)^HILIRQ\|DONE\|status=0\|checks=12\|failures=0\r?$' `
    -OutDir hil/logs/heap_study/zephyr_irq/capture
```

业务和周期中断阶段使用 `(?m)^HIB\|DONE\|status=0\|checks=5\|failures=0\r?$`。周期中断阶段还会为每条业务轨迹输出 `HILIRQ|BG`，其中 `lost` 是比较事件超期计数，`mask_n` 和 `mask_max` 来自插桩镜像。`source_identity.json` 记录所编译的测试源码、堆、适配层和 ELF 的校验值。

## STM32H743 内存位置与缓存对照

H743 的 `industry` 阶段复用上述五条输入轨迹及验收规则。`detail` 阶段单独测量少量活块、128 孔首次和重复分配失败、回收一个块、重试成功及最后释放，同时记录空时间戳开销。DWT 只计 API 调用窗口。UART 输出、容量探测、构造碎片布局和最后批量清理均在计时之外。两个阶段均检查对齐、有效载荷和最终容量恢复。

`query` 阶段仅供当前 RTOS 堆使用。它复用 F446 的定向容量夹具，在独立区记录耗尽、128 孔首败、相同及更大请求再次失败、首败后最大连续容量查询和重复查询。夹具按实际地址验证 first-fit，核对成功分配与释放计数，并重新申请、归还整块可用容量。

构建后端为 `current`、`zephyr`、`freertos`、`tlsf` 和 `newlib`，分别对应当前堆、Zephyr v4.2.0 `sys_heap`、FreeRTOS-Kernel V11.1.0 `heap_4`、TLSF 3.1（固定提交 `deff9ab`）和 STM32 工具链的 newlib-nano。外部源码默认通过固定版本 URL 取得。`--upstream` 可使用本地缓存，每个输入的固定 SHA-256 由脚本校验。第三方后端统一使用 RTOS 本地 BASEPRI 保护，测量其分配器本身及适配层。FreeRTOS 使用兼容调度桩，Zephyr 使用兼容配置，newlib-nano 使用固定 32 KiB 预提交区。

`--memory axi|dtcm` 只调整试验用 32 KiB 区域。内核常驻数据、测试任务栈、业务记录及分配器静态状态仍在 AXI，MSP 在 DTCM。`--dcache on|off` 调整全核 D-Cache，因此也会影响试验区以外的 AXI 数据访问。默认 `-O2`、I-Cache 开启。启动行 `H743HEAP|CONFIG` 会报告实际缓存状态与试验区起址。使用独立输出目录构建，每个镜像的入口名由构建脚本打印。

```powershell
$batch = 'hil/logs/h743_heap_rerun_YYYYMMDD'
python -B hil/heap_study/build_h743.py --out-dir "$batch/images/current_axi_on" `
    --backend current --memory axi --dcache on
python -B hil/heap_study/build_h743.py --out-dir "$batch/images/zephyr_dtcm_off" `
    --backend zephyr --memory dtcm --dcache off
python -B hil/heap_study/build_h743.py --out-dir "$batch/images/current_axi_on_detail" `
    --backend current --memory axi --dcache on --phase detail
python -B hil/heap_study/build_h743.py --out-dir "$batch/images/current_axi_on_query" `
    --backend current --memory axi --dcache on --phase query
```

板级输入、ST-LINK 选择、双份全量备份与恢复流程见 [H743 实板验证](../h743/README.md#执行)。在完成当前板的备份后，以第一条命令的镜像为例进行采集。重复采集时使用不同 `--tag`，必要时交替烧录不同入口以排除上一镜像的同名启动行。细项镜像的结束行为 `^H7HD\|DONE\|status=0\|checks=2\|failures=0$`，查询镜像为 `^HFL\|DONE\|status=0\|checks=5\|failures=0$`。

```powershell
python -B hil/h743/run_board.py --batch $batch --probe '<ST-LINK serial>' capture `
    --image "$batch/images/current_axi_on/firmware.bin" --entry heap_current_axi_on_on_o2 `
    --tag current_axi_on_r1 --terminator '^HIB\|DONE\|status=0\|checks=5\|failures=0$'
```

每次构建输出 `build.json` 和 `heap_inputs.json`，记录编译配置、输入及镜像校验值。测量批次原始串口、恢复校验和完整汇总保存在本机 `hil/logs/`。

在 PowerShell 中按实际采集标签收集 UART 日志，传给汇总器。以下示例的主矩阵与定向夹具均要求每种配置有三份独立采集。查询夹具的 `HFL|STAT` 另行按操作的 `sum/n` 汇总，480 MHz 下每 480 周期对应 1 µs。

```powershell
$business = @(Get-ChildItem "$batch/matrix_*/uart.txt" | Sort-Object FullName | ForEach-Object FullName)
$detail = @(Get-ChildItem "$batch/directed_*/uart.txt" | Sort-Object FullName | ForEach-Object FullName)
python -B hil/heap_study/summarize_industry.py @business --detail @detail --raw `
    --require-repeats 3 --json "$batch/comparison.json" --markdown "$batch/comparison.md"
```

[H743 性能报告](../../docs/rtos_performance_report.md#h743-heap-allocator-study)

本次构建验证覆盖 `current/industry`、`zephyr/irq_direct`（离线源）和 `current/periodic_direct`。三个 ELF 均含两个独立的 32 KiB 堆，两个中断镜像的 TIM5 向量均指向夹具的中断处理函数。

## H743 原生 newlib-nano 接入对照

工程正式采用线性堆＋检查点。以下原生接入固件用于 HIL 性能比较及 C 库故障复现。

`native_industry` 让五条业务轨迹共用从开机开始的同一个测试堆。原生后端直接调用目标工具链的 `malloc/free`，由链接脚本保留 32 KiB，`_sbrk_r` 按请求推进 break。启动后的分配和释放由 `__malloc_lock/unlock` 使用可递归的 BASEPRI 临界区保护，仅支持任务上下文。压力任务显式注册自己的 newlib `errno` 上下文，在退出前注销。当前 RTOS 后端用同一套业务轨迹和存储预算。两套均在最后一条轨迹结束后探测最大连续容量，`H7NH|GROWTH` 在原生后端报告扩展进度，前四条轨迹的 `initial/restored=0` 表示未探测。

构建时以同一编译器分别生成原生和自研镜像。以下使用本机 GNU Tools for STM32 14.3.1 的路径作为示例。采用不同工具链时，单独归档并报告各版本结果。

`native` 未显式指定 `--compiler` 时选用本机已安装的 GNU Tools for STM32 14.3.1。该版本携带 newlib 4.5.0。若本机找不到该版本，构建脚本要求指定已修复分配器的工具链。显式指定 GNU 11.3.1 可复现本批记录的 newlib-nano 4.2.0 尾块增长故障。`current` 继续使用原 HIL 默认，因此对照构建应像下例一样为两边传入相同的 `--compiler`。

```powershell
$batch = 'hil/logs/h743_native_rerun_YYYYMMDD'
$compiler = '<GNU Tools for STM32 14.3.1>/bin/arm-none-eabi-gcc.exe'
foreach ($backend in 'current','native') {
    foreach ($memory in 'axi','dtcm') {
        foreach ($phase in 'native_industry','native_stress') {
            python -B hil/heap_study/build_h743.py --compiler $compiler `
                --backend $backend --memory $memory --dcache on --phase $phase `
                --out-dir "$batch/images/${backend}_${memory}_${phase}"
            if ($LASTEXITCODE -ne 0) { throw "Build failed: $backend $memory $phase" }
        }
    }
}
python -B hil/heap_study/build_h743.py --compiler $compiler --backend native --memory axi `
    --dcache on --phase native_tail --out-dir "$batch/images/native_axi_tail"
```

沿用 [H743 的备份、采集和恢复流程](../h743/README.md#执行)。`--entry` 取构建脚本打印的 `UART entry`。`native_industry`、`native_stress`、`native_tail` 的通过结束行依次为 `^HIB\|DONE\|status=0\|checks=5\|failures=0$`、`^H7NS\|DONE\|status=0\|checks=4\|failures=0$`、`^H7TAIL\|DONE\|status=0\|checks=3\|failures=0$`。`native_stress` 测多任务转移数据所有权、堆耗尽后归还与重试、跨任务 errno 和嵌套锁。`native_tail` 单独检查 break 边界与尾部空闲块增长行为。用上面的 `summarize_industry.py` 汇总同一工具链的 `HIB` 日志，成功的原生行业日志还必须证明计时期间确实发生过堆扩展。

上下文表共 8 个静态任务槽。需要独立 `errno` 的任务在首次分配前检查
`heap_native_reent_attach()` 的返回值，结束前调用 `heap_native_reent_detach()`。
该登记/注销范围覆盖分配器及 `errno`。其他 libc 隐式资源的回收、通用 stdio 锁和
动态任务自动绑定需要应用另行完成。直接调用 `_sbrk` 改变 break 只用于首次分配前的
定向专测，普通应用通过 `malloc/free` 管理生命周期。

用最终压力夹具的采集目录执行校验。每个记录须能找到实际 BIN、ELF、构建配置和链接符号，
`--check-sources` 还需要保留构建记录中的原始源码路径。`--pattern` 可选择本轮标签。

```powershell
python -B hil/heap_study/native/verify_stress.py $batch `
    --pattern 'stress_v3_*' --check-sources --json "$batch/stress_verified.json"
```

[原生接入性能与尺寸](../../docs/rtos_performance_report.md#h743-native-newlib) ·
[并发和失败恢复判据](../../docs/rtos_testing_report.md#h743-native-newlib-regression)
