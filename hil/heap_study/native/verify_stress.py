"""Verify the H743 native/current heap stress captures and their local build identities.

The default selection is the final 12-capture v3 matrix. This tool reads raw UART,
the capture sidecar, the actual BIN/ELF and the associated build/symbol records.
Source-file verification is optional because build records contain original absolute
input paths. They must still exist for --check-sources to succeed.
"""

import argparse
from collections import defaultdict
from hashlib import sha256
import json
from pathlib import Path
import re
import struct


EXPECTED_CASES = ("concurrent", "exhaustion", "recovery", "port_lock")
EXPECTED_GROUPS = {(backend, memory) for backend in ("current", "native")
                   for memory in ("axi", "dtcm")}
REGIONS = {"axi": (0x24000000, 512 * 1024), "dtcm": (0x20000000, 128 * 1024)}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def file_hash(path):
    return sha256(path.read_bytes()).hexdigest()


def fields(line):
    result = {}
    for item in line.split("|")[2:]:
        key, separator, value = item.partition("=")
        require(key and separator and value and key not in result, f"invalid field {item}")
        result[key] = value
    return result


def one(lines, prefix):
    matches = [line for line in lines if line.startswith(prefix)]
    require(len(matches) == 1, f"expected exactly one {prefix} record")
    return matches[0]


def integers(line):
    return {key: int(value) for key, value in fields(line).items()}


def verify_build(capture, batch, check_sources):
    recorded_image = Path(capture["image"])
    local_image = batch / "images" / recorded_image.parent.name / "firmware.bin"
    image = local_image if local_image.is_file() else recorded_image
    build = read_json(image.with_name("build.json"))
    require(capture["sha256"] == build["bin_sha256"] == file_hash(image), "BIN hash mismatch")
    require(capture["bytes"] == build["bin_bytes"] == image.stat().st_size,
            "BIN size mismatch")
    require(16 < image.stat().st_size <= 128 * 1024, "image leaves the first Flash sector")
    msp, reset = struct.unpack_from("<II", image.read_bytes())
    require(msp == 0x20020000 and 0x08000000 < (reset & ~1) < 0x08020000
            and reset & 1, "unexpected boot vector")
    elf = image.with_suffix(".elf")
    require(file_hash(elf) == build["elf_sha256"], "ELF hash mismatch")
    arguments = build["arguments"]
    require(arguments["entry_name"] == capture["expected_entry"], "entry differs from build")
    require(arguments["entry_priority"] == 4 and arguments["opt"] == "O2"
            and arguments["critical_mask"] == "basepri" and not arguments["disable_assertions"]
            and arguments["icache"] == arguments["dcache"] == "on"
            and arguments["data_memory"] == "axi" and not arguments["lto"],
            "unexpected compilation configuration")
    if check_sources:
        for filename, expected in build["sources"].items():
            require(file_hash(Path(filename)) == expected, f"source changed: {filename}")
    return image, build


