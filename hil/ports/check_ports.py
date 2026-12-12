"""Link and inspect RTOS Cortex-M probes. No programmer or board is used."""

import argparse
from collections.abc import Sequence
import concurrent.futures
import hashlib
import json
import pathlib
import re
import shutil
import struct
import subprocess
from typing import NamedTuple, Optional


_ROOT = pathlib.Path(__file__).resolve().parents[2]
_PORTS = pathlib.Path("BitRTOS/Port/GCC")
_FLAGS = (
    "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-fno-common", "-fno-lto",
    "-mthumb", "-DRTOS_CONFIG_USE_USB=0", "-IBitRTOS/Core/Inc",
    "-IBitRTOS/Core/Private",
)
_HANDLERS = {
    1: "port_probe_reset",
    11: "rtos_port_svc_handler",
    14: "rtos_port_pend_sv_handler",
    15: "rtos_port_sys_tick_handler",
}


class _Target(NamedTuple):
    port: str
    cpu: str
    fpu: str = ""

    @property
    def source(self) -> str:
        """Return the one translation unit selected for this firmware."""
        return (_PORTS / self.port / "port.c").as_posix()

    @property
    def flags(self) -> list[str]:
        """Return CPU and floating-point ABI settings for all units."""
        flags = [f"-mcpu=cortex-{self.cpu}"]
        if self.fpu:
            return flags + [f"-mfpu={self.fpu}", "-mfloat-abi=hard"]
        return flags + ["-mfloat-abi=soft"]


_TARGETS = (
    _Target("ARM_CM0", "m0"),
    _Target("ARM_CM0PLUS", "m0plus"),
    _Target("ARM_CM3", "m3"),
    _Target("ARM_CM4", "m4"),
    _Target("ARM_CM4F", "m4", "fpv4-sp-d16"),
    _Target("ARM_CM7", "m7"),
    _Target("ARM_CM7F", "m7", "fpv5-d16"),
    _Target("ARM_CM23", "m23"),
    _Target("ARM_CM33", "m33"),
    _Target("ARM_CM33F", "m33", "fpv5-sp-d16"),
    _Target("ARM_CM4F_CM7F", "m4", "fpv4-sp-d16"),
    _Target("ARM_CM4F_CM7F", "m7", "fpv5-d16"),
)


def _run(executable: pathlib.Path, *args: str, reject: str = "") -> str:
    """Require success or a specific preprocessor diagnostic."""
    result = subprocess.run(
        [str(executable), *args], cwd=_ROOT, capture_output=True,
        encoding="utf-8", errors="replace", check=False, timeout=120,
    )
    if reject:
        if result.returncode and re.search(
            r"error: #error .*" + reject, result.stderr, re.IGNORECASE
        ):
            return reject
        raise ValueError(f"Expected #error {reject}: {result.stderr}")
    if result.returncode or result.stderr.strip():
        raise ValueError(f"{executable.name}: {result.stderr}")
    return result.stdout


def _verify_vectors(compiler: pathlib.Path, image: pathlib.Path) -> None:
    """Compare actual vector words against linked Thumb function addresses."""
    symbol_tool = compiler.with_name("arm-none-eabi-nm" + compiler.suffix)
    listing = _run(symbol_tool, "-n", str(image))
    symbols = {}
    for line in listing.splitlines():
        fields = line.split()
        if len(fields) == 3:
            symbols[fields[2]] = int(fields[0], 16)
    if symbols.get("g_port_result") != 0x20000000:
        raise ValueError("Missing or misplaced SWD result")
    copy = compiler.with_name("arm-none-eabi-objcopy" + compiler.suffix)
    table = image.with_suffix(".vectors")
    _run(copy, "-j", ".vectors", "-O", "binary", str(image), str(table))
    vectors = struct.unpack("<16I", table.read_bytes())
    if vectors[0] != 0x20020000:
        raise ValueError("Wrong initial MSP")
    for index, name in _HANDLERS.items():
        if name not in symbols or vectors[index] != symbols[name] | 1:
            raise ValueError(f"Vector {index} must point to {name}")


def _inspect(
    compiler: pathlib.Path, image: pathlib.Path, target: _Target
) -> None:
    """Verify the linked port, including the instructions in inline helpers."""
    _verify_vectors(compiler, image)
    dump = compiler.with_name("arm-none-eabi-objdump" + compiler.suffix)
    code = _run(dump, "-d", str(image)).lower()
    match = re.search(r"<rtos_port_pend_sv_handler>:\n(.*?)\n\n", code, re.S)
    if not match:
        raise ValueError("Missing PendSV")
    pendsv = match[1]
    for marker in ("psp", "rtos_sched_commit_context_switch", "bx\tlr"):
        if marker not in pendsv:
            raise ValueError(f"Missing PendSV operation: {marker}")
    if target.cpu in ("m0", "m0plus", "m23"):
        if re.search(r"\b(basepri(_max)?|faultmask)\b", code):
            raise ValueError("Mainline-only mask register in Baseline image")
    elif "basepri_max" not in pendsv:
        raise ValueError("Missing BASEPRI_MAX in Mainline PendSV")
    if target.fpu:
        if not all(op in pendsv for op in ("vstm", "vldm", "s16", "s31")):
            raise ValueError("Missing FP context transfer in PendSV")
    elif re.search(r"\tv[a-z]+(\.[a-z0-9]+)?\s", code):
        raise ValueError("Unexpected FP instruction in soft-float image")


