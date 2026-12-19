# BitRTOS

[简体中文](README.md) · **English**

BitRTOS is a single-core real-time kernel for microcontrollers. It runs on Arm Cortex-M and on Espressif RV32 and Xtensa processors using GCC. On dual-core ESP devices, it uses one application core.

[Get started](docs/en/README.md#integration) · [Choose a port](docs/en/README.md#ports) · [Use the examples](docs/en/README.md#examples) · [Look up an API](docs/en/api.md#catalog) · [Explore the kernel](docs/en/rtos_design.md)

**Read offline.** [Download the bilingual handbook](https://raw.githubusercontent.com/ArchHang/BitRTOS/main/docs/BitRTOS-developer-handbook.html), save it as an HTML file and open it in your browser. Select English in the toolbar. The guide, search index and API contracts travel together. Links to the repository require a connection.

## Bring up your first task

Start with a board project that already boots. Your board support package (BSP) supplies startup code, the linker script, clocks, vectors and peripheral drivers.

```sh
git clone --depth 1 https://github.com/ArchHang/BitRTOS.git
```

1. Add `BitRTOS/Core/Inc` to the include path. The kernel and port also need `BitRTOS/Core/Private`. Compile the C files under `BitRTOS/Core/Src`, `BitRTOS/IPC`, `BitRTOS/Memory` and `BitRTOS/Services`.
2. Compile exactly one [complete port](BitRTOS/Port/GCC). No generator is required. For an STM32F446 hard-float project, select [ARM_CM4F](BitRTOS/Port/GCC/ARM_CM4F/port.c) and use `-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard` consistently. For ESP, follow the [bare-metal setup](docs/en/README.md#esp-start).
3. Review [rtos_config.h](BitRTOS/Core/Inc/rtos_config.h). Set `RTOS_CONFIG_USE_USB=0` for a first boot. For [heapless operation](docs/en/README.md#heapless), set `RTOS_CONFIG_USE_HEAP=0` and use static tasks. Rebuild every component with the same options.
4. Update `SystemCoreClock` and wire the [interrupts and timer](docs/en/README.md#ports). Include `rtos.h`. Call `rtos_init()`, initialize objects, create tasks and call `rtos_start()`. Check every status. Successful startup never returns.

Try the [heartbeat task](docs/en/README.md#heartbeat) with a GPIO toggle function. For a complete producer and consumer, link [handbook.c](examples/handbook.c) and call `ai_example_handbook_start()` after board setup. This second entry point initializes the kernel itself.

## Choose a mechanism

| Application need | Where to start |
|---|---|
| Run periodic work, hand an IRQ to a task or set a shared timeout | [Scheduling, notifications and deadlines](docs/en/README.md#kernel) |
| Protect a peripheral, count work or transfer data | [IPC, fixed-block pools and the heap](docs/en/README.md#ipc-memory) |
| Handle producer overload and retire buffers safely | [Sampling pipeline](docs/en/README.md#workflow) |
| Investigate stalled work or unexpected latency | [Diagnostic windows](docs/en/README.md#diagnostic-window) and [troubleshooting](docs/en/README.md#engineering) |
| Expose a USB device to a host | [CDC ACM, HID and MSC](docs/en/README.md#usb) |
| Review a change with a coding assistant | [Skill and MCP setup](docs/en/README.md#ai-tools), [engineering workflow](docs/en/README.md#contract-checks) and [machine-readable index](docs/api_index.json) |

Open this repository in Codex and try `$bitrtos Review queue capacity, waits and failure handling in examples/handbook.c`. The [BitRTOS skill](.agents/skills/bitrtos/SKILL.md) works with the standard CLI alone. Other MCP clients can use the [optional read-only server](tools/bitrtos_mcp.py) independently.

## Check an integration

Run these commands from the repository root with Python 3.9 or later. The [CLI](tools/bitrtos.py) uses the standard library and stays out of the firmware build. The optional MCP server has its own [Python 3.10+ environment](docs/en/README.md#ai-tools).

```sh
python -B tools/bitrtos.py lookup rtos_queue_send --lang en
python -B tools/bitrtos.py verify --strict
python -B tools/bitrtos.py check examples --strict --json
```

The lookup command defaults to Chinese. With `--lang en` it returns the English contract, source locations and example lines. Use `--json` for automation. The [engineering guide](docs/en/README.md#engineering) explains what still needs a compiler, a linked image or a real board.

## Upgrade an existing project

- Rebuild all objects and libraries that use kernel types. The TCB, event group and optional semaphore bitmap affect layout. Matching sizes alone do not ensure compatibility.
- Replace generated port copies with the appropriate `port.c`. Check the map file for duplicate ports and inspect the final vectors.
- Include `Services/rtos_diag.c` and `Core/Inc/rtos_diag.h` in explicit source lists. Diagnostic collection defaults to off. Choose a valid clock before enabling it.
- Existing relative waits remain available. Use [one deadline](docs/en/api.md#api-rtos_deadline_after) across multiple waits. Use [checked handles](docs/en/api.md#api-rtos_task_handle_create_static) to reject callbacks for a retired task.
- For periodic monitoring, check the validity bits and use [incremental stack scans](docs/en/api.md#api-rtos_perf_scan_stack) to limit work per sample.
- Update the tools, both API references, the index and the example sources together.