def verify_uart(folder, capture, image, build):
    raw = (folder / "uart.bin").read_bytes()
    text = raw.replace(b"\r\n", b"\n").decode("utf-8", errors="replace")
    require((folder / "uart.txt").read_text(encoding="utf-8") == text,
            "UART text differs from raw capture")
    boot = text.rfind("H743|BOOT|")
    require(boot >= 0, "raw capture has no BOOT record")
    lines = text[boot:].splitlines()
    require(not any("|FAULT|" in line or "|FAIL|" in line for line in lines),
            "fault or failure record in current boot")
    cpu = fields(one(lines, "H743|BOOT|"))
    require(all(cpu[key] == value for key, value in {
        "cpu_hz": "480000000", "hclk_hz": "240000000", "pclk1_hz": "120000000",
        "pclk2_hz": "120000000", "timpre": "0", "baud": "921600", "flash_kib": "2048",
    }.items()), "unexpected H743 clocks or memory")
    layout = fields(one(lines, "H743|LAYOUT|"))
    require(layout["icache"] == layout["dcache"] == "1"
            and int(layout["ccr"], 16) & 0x30000 == 0x30000
            and int(layout["mpu_rbar"], 16) & ~31 == 0x24000000,
            "actual cache or MPU configuration differs")
    ready_line = one(lines, "H743|READY|")
    ready = fields(ready_line)
    require(ready["entry"] == capture["expected_entry"] and ready["priority"] == "4"
            and ready["tick_hz"] == "1000" and ready["systick_load"] == "479999"
            and ready["basepri"] == ready["assert"] == "1" and ready["vtor"] == "08000000",
            "unexpected RTOS entry configuration")
    require(sum(line.startswith("H743|READY|entry=" + ready["entry"] + "|")
                for line in text.splitlines()) == 1, "multiple expected-entry startups")
    expected_window = text[text.index(ready_line):]
    require((folder / "current_uart.txt").read_text(encoding="utf-8") == expected_window,
            "scoped capture disagrees with raw UART")
    config = fields(one(lines, "H743HEAP|CONFIG|"))
    backend, memory = config["backend"], config["memory"]
    require((backend, memory) in EXPECTED_GROUPS, "unknown backend or memory region")
    is_native = backend == "native"
    require(config["budget"] == "32768" and config["opt"] == "O2"
            and config["icache"] == config["dcache"] == "on", "unexpected test configuration")
    require(ready["entry"] == f"heap_{backend}_{memory}_on_on_o2_native_stress",
            "entry does not match the reported backend and memory")
    arena = int(config["arena"], 16)
    base, length = REGIONS[memory]
    require(base <= arena and arena + 32768 <= base + length and arena % 32 == 0,
            "arena leaves the declared region")
    symbols = image.with_name("symbols.txt").read_text(encoding="utf-8").splitlines()
    addresses = defaultdict(set)
    for line in symbols:
        match = re.fullmatch(r"([0-9a-fA-F]+) [A-Za-z] (\S+)", line)
        if match:
            addresses[match[2]].add(int(match[1], 16))
    if is_native:
        require(addresses["__h743_libc_heap_start__"] == {arena}
                and addresses["__h743_libc_heap_end__"] == {arena + 32768},
                "linker-owned libc arena differs from the runtime record")
    else:
        require(arena in addresses["s_heap_buf"], "RTOS arena absent from linked symbols")
    defines = set(build["arguments"]["define"])
    require(f"HEAP_NATIVE_LIBC={int(is_native)}" in defines
            and f"HEAP_STUDY_DTCM={int(memory == 'dtcm')}" in defines,
            "backend definitions differ from the run")
    require(bool(build["arguments"]["native_libc_heap"]) == is_native,
            "libc linker mode differs from the selected backend")
    return lines, backend, memory, file_hash(folder / "uart.bin")


