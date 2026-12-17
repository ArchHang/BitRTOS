"""Read final ELF32 load ranges and GCC stack reports without external tools."""
from __future__ import annotations

import collections
import dataclasses
import hashlib
import pathlib
import re
import struct

import bitrtos_contracts as contracts

_MACHINES = {"arm": 40, "xtensa": 94, "riscv": 243}
_ADDRESS_END = 1 << 32
_HEADER = struct.Struct("<16sHHIIIIIHHHHHH")
_PROGRAM = struct.Struct("<8I")
_SECTION = struct.Struct("<10I")
_SYMBOL = struct.Struct("<IIIBBH")
_HEAP_NAMES = {
    "rtos_heap_init",
    "rtos_heap_alloc",
    "rtos_heap_free",
    "s_heap_buf",
    "malloc",
    "free",
    "calloc",
    "realloc",
    "aligned_alloc",
    "memalign",
    "_malloc_r",
    "_free_r",
    "_calloc_r",
    "_realloc_r",
    "_memalign_r",
}
_MAX_FILE = 128 * 1024 * 1024


def _number(value, key: str, minimum: int = 0) -> int:
    if type(value) is not int or not minimum <= value <= _ADDRESS_END:
        raise ValueError(f"invalid {key}: {value!r}")
    return value


def _budget(path: pathlib.Path) -> dict:
    spec = contracts.read_json(path)
    keys = {
        "schema_version",
        "machine",
        "regions",
        "max_frame_bytes",
        "forbid_heap_symbols",
    }
    if (
        set(spec) - keys
        or type(spec.get("schema_version")) is not int
        or spec["schema_version"] != 1
        or spec.get("machine") not in _MACHINES
    ):
        raise ValueError("invalid resource policy, machine or schema_version")
    if type(spec.get("forbid_heap_symbols", False)) is not bool:
        raise ValueError("forbid_heap_symbols must be boolean")
    if "max_frame_bytes" in spec:
        _number(spec["max_frame_bytes"], "max_frame_bytes")
    regions = spec.get("regions")
    if not isinstance(regions, list) or not 1 <= len(regions) <= 64:
        raise ValueError("expected 1..64 memory regions")
    allowed = {
        "name",
        "origin",
        "length_bytes",
        "limit_bytes",
        "max_growth_bytes",
    }
    names = set()
    for region in regions:
        if not isinstance(region, dict) or set(region) - allowed:
            raise ValueError(f"invalid region: {region}")
        name = region.get("name")
        if not isinstance(name, str) or not name.strip() or name in names:
            raise ValueError(f"missing or duplicate region name: {name}")
        names.add(name)
        start = region.get("origin")
        if isinstance(start, str) and re.fullmatch(
            r"0[xX][\da-fA-F]{1,8}", start
        ):
            start = int(start, 16)
        region["origin"] = _number(start, "origin")
        length = _number(region.get("length_bytes"), "length_bytes", 1)
        limit = _number(region.setdefault("limit_bytes", length), "limit_bytes")
        if length + start > _ADDRESS_END or limit > length:
            raise ValueError(f"{name}: invalid region end or limit")
        if "max_growth_bytes" in region:
            _number(region["max_growth_bytes"], "max_growth_bytes")
    ordered = sorted(regions, key=lambda r: r["origin"])
    for left, right in zip(ordered, ordered[1:]):
        if left["origin"] + left["length_bytes"] > right["origin"]:
            raise ValueError(
                f"overlapping regions: {left['name']}, {right['name']}"
            )
    return spec


def _within(data: bytes, offset: int, size: int) -> None:
    if offset + size > len(data):
        raise ValueError(f"truncated ELF at 0x{offset:x} + {size}")


@dataclasses.dataclass(frozen=True)
class _Load:
    vma: int
    lma: int
    memory: int
    stored: int


