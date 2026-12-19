#!/usr/bin/env python3
"""Check BitRTOS contracts, application code and build artifacts, Python 3.9+."""
from __future__ import annotations

import argparse
import difflib
import json
import pathlib
import re
import sys

import bitrtos_contracts as contracts
import bitrtos_diagnose as diagnostics
import bitrtos_resources as resources
import bitrtos_storage as storage
import bitrtos_usage as usage


def _roots(items: list[str], config: dict) -> dict:
    roots = {}
    for item in items:
        name, sep, level = item.partition(":")
        if not re.fullmatch(r"[a-zA-Z_]\w*", name) or name in roots:
            raise ValueError(f"invalid or repeated IRQ entry: {item}")
        urgent = False
        if sep:
            bits = config.get("RTOS_CONFIG_NVIC_PRIO_BITS")
            ceiling = config.get("RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY")
            if not bits or not ceiling:
                raise ValueError(
                    "IRQ priorities require NVIC width and ceiling"
                )
            priority = int(level)
            if not 0 <= priority < 1 << bits:
                raise ValueError(
                    "expected a logical priority, not an encoded byte"
                )
            urgent = priority << (8 - bits) < ceiling
        roots[name] = urgent
    return roots


def primary_source(text: str) -> str:
    """Read GCC -E line markers without opening any paths from the input."""
    marker = re.compile(r'^\s*#\s*(\d+)\s+"([^"]+)"')
    name = None
    active = False
    lines = []
    position = 0
    for line in text.splitlines():
        match = marker.match(line)
        if match:
            name = name or match[2]
            active = match[2] == name
            position = max(0, int(match[1]) - 1)
            if active and (position >= 1000000 or position < len(lines) - 1):
                raise ValueError("unsupported line marker")
        elif active:
            # GCC can surround several expansions within one C line by
            # repeated markers. Do not shift the rest of the source file.
            if position < len(lines):
                lines[position] += " " + line
            else:
                lines.extend([""] * (position - len(lines)))
                lines.append(line)
            position += 1
    if name is None:
        raise ValueError("expected GCC -E line markers in .i file, omit -P")
    return "\n".join(lines)


def _sources(paths: list[pathlib.Path]) -> dict:
    files = set()
    for path in paths:
        if path.is_dir():
            matches = {p.resolve() for p in path.rglob("*.c") if p.is_file()}
            if not matches:
                raise ValueError(f"no C sources in {path}")
            files.update(matches)
        elif path.is_file() and path.suffix.lower() in (".c", ".i"):
            files.add(path.resolve())
        else:
            raise ValueError(f"expected a C file or directory: {path}")
    sources = {}
    for path in sorted(files):
        text = path.read_text(encoding="utf-8-sig")
        if path.suffix.lower() == ".i":
            text = primary_source(text)
        sources[str(path)] = text
    return sources


def lookup(entries: dict, name: str, config: dict, lang: str = "zh") -> dict:
    """Return the chosen language without changing the canonical entry."""
    if name not in entries:
        choices = difflib.get_close_matches(name, entries)
        raise ValueError(f"unknown symbol {name}, candidates: {choices}")
    row = entries[name].copy()
    if lang == "en":
        path = contracts.API_EN.relative_to(contracts.ROOT)
        row["document"] = path.as_posix()
    examples = []
    pattern = re.compile(r"\b" + re.escape(name) + r"\s*\(")
    for file in sorted((contracts.ROOT / "examples").glob("*.c")):
        lines = file.read_text(encoding="utf-8-sig").splitlines()
        for i, line in enumerate(lines, 1):
            if pattern.search(line):
                examples.append(f"examples/{file.name}:{i}")
    requirements = {}
    for rule in row.get("requires", []) + row.get("effective_when", []):
        key, _, value = rule.partition("=")
        requirements[rule] = (
            config[key] == int(value) if key in config else None
        )
    return {
        "entry": row,
        "text": contracts.sections(entries, lang)[name],
        "requirements": requirements,
        "parameter_limits": storage.limits(row.get("contract", {}), config),
        "examples": examples,
    }


def inspect_sources(
    sources: dict[str, str],
    entries: dict,
    config: dict,
    irq: list[str],
    transfer_queues: list[str],
    require_capacity: bool,
) -> dict:
    """Check one target's named C units after handling GCC line markers."""
    result = usage.inspect_files(
        sources,
        entries,
        _roots(irq, config),
        config,
        set(transfer_queues),
        require_capacity=require_capacity,
    )
    result["stage"] = "source"
    result["irq_entries"] = irq
    result["transfer_queues"] = transfer_queues
    result["source_modes"] = sorted({
        "preprocessed" if name.lower().endswith(".i") else "raw"
        for name in sources
    })
    result["limits"] = [
        "lexical calls, no full control flow or alias analysis",
        "raw source includes inactive branches",
        "no runtime priority or storage-lifetime proof",
    ]
    result["not_run"] = ["compile", "link", "emulator", "hardware"]
    result["status"] = resources.status(result["findings"])
    return result