def verify_result(lines, is_native):
    require(integers(one(lines, "H7NS|START|")) == {
        "workers": 4, "rounds": 2048, "budget": 32768, "libc": int(is_native)},
        "unexpected stress workload")
    cases = [line for line in lines if line.startswith("H7NS|CASE|")]
    require(cases == [f"H7NS|CASE|case={name}|line=0|PASS" for name in EXPECTED_CASES],
            "incomplete or failed acceptance checks")
    concurrent = integers(one(lines, "H7NS|CONCURRENT|"))
    require(concurrent.keys() == {"alloc", "cross_free", "peak_live", "producer_overlap",
                                  "consumer0", "consumer1"}, "unexpected concurrency fields")
    require(concurrent["alloc"] == concurrent["cross_free"] == 4096
            and concurrent["consumer0"] == concurrent["consumer1"] == 2048
            and 1 < concurrent["peak_live"] <= 18 and 0 < concurrent["producer_overlap"] <= 4096,
            "concurrency accounting or interleaving missing")
    pressure = integers(one(lines, "H7NS|PRESSURE|"))
    require(pressure.keys() == {"blocks", "small", "repeat_blocks", "repeat_small", "failures",
                                "retries", "restored"}, "unexpected pressure fields")
    require(pressure["failures"] == 4 and pressure["retries"] == 2
            and pressure["restored"] == 32760, "heap did not exhaust and recover")
    for regular, small in (("blocks", "small"), ("repeat_blocks", "repeat_small")):
        require(420 <= pressure[regular] < 512 and 0 <= pressure[small]
                and pressure[regular] + pressure[small] < 512
                and pressure[regular] * 64 + pressure[small] * 8 <= 32760,
                "invalid pressure block counts")
    require(integers(one(lines, "H7NS|LOCK|")) == {
        "probe": 1, "nested": 1, "errno_checked": int(is_native), "sbrk_bounds": int(is_native)},
        "lock, errno or break-boundary verification failed")
    sbrk = None
    if is_native:
        sbrk = integers(one(lines, "H7NS|SBRK|"))
        require(sbrk.keys() == {"committed", "high_water", "growth_calls"}
                and sbrk["committed"] == sbrk["high_water"] == 32768
                and sbrk["growth_calls"] > 0, "invalid bounded heap growth")
    else:
        require(not any(line.startswith("H7NS|SBRK|") for line in lines),
                "RTOS baseline unexpectedly reports libc growth")
    require(integers(one(lines, "H7NS|DONE|")) == {"status": 0, "checks": 4, "failures": 0},
            "stress did not finish successfully")
    return {"concurrent": concurrent, "pressure": pressure, "sbrk": sbrk}


def verify(batch, pattern, check_sources):
    folders = sorted(path for path in batch.glob(pattern) if path.is_dir())
    require(len(folders) == 12, "expected 12 final captures, three for each backend and region")
    groups = defaultdict(list)
    for folder in folders:
        try:
            capture = read_json(folder / "run.json")
            require(capture["tag"] == folder.name and capture["terminated"]
                    and capture["matching_ready_lines"] == 1 and not capture["capture_errors"]
                    and not capture["failures"], "capture sidecar did not pass")
            image, build = verify_build(capture, batch, check_sources)
            lines, backend, memory, uart_hash = verify_uart(folder, capture, image, build)
            result = verify_result(lines, backend == "native")
            repeat = re.search(r"_r([123])$", folder.name)
            require(repeat is not None, "unexpected repetition label")
            groups[backend, memory].append({
                "capture": folder.name, "repeat": int(repeat[1]), "uart_sha256": uart_hash,
                "bin_sha256": build["bin_sha256"], "elf_sha256": build["elf_sha256"], **result})
        except (OSError, KeyError, TypeError, ValueError) as error:
            raise ValueError(f"{folder.name}: {error}") from error
    require(groups.keys() == EXPECTED_GROUPS, "missing backend or memory configuration")
    for configuration, runs in groups.items():
        require(sorted(run["repeat"] for run in runs) == [1, 2, 3],
                f"missing repetitions for {configuration}")
        require(len({run["bin_sha256"] for run in runs}) == 1,
                f"repetitions use different firmware for {configuration}")
    return {"status": "PASS", "captures": len(folders), "sources_checked": check_sources,
            "scope": "raw UART, run sidecars, actual local BIN/ELF, build metadata and symbols",
            "groups": {f"{backend}_{memory}": runs for (backend, memory), runs in sorted(groups.items())}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("batch", type=Path)
    parser.add_argument("--pattern", default="stress_v3_*")
    parser.add_argument("--check-sources", action="store_true")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()
    try:
        result = verify(args.batch.resolve(strict=True), args.pattern, args.check_sources)
    except (OSError, KeyError, TypeError, ValueError) as error:
        raise SystemExit(f"FAIL: {error}") from error
    if args.json:
        args.json.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"PASS: {result['captures']} stress captures; current/native x AXI/DTCM x three boots")


if __name__ == "__main__":
    main()