def _headers(data: bytes, machine: str) -> tuple[list, list]:
    _within(data, 0, _HEADER.size)
    (
        ident,
        kind,
        arch,
        version,
        _,
        ph,
        sh,
        _,
        ehsize,
        phsize,
        nph,
        shsize,
        nsh,
        _,
    ) = _HEADER.unpack_from(data)
    if (
        ident[:7] != b"\x7fELF\x01\x01\x01"
        or kind != 2
        or version != 1
        or arch != _MACHINES[machine]
        or ehsize != _HEADER.size
    ):
        raise ValueError(f"expected little-endian ELF32 ET_EXEC for {machine}")
    if (
        ph < ehsize
        or phsize != _PROGRAM.size
        or not 1 <= nph <= 4096
        or bool(sh) != bool(nsh)
        or (nsh and (shsize != _SECTION.size or sh < ehsize))
    ):
        raise ValueError("invalid or unsupported ELF tables")
    _within(data, ph, nph * phsize)
    _within(data, sh, nsh * shsize)
    loads = []
    for i in range(nph):
        pt, offset, va, pa, filesz, memsz, _, _ = _PROGRAM.unpack_from(
            data, ph + i * phsize
        )
        if pt != 1:  # PT_LOAD
            continue
        if (
            filesz > memsz
            or va + memsz > _ADDRESS_END
            or pa + filesz > _ADDRESS_END
        ):
            raise ValueError(f"invalid PT_LOAD {i} size or address")
        if filesz:
            _within(data, offset, filesz)
        if memsz:
            loads.append(_Load(va, pa, memsz, filesz))
    if not loads or not any(segment.stored for segment in loads):
        raise ValueError("missing loadable firmware bytes")
    sections = [_SECTION.unpack_from(data, sh + i * shsize) for i in range(nsh)]
    if len(loads) * len(sections) > 2000000:
        raise ValueError("oversized ELF segment/section matrix")
    for index, section in enumerate(sections):
        kind, flags, address, offset, size = section[1:6]
        if not flags & 2 or not size:
            continue
        nobits = kind == 8  # SHT_NOBITS, e.g. .bss
        if not nobits:
            _within(data, offset, size)
        if not any(
            part.vma <= address
            and address + size
            <= part.vma + (part.memory if nobits else part.stored)
            for part in loads
        ):
            raise ValueError(f"allocated section {index} outside PT_LOAD")
    return loads, sections


def _symbols(data: bytes, sections: list) -> tuple:
    """Read only defined function and object symbols from SHT_SYMTAB."""
    objects = []
    heap = set()
    count = 0
    scanned = 0
    for section in sections:
        if section[1] != 2:
            continue
        offset, size, link = section[4:7]
        if (
            section[9] != _SYMBOL.size
            or size % _SYMBOL.size
            or link >= len(sections)
            or sections[link][1] != 3
        ):
            raise ValueError("invalid ELF symbol table or string link")
        names, length = sections[link][4:6]
        _within(data, offset, size)
        _within(data, names, length)
        scanned += size // _SYMBOL.size
        if scanned > 500000:
            raise ValueError("oversized ELF symbol table")
        for pos in range(offset, offset + size, _SYMBOL.size):
            name, addr, nbytes, info, _, index = _SYMBOL.unpack_from(data, pos)
            if not index or index >= 0xFF00 or info & 15 not in (0, 1, 2):
                continue
            if index >= len(sections) or name >= length:
                raise ValueError("invalid ELF symbol reference")
            if not sections[index][2] & 2:  # SHF_ALLOC
                continue
            first = names + name
            last = data.find(b"\0", first, min(first + 4096, names + length))
            if last < 0:
                raise ValueError("invalid or oversized ELF symbol name")
            label = data[first:last].decode("utf-8", "replace")
            if not label:
                continue
            if info & 15 in (1, 2):
                count += 1
            if label.partition(".")[0] in _HEAP_NAMES:
                heap.add(label)
            if info & 15 == 1 and nbytes:
                objects.append((nbytes, label, addr))
    return count, sorted(heap), sorted(objects, reverse=True)


def _region(regions: list, start: int, length: int, label: str) -> str:
    for item in regions:
        origin = item["origin"]
        if origin <= start and start + length <= origin + item["length_bytes"]:
            return item["name"]
    raise ValueError(
        f"{label} [0x{start:08x}, 0x{start + length:08x}) "
        "outside one configured region"
    )