def _execute(args: argparse.Namespace) -> dict:
    if args.command == "diagnose":
        return diagnostics.diagnose(args.log, args.budget_us)
    artifact = None
    if args.command == "resources" or (
        args.command == "check"
        and any((args.elf, args.budget, args.baseline, args.stack_usage))
    ):
        artifact = resources.inspect(
            args.elf, args.budget, args.baseline, args.stack_usage, args.strict
        )
        if args.command == "resources":
            return artifact
    index = contracts.read_json(contracts.INDEX)
    entries = contracts.validate(index)
    config = contracts.configuration(args.defines, args.define)
    if artifact and args.defines:
        machine = (
            "riscv"
            if "__riscv" in config
            else "xtensa"
            if "__XTENSA__" in config
            else "arm"
        )
        if artifact["image"]["machine"] != machine:
            raise ValueError(f"macro snapshots target {machine}, ELF differs")
        if config["RTOS_CONFIG_USE_HEAP"] == 0:
            resources.check_kernel_heap(artifact)
    data = {
        "schema_version": 1,
        "command": args.command,
        "status": "PASS",
        "symbols": len(entries),
        "contracts": index["contract_count"],
        "coverage": {
            kind: sum(e["classification"] == kind for e in entries.values())
            for kind in contracts.CONTRACT_CLASSES
        },
        "config": config,
        "snapshots": [str(p) for p in args.defines],
        "errors": [],
    }
    if args.command == "lookup":
        data.update(lookup(entries, args.name, config, args.lang))
    elif args.command == "list":
        data["matches"] = [
            name
            for name, entry in entries.items()
            if name.startswith(args.prefix)
            and (not args.checked or "contract" in entry)
        ]
    else:
        if args.command == "verify":
            contracts.sections(entries)
            contracts.sections(entries, "en")
            contracts.verify_fingerprint(index)
        paths = (
            args.paths
            if args.command == "check"
            else [contracts.ROOT / "examples"]
        )
        data.update(
            inspect_sources(
                _sources(paths),
                entries,
                config,
                args.irq,
                args.transfer_queue,
                args.require_capacity,
            )
        )
        data["strict"] = args.strict
        if artifact:
            data["source_status"] = data["status"]
            data["resources"] = artifact
            data["stage"] = "source+artifact"
            data["status"] = resources.status(
                data["findings"] + artifact["findings"]
            )
    return data


def _print(data: dict) -> None:
    if data["command"] == "diagnose":
        print(diagnostics.render(data))
    elif data["command"] == "resources":
        print(resources.render(data))
    elif "entry" in data:
        entry = data["entry"]
        print(f"{entry['document']}#{entry['anchor']}")
        print(data["text"])
        english = entry["document"] == "docs/en/api.md"
        print("Declaration" if english else "声明", entry["header"])
        print(
            "Implementation" if english else "实现",
            entry.get("implementation") or entry.get("provided_by"),
        )
        print(
            "Constraints" if english else "结构化约束",
            entry.get("contract", "unlisted" if english else "未收录"),
        )
        if data["requirements"]:
            print("Configuration" if english else "配置要求", data["requirements"])
        if data["parameter_limits"]:
            print(
                "Parameter limits" if english else "可检查的参数范围",
                data["parameter_limits"],
            )
        if data["examples"]:
            print("Examples" if english else "示例", *data["examples"])
    elif "matches" in data:
        print("\n".join(data["matches"]))
    else:
        for item in data["findings"]:
            path = " -> ".join([*item["chain"], item["api"]])
            print(
                f"{item['path']}:{item['line']} {item['severity']} "
                f"{item['rule']} {path} {item['message']} {item['document']}"
            )
        print(
            f"{data.get('source_status', data['status'])} source files={data['files']} "
            f"functions={data['functions']} findings={len(data['findings'])} "
            f"contracts={data['contracts']}/{data['symbols']}"
        )
        if data["other_apis"]:
            print("仅有文档或配置检查的调用", *data["other_apis"])
        for row in data["capacities"]:
            if row["status"] == "UNRESOLVED":
                print(
                    f"{row['path']}:{row['line']} 容量未知 "
                    f"{row['api']} {row['buffer']}"
                )
        if "resources" in data:
            print(resources.render(data["resources"]))
            print(data["status"], data["stage"])


