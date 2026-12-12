"""Build a Cortex-M7 heap trace with the benchmark arena in AXI SRAM or DTCM."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
from urllib.request import urlopen


HERE = Path(__file__).resolve().parent
HIL = HERE.parent
ROOT = HIL.parent
BACKEND = HERE / "backend"
TOOL_ROOT = Path("E:/ST/STM32CubeIDE_1.13.2/STM32CubeIDE/plugins")
FIXTURES = {"industry": "f446_heap_industry.c", "detail": "f446_heap_industry.c",
            "query": "f446_heap_failure.c", "native_industry": "f446_heap_industry.c",
            "native_stress": None, "native_tail": None}
BACKENDS = ("current", "zephyr", "freertos", "tlsf", "newlib", "native")
NATIVE_SOURCES = {"native_industry": "industry.c", "native_stress": "stress.c",
                  "native_tail": "tail_repro.c"}
UPSTREAM = {
    "zephyr": (
        "https://raw.githubusercontent.com/zephyrproject-rtos/zephyr/v4.2.0/",
        {
            "lib/heap/heap.c": "2a939f2544eeafbe4cf3d77b756cb602917a3fd3cfc5aa5ec29e85561ee4644e",
            "lib/heap/heap.h": "ac025cc83f60b2a6859bf0c1ad5f63a10e5428f38b3625517dcca70cb0244bb9",
            "LICENSE": "c6596eb7be8581c18be736c846fb9173b69eccf6ef94c5135893ec56bd92ba08",
        },
    ),
    "freertos": (
        "https://raw.githubusercontent.com/FreeRTOS/FreeRTOS-Kernel/V11.1.0/",
        {
            "portable/MemMang/heap_4.c": "8f7516b63745685937900c41cae21041496e6f4310cbbbb3988500c144f9441a",
            "LICENSE.md": "508a77d2e7b51d98adeed32648ad124b7b30241a8e70b2e72c99f92d8e5874d1",
        },
    ),
    "tlsf": (
        "https://raw.githubusercontent.com/mattconte/tlsf/deff9ab509341f264addbd3c8ada533678591905/",
        {
            "tlsf.c": "2a0f8cfc9cfe6114ccdc6cf22339059440b16f1149b5107bead4ae4c3a0d50e2",
            "tlsf.h": "f7f73c48810ba60203095667c226e5a600a6ea0f69afba48efff6efbaa628d4f",
        },
    ),
}


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--backend", required=True, choices=BACKENDS)
    parser.add_argument("--memory", default="axi", choices=("axi", "dtcm"))
    parser.add_argument("--dcache", default="on", choices=("on", "off"))
    parser.add_argument("--icache", default="on", choices=("on", "off"))
    parser.add_argument("--opt", default="O2", choices=("O0", "O2", "O3"))
    parser.add_argument("--phase", default="industry", choices=FIXTURES)
    parser.add_argument("--upstream", type=Path, help="offline directory with pinned upstream files")
    bsp = parser.add_mutually_exclusive_group()
    bsp.add_argument("--bsp-root", type=Path)
    bsp.add_argument("--cubeh7-root", type=Path)
    parser.add_argument("--compiler", type=Path)
    args = parser.parse_args()
    if args.phase == "query" and args.backend != "current":
        parser.error("--phase query measures the RTOS-specific heap API and requires --backend current")
    if args.phase in NATIVE_SOURCES and args.backend not in ("native", "current"):
        parser.error("the native phases require --backend native or current")
    if args.phase == "native_tail" and args.backend != "native":
        parser.error("--phase native_tail requires --backend native")
    if args.backend == "native" and args.phase not in NATIVE_SOURCES:
        parser.error("--backend native requires a native test phase")
    return args


def stage_upstream(backend, local, output):
    url, files = UPSTREAM[backend]
    output.mkdir()
    for relative, expected in files.items():
        name = Path(relative).name
        if local:
            data = (local / name).read_bytes()
        else:
            with urlopen(url + relative, timeout=30) as response:
                data = response.read()
        actual = hashlib.sha256(data).hexdigest()
        if actual != expected:
            raise ValueError(f"Pinned {backend} {relative} digest mismatch: {actual}")
        (output / name).write_bytes(data)


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"Expected exactly one occurrence of {old!r}")
    return source.replace(old, new, 1)


def stage_fixture(phase, stage):
    fixture = HIL / "fw/Src" / FIXTURES[phase]
    common = replace_once(fixture.read_text(encoding="utf-8"), '"stm32f4xx.h"', '"stm32h7xx.h"')
    if phase == "query":
        # Restrict symbol aliases to this fixture. The kernel keeps its own heap instance.
        aliases = {"rtos_heap_alloc": "industry_heap_alloc", "rtos_heap_free": "industry_heap_free",
                   "rtos_heap_get_free": "industry_private_get_free",
                   "rtos_heap_get_max_alloc": "industry_private_get_max_alloc",
                   "rtos_heap_get_alloc_count": "industry_private_get_alloc_count",
                   "rtos_heap_get_free_count": "industry_private_get_free_count"}
        common = "".join(f"#define {original} {alias}\n" for original, alias in aliases.items()) + common
        (stage / "query.c").write_bytes(common.encode("utf-8"))
    elif phase == "native_industry":
        (stage / "industry.c.inc").write_bytes(common.encode("utf-8"))
    else:
        (stage / "industry.c").write_bytes(common.encode("utf-8"))


def stage_inputs(args, output):
    stage = output / "input"
    adapter = stage / "industry_backend"
    adapter.mkdir(parents=True)
    shutil.copy2(BACKEND / "adapter.h", adapter)
    if FIXTURES[args.phase]:
        stage_fixture(args.phase, stage)

    if args.backend == "current":
        kernel = (ROOT / "BitRTOS/Memory/rtos_heap.c").read_text(encoding="utf-8")
        declaration = "static uint8_t s_heap_buf[RTOS_CONFIG_HEAP_SIZE]"
        kernel = replace_once(kernel, declaration, declaration + " HEAP_STUDY_ARENA")
        (adapter / "heap.c").write_bytes(kernel.encode("utf-8"))
    elif args.backend in UPSTREAM:
        stage_upstream(args.backend, args.upstream, adapter / "upstream")

    headers = BACKEND / args.backend / "include"
    if headers.is_dir():
        shutil.copytree(headers, adapter / "include")
    return stage


def record_inputs(output, stage, phase):
    inputs = [Path(__file__), *stage.rglob("*")]
    if FIXTURES[phase]:
        inputs.append(HIL / "fw/Src" / FIXTURES[phase])
    report = {}
    for source in sorted(path for path in inputs if path.is_file()):
        try:
            label = source.relative_to(output)
        except ValueError:
            label = source.relative_to(ROOT)
        report[label.as_posix()] = hashlib.sha256(source.read_bytes()).hexdigest()
    (output / "heap_inputs.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    args = arguments()
    if args.backend == "native" and args.compiler is None:
        candidates = sorted(TOOL_ROOT.glob("*gnu-tools-for-stm32.14.3*/tools/bin/arm-none-eabi-gcc.exe"))
        if not candidates:
            raise ValueError("Native heap requires --compiler from a toolchain with the fixed newlib allocator; "
                             "the tested GNU Tools for STM32 version is 14.3.1 (newlib 4.5.0).")
        args.compiler = candidates[-1]
        print(f"Native heap compiler: {args.compiler}", flush=True)
    output = args.out_dir.resolve()
    if output.exists():
        raise ValueError(f"Choose a fresh output directory: {output}")
    if args.upstream and args.backend not in UPSTREAM:
        raise ValueError(f"{args.backend} does not require upstream files")

    stage = stage_inputs(args, output)
    entry = f"heap_{args.backend}_{args.memory}_{args.dcache}_{args.icache}_{args.opt.lower()}"
    fixture = stage / "industry.c"
    if args.phase == "detail":
        entry += "_detail"
        fixture = HERE / "h743/detail.c"
    elif args.phase == "query":
        entry += "_query"
        fixture = stage / "query.c"
    elif args.phase in NATIVE_SOURCES:
        entry += "_" + args.phase
        fixture = HERE / "native" / NATIVE_SOURCES[args.phase]
    command = [sys.executable, "-B", str(HIL / "h743/build.py"), "--out-dir", str(output),
               "--entry-source", str(HERE / "h743/entry.c"), "--entry-name", entry,
               "--entry-priority", "4", "--extra-source", str(fixture),
               "--extra-source", str(BACKEND / f"{args.backend}.c"),
               "--extra-include", str(stage), "--extra-include", str(HERE / "h743"),
               "--data-memory", "axi", "--icache", args.icache, "--dcache", args.dcache,
               "--opt", args.opt, "--define", "HEAP_STUDY_BOARD=1",
               "--define", f"HEAP_STUDY_DTCM={int(args.memory == 'dtcm')}",
               "--define", f"HEAP_STUDY_OPT={args.opt}", "--define", f"INDUSTRY_BACKEND={args.backend}"]
    if args.phase == "detail":
        command += ["--define", "HEAP_STUDY_DETAIL=1"]
    elif args.phase == "query":
        command += ["--define", "HEAP_STUDY_QUERY=1"]
    elif args.phase in NATIVE_SOURCES:
        command += ["--define", f"HEAP_STUDY_{args.phase.upper()}=1",
                    "--define", f"HEAP_NATIVE_LIBC={int(args.backend == 'native')}",
                    "--extra-include", str(HERE / "native"), "--nano-headers"]
    if args.backend == "native":
        command += ["--extra-source", str(HERE / "native/newlib_runtime.c"),
                    "--native-libc-heap", "--wrap", "rtos_sched_commit_context_switch"]
    compatibility = stage / "industry_backend/include"
    if compatibility.is_dir():
        command += ["--extra-include", str(compatibility)]
    if args.backend == "newlib":
        command += ["--define", "INDUSTRY_HEAP_FINISH=1", "--wrap", "_sbrk"]
    for key in ("bsp_root", "cubeh7_root", "compiler"):
        value = getattr(args, key)
        if value:
            command += ["--" + key.replace("_", "-"), str(value.resolve(strict=True))]
    subprocess.run(command, cwd=ROOT, check=True)
    record_inputs(output, stage, args.phase)
    print(f"UART entry: {entry}")


if __name__ == "__main__":
    main()