def _sources() -> list[str]:
    """Use every non-USB production unit, including optional services."""
    sources = []
    for directory in ("Core/Src", "IPC", "Memory", "Services"):
        sources.extend(sorted((_ROOT / "BitRTOS" / directory).glob("*.c")))
    return [path.relative_to(_ROOT).as_posix() for path in sources]


def _build(args: argparse.Namespace, target: _Target, level: str) -> dict:
    """Perform a final link without section GC, then verify the ELF image."""
    prefix = target.port
    if prefix == "ARM_CM4F_CM7F":
        prefix += "_" + target.cpu
    image = args.out_dir / f"{prefix}_{level}.elf"
    flags = [*target.flags, f"-{level}"]
    if args.nvic_bits:
        flags.append(f"-DRTOS_CONFIG_NVIC_PRIO_BITS={args.nvic_bits}")
    try:
        _run(
            args.gcc, *_FLAGS, *flags, "-nostdlib", "-Thil/ports/probe.ld",
            *_sources(), target.source, "hil/ports/probe.c",
            "hil/ports/probe.S", "-Wl,--start-group", "-lc_nano", "-lgcc",
            "-Wl,--end-group", "-Wl,-z,noexecstack", "-o", str(image),
        )
        _inspect(args.gcc, image, target)
    except (OSError, ValueError, struct.error,
            subprocess.TimeoutExpired) as exc:
        raise ValueError(f"{image.name}: {exc}") from exc
    return {
        "elf": image.name,
        "sha256": hashlib.sha256(image.read_bytes()).hexdigest(),
        "flags": flags,
    }


def _negative(compiler: pathlib.Path) -> list[str]:
    """Reject a bad architecture, FP ABI or unsupported optional feature."""
    cases = (
        ("ARM_CM0", "m3", "", "armv6|cm0|m0"),
        ("ARM_CM4F", "m4", "", "float|fpu|fp"),
        ("ARM_CM0", "m0", "-DRTOS_CONFIG_USE_BASEPRI=1", "BASEPRI"),
        ("ARM_CM23", "m23", "-DRTOS_CONFIG_PERF_USE_DWT=1", "DWT"),
        ("ARM_CM33", "m33", "-DRTOS_CONFIG_MPU_STACK_GUARD=1", "MPU"),
        ("ARM_CM33", "m33", "-mcmse", "Secure"),
        ("ARM_CM3", "m3", "-DRTOS_CONFIG_NVIC_PRIO_BITS=1", "NVIC"),
    )
    rejected = []
    for port, cpu, override, diagnostic in cases:
        target = _Target(port, cpu)
        flags = target.flags + ([override] if override else [])
        _run(compiler, *_FLAGS, *flags, "-fsyntax-only", target.source,
             reject=diagnostic)
        rejected.append(f"{port}: {' '.join(flags)}")
    return rejected


def _matrix(args: argparse.Namespace) -> None:
    """Run in private output paths. Never overwrite a previous batch."""
    targets = [t for t in _TARGETS if not args.only or t.port in args.only]
    args.out_dir.mkdir(parents=True, exist_ok=False)
    version = _run(args.gcc, "--version").splitlines()[0]
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        jobs = []
        for target in targets:
            for level in ("O0", "O3"):
                jobs.append(pool.submit(_build, args, target, level))
        images = [job.result() for job in jobs]
    rejected = [] if args.only else _negative(args.gcc)
    summary = {
        "compiler": version, "kernel_units": _sources(), "common": _FLAGS,
        "images": images, "rejected": rejected, "hardware_run": False,
    }
    report = args.out_dir / "matrix.json"
    report.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(f"{len(images)} ELF checks, {len(rejected)} rejections: {report}")


def main(argv: Optional[Sequence[str]] = None) -> None:
    """Build all probes, or only named ports when --only is supplied."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gcc", default="arm-none-eabi-gcc")
    parser.add_argument("--out-dir", required=True, type=pathlib.Path)
    parser.add_argument("--only", nargs="+", choices=sorted(
        {target.port for target in _TARGETS}
    ))
    parser.add_argument("--nvic-bits", type=int, choices=range(2, 9))
    args = parser.parse_args(argv)
    compiler = shutil.which(args.gcc)
    if not compiler:
        parser.error("provide --gcc with a path to arm-none-eabi-gcc")
    args.gcc = pathlib.Path(compiler).resolve()
    args.out_dir = args.out_dir.resolve()
    try:
        _matrix(args)
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