def _measure(regions: list, loads: list, objects: list) -> list:
    """Charge runtime memory and initialization images in address space."""
    spans = collections.defaultdict(list)
    for part in loads:
        for label, start, length in [
            ("VMA", part.vma, part.memory),
            ("LMA", part.lma, part.stored),
        ]:
            if length:
                bank = _region(regions, start, length, label)
                spans[bank].append((start, start + length, label))
    result = []
    for bank in regions:
        origin = bank["origin"]
        end = origin
        occupied = 0
        prior = {}
        ranges = sorted(spans[bank["name"]])
        for start, stop, label in ranges:
            if start < prior.get(label, 0):
                raise ValueError(
                    f"overlapping {label} ranges in {bank['name']}"
                )
            prior[label] = stop
            occupied += max(0, stop - max(start, end))
            end = max(end, stop)
        used = end - origin
        largest = []
        for size, name, addr in objects:
            if origin <= addr and addr + size <= end:
                largest.append({"symbol": name, "bytes": size, "address": addr})
                if len(largest) == 5:
                    break
        result.append(
            {
                **bank,
                "span_bytes": used,
                "occupied_bytes": occupied,
                "gap_bytes": used - occupied,
                "headroom_bytes": bank["limit_bytes"] - used,
                "largest_objects": largest,
            }
        )
    return result


def _image(path: pathlib.Path, spec: dict) -> dict:
    if path.stat().st_size > _MAX_FILE:
        raise ValueError(f"{path}: ELF exceeds 128 MiB")
    data = path.read_bytes()
    try:
        loads, sections = _headers(data, spec["machine"])
        count, heap, objects = _symbols(data, sections)
        regions = _measure(spec["regions"], loads, objects)
    except ValueError as error:
        raise ValueError(f"{path}: {error}") from error
    return {
        "path": str(path),
        "sha256": hashlib.sha256(data).hexdigest(),
        "machine": spec["machine"],
        "regions": regions,
        "loads": [dataclasses.asdict(item) for item in loads],
        "defined_symbols": count,
        "heap_symbols": heap,
    }


def _stack(
    paths: list[pathlib.Path], limit: int | None, findings: list
) -> dict:
    files = set()
    for path in paths:
        if path.is_dir():
            matches = {p.resolve() for p in path.rglob("*.su") if p.is_file()}
            if not matches:
                raise ValueError(f"no .su files under {path}")
            files.update(matches)
        elif path.is_file() and path.suffix == ".su":
            files.add(path.resolve())
        else:
            raise ValueError(f"expected a GCC .su file or directory: {path}")
    if not files:
        if limit is not None:
            raise ValueError("max_frame_bytes requires --stack-usage")
        return {"status": "NOT_RUN"}
    frames = []
    counts = collections.Counter()
    if sum(p.stat().st_size for p in files) > 32 * 1024 * 1024:
        raise ValueError("stack reports exceed 32 MiB")
    for path in sorted(files):
        text = path.read_text(encoding="utf-8-sig")
        for i, line in enumerate(text.splitlines(), 1):
            if not line.strip():
                continue
            match = re.fullmatch(
                r"(.+):(\d+):(\d+):([^\t]+)\t(\d+)\t"
                r"(static|dynamic(?:,bounded)?)(,ignoring_inline_asm)?",
                line,
            )
            if not match:
                raise ValueError(f"{path}:{i}: invalid GCC stack record")
            size = _number(int(match[5]), "stack frame")
            qualifier = match[6] + (match[7] or "")
            counts[qualifier] += 1
            frame = {
                "path": match[1],
                "line": int(match[2]),
                "function": match[4],
                "bytes": size,
                "qualifier": qualifier,
                "report": str(path),
            }
            frames.append(frame)
            if len(frames) > 100000:
                raise ValueError("too many stack frames")
            location = f"{match[1]}:{match[2]} {match[4]}"
            if limit is not None and size > limit:
                findings.append(
                    {
                        "rule": "RES003",
                        "severity": "error",
                        **frame,
                        "message": f"{location} 单帧 {size} B 超出预算 {size-limit} B",
                    }
                )
            if match[6] == "dynamic" or match[7]:
                findings.append(
                    {
                        "rule": "RES004",
                        "severity": "review",
                        **frame,
                        "message": f"{location} 栈上界需复核，GCC 标注 {qualifier}",
                    }
                )
    if not frames:
        raise ValueError("no GCC stack records")
    frames.sort(key=lambda frame: -frame["bytes"])
    return {
        "status": status(
            [f for f in findings if f["rule"] in ("RES003", "RES004")]
        ),
        "reports": len(files),
        "frames": len(frames),
        "qualifiers": dict(counts),
        "limit_bytes": limit,
        "largest_frames": frames[:10],
    }


def status(findings: list) -> str:
    """Use the same severity precedence as the source checker."""
    if any(item["severity"] == "error" for item in findings):
        return "FAIL"
    return "REVIEW" if findings else "PASS"