def main(argv: list[str] | None = None) -> int:
    """Return 0 for success, 1 for findings at threshold, 2 for input errors."""
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for name, english, chinese in [
        ("lookup", "Read a contract and examples (--lang en)",
         "按符号返回契约原文、约束、实现和示例行号"),
        ("list", "List symbols by prefix", "按名称前缀检索"),
        ("check", "Check application sources", "检查应用源文件或目录"),
        ("verify", "Verify both references and shipped examples",
         "核对参考版本、双语文档锚点和随附示例"),
        ("resources", "Check ELF regions, growth, heap and stack frames",
         "检查已链接 ELF 分区、增长、堆符号和 GCC 单帧栈预算"),
        ("diagnose", "Inspect a BD1 trace for latency and critical sections",
         "分析一份 BD1 诊断窗口的临界区和业务时延"),
    ]:
        text = f"{english} / {chinese}"
        sub = commands.add_parser(name, help=text, description=text)
        sub.add_argument("--json", action="store_true")
        sub.set_defaults(
            define=[],
            defines=[],
            irq=[],
            transfer_queue=[],
            require_capacity=False,
        )
        if name in ("check", "lookup"):
            sub.add_argument(
                "-D",
                dest="define",
                action="append",
                metavar="RTOS_CONFIG_KEY=VALUE",
            )
            sub.add_argument(
                "--defines",
                type=pathlib.Path,
                action="append",
                help="GCC -dM -E macro dump, repeatable / 宏快照，可重复",
            )
        if name == "lookup":
            sub.add_argument("name")
            sub.add_argument(
                "--lang", choices=("zh", "en"), default="zh",
                help="API reference language / 契约语言 (default: zh)",
            )
        elif name == "list":
            sub.add_argument("prefix", nargs="?", default="")
            sub.add_argument("--checked", action="store_true")
        else:
            if name in ("check", "resources"):
                sub.add_argument(
                    "elf" if name == "resources" else "--elf",
                    type=pathlib.Path,
                    help="Linked little-endian ELF32 / 最终链接的 32 位小端 ELF",
                )
                sub.add_argument(
                    "--budget", type=pathlib.Path,
                    help="Memory budget JSON / 目标存储区域和资源上限 JSON",
                )
                sub.add_argument(
                    "--baseline", type=pathlib.Path,
                    help="Baseline ELF for this target / 同一目标的基线 ELF",
                )
                sub.add_argument(
                    "--stack-usage",
                    type=pathlib.Path,
                    action="append",
                    default=[],
                    help="GCC .su file or folder, repeatable / 文件或目录，可重复",
                )
            if name == "diagnose":
                sub.add_argument("log", type=pathlib.Path)
                sub.add_argument(
                    "--budget-us", type=int,
                    help="Latency budget in positive microseconds / 业务链预算，正整数微秒",
                )
            if name == "check":
                sub.add_argument("paths", type=pathlib.Path, nargs="+")
                sub.add_argument(
                    "--require-capacity",
                    action="store_true",
                    help="Fail on unknown buffer sizes / 无法核对缓冲区容量时也判为失败",
                )
                sub.add_argument(
                    "--irq", action="append", metavar="NAME[:LOGICAL_PRIORITY]"
                )
                sub.add_argument(
                    "--transfer-queue",
                    action="append",
                    metavar="NAME",
                    help="Transfer a pool block on send / 成功发送即移交池块的队列",
                )
            sub.add_argument(
                "--strict", action="store_true",
                help="Exit 1 for review findings too / 待复核也返回退出码 1",
            )
    args = parser.parse_args(argv)
    try:
        data = _execute(args)
    except (
        OSError,
        ValueError,
        KeyError,
        IndexError,
        TypeError,
        AttributeError,
        RecursionError,
    ) as error:
        data = {
            "schema_version": 1,
            "status": "ERROR",
            "command": args.command,
            "errors": [str(error)],
            "findings": [],
        }
    if args.json:
        print(json.dumps(data, ensure_ascii=False))
    elif data["errors"]:
        print(data["errors"][0], file=sys.stderr)
    else:
        _print(data)
    if data["errors"]:
        return 2
    return int(
        data["status"] == "FAIL" or (data["status"] == "REVIEW" and args.strict)
    )


if __name__ == "__main__":
    if sys.stdout.encoding:
        sys.stdout.reconfigure(encoding="utf-8")
    raise SystemExit(main())