def inspect(
    elf: pathlib.Path,
    budget: pathlib.Path,
    baseline: pathlib.Path | None,
    stack_usage: list,
    strict: bool,
) -> dict:
    """Compare absolute bank high-water marks, growth and single-frame budgets."""
    if not elf or not budget:
        raise ValueError("provide both the final ELF and --budget")
    spec = _budget(budget)
    if not baseline and any("max_growth_bytes" in r for r in spec["regions"]):
        raise ValueError("max_growth_bytes requires --baseline")
    current = _image(elf, spec)
    previous = _image(baseline, spec) if baseline else None
    findings = []

    def problem(rule, message, **values):
        findings.append(
            {
                "rule": rule,
                "severity": "error",
                "path": str(elf),
                "message": message,
                **values,
            }
        )

    for i, row in enumerate(current["regions"]):
        name = row["name"]
        if row["headroom_bytes"] < 0:
            problem(
                "RES001",
                f"{name} 超出预算 {-row['headroom_bytes']} B",
                region=name,
                excess_bytes=-row["headroom_bytes"],
            )
        if previous:
            old = previous["regions"][i]["span_bytes"]
            growth = row["span_bytes"] - old
            row.update(baseline_bytes=old, growth_bytes=growth)
            limit = row.get("max_growth_bytes")
            if limit is not None and growth > limit:
                problem(
                    "RES002",
                    f"{name} 增长 {growth} B，允许 {limit} B",
                    region=name,
                    excess_bytes=growth - limit,
                )
    if spec.get("forbid_heap_symbols"):
        if not current["defined_symbols"]:
            raise ValueError("heap symbol check needs an unstripped .symtab")
        if current["heap_symbols"]:
            problem(
                "RES005",
                "发现堆相关定义 " + ", ".join(current["heap_symbols"]),
                symbols=current["heap_symbols"],
            )
    stack = _stack(stack_usage, spec.get("max_frame_bytes"), findings)
    return {
        "schema_version": 1,
        "command": "resources",
        "stage": "artifact",
        "status": status(findings),
        "strict": strict,
        "budget": str(budget),
        "policy": spec,
        "image": current,
        "stack": stack,
        "baseline": previous,
        "errors": [],
        "findings": findings,
        "limits": [
            "ELF32 PT_LOAD address spans, not flash packaging or live RAM",
            "symbol matching cannot exclude other allocators or LTO inlining",
            "GCC single frames only, no call chain, exception or MSP bound",
            "the caller must supply matching build artifacts",
        ],
        "not_run": ["compile", "link", "emulator", "hardware"],
    }


def check_kernel_heap(report: dict) -> None:
    """Compare a no-heap snapshot with kernel symbols, independent of libc."""
    image = report["image"]
    if not image["defined_symbols"]:
        raise ValueError("no-heap snapshot comparison needs .symtab")
    kernel = [
        name
        for name in image["heap_symbols"]
        if name.startswith(("rtos_heap_", "s_heap_buf"))
    ]
    if kernel and not report["policy"].get("forbid_heap_symbols"):
        report["findings"].append(
            {
                "rule": "RES006",
                "severity": "error",
                "path": image["path"],
                "message": "无堆宏快照与最终内核符号冲突 " + ", ".join(kernel),
                "symbols": kernel,
            }
        )
        report["status"] = "FAIL"


def render(data: dict) -> str:
    """Give a short per-region summary and actionable failure locations."""
    image = data["image"]
    lines = [f"{data['status']} ELF {image['machine']} {image['path']}"]
    for row in image["regions"]:
        line = (
            f"{row['name']} {row['span_bytes']}/{row['limit_bytes']} B "
            f"余量 {row['headroom_bytes']} B，空隙 {row['gap_bytes']} B"
        )
        if "growth_bytes" in row:
            line += f"，变化 {row['growth_bytes']:+d} B"
        lines.append(line)
        if row["largest_objects"]:
            lines.append(
                "  "
                + ", ".join(
                    f"{obj['symbol']} {obj['bytes']} B"
                    for obj in row["largest_objects"]
                )
            )
    stack = data["stack"]
    if stack["status"] != "NOT_RUN":
        peak = stack["largest_frames"][0]
        lines.append(
            f"GCC 单帧 {stack['frames']} 条，最大 {peak['function']} "
            f"{peak['bytes']} B，{stack['status']}"
        )
    else:
        lines.append("未检查 GCC 栈报告")
    for item in data["findings"]:
        lines.append(f"{item['rule']} {item['severity']} {item['message']}")
    return "\n".join(lines)
