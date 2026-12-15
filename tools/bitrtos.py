#!/usr/bin/env python3
"""Read BitRTOS contracts and check C application sources, Python 3.9+."""
from __future__ import annotations

import argparse
import difflib
import json
import pathlib
import re
import sys

import bitrtos_contracts as contracts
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
    for line in text.splitlines():
        match = marker.match(line)
        if match:
            name = name or match[2]
            active = match[2] == name
            n = int(match[1])
            if active and n > 1000000:
                raise ValueError("unsupported line marker")
            if active and n > len(lines):
                lines.extend([""] * (n - 1 - len(lines)))
        elif active:
            lines.append(line)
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


def _lookup(entries: dict, name: str, config: dict) -> dict:
    if name not in entries:
        choices = difflib.get_close_matches(name, entries)
        raise ValueError(f"unknown symbol {name}, candidates: {choices}")
    row = entries[name]
    examples = []
    pattern = re.compile(r"\b" + re.escape(name) + r"\s*\(")
    for file in sorted((contracts.ROOT / "examples").glob("*.c")):
        lines = file.read_text(encoding="utf-8-sig").splitlines()
        for i, line in enumerate(lines, 1):
            if pattern.search(line):
                examples.append(f"examples/{file.name}:{i}")
    requirements = {}
    for rule in row.get("requires", []):
        key, _, value = rule.partition("=")
        requirements[rule] = (
            config[key] == int(value) if key in config else None
        )
    return {
        "entry": row,
        "text": contracts.sections(entries)[name],
        "requirements": requirements,
        "examples": examples,
    }


def _execute(args: argparse.Namespace) -> dict:
    index = contracts.read_json(contracts.INDEX)
    entries = contracts.validate(index)
    config = contracts.configuration(args.defines, args.define)
    data = {
        "schema_version": 1,
        "command": args.command,
        "status": "PASS",
        "symbols": len(entries),
        "contracts": index["contract_count"],
        "config": config,
        "snapshots": [str(p) for p in args.defines],
        "errors": [],
    }
    if args.command == "lookup":
        data.update(_lookup(entries, args.name, config))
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
            if (
                contracts.fingerprint(index["entries"])
                != index["reference_sha256"]
            ):
                raise ValueError(
                    "reference drift in API index, headers, manual or examples"
                )
        paths = (
            args.paths
            if args.command == "check"
            else [contracts.ROOT / "examples"]
        )
        roots = _roots(args.irq, config)
        data.update(
            usage.inspect_files(
                _sources(paths),
                entries,
                roots,
                config,
                set(args.transfer_queue),
            )
        )
        data["stage"] = "source"
        data["irq_entries"] = args.irq
        data["transfer_queues"] = args.transfer_queue
        data["source_modes"] = sorted(
            {
                "preprocessed" if p.suffix.lower() == ".i" else "raw"
                for p in paths
            }
        )
        data["limits"] = [
            "lexical calls, no full control flow or alias analysis",
            "raw source includes inactive branches",
            "no runtime priority or storage-lifetime proof",
        ]
        data["not_run"] = ["compile", "link", "emulator", "hardware"]
        data["strict"] = args.strict
        if any(f["severity"] == "error" for f in data["findings"]):
            data["status"] = "FAIL"
        elif data["findings"]:
            data["status"] = "REVIEW"
    return data


def _print(data: dict) -> None:
    if "entry" in data:
        entry = data["entry"]
        print(f"{entry['document']}#{entry['anchor']}")
        print(data["text"])
        print(f"声明 {entry['header']}")
        print(f"实现 {entry.get('implementation') or entry.get('provided_by')}")
        print("结构化约束", entry.get("contract", "未收录"))
        if data["requirements"]:
            print("配置要求", data["requirements"])
        if data["examples"]:
            print("示例", *data["examples"])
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
            f"{data['status']} source files={data['files']} "
            f"functions={data['functions']} findings={len(data['findings'])} "
            f"contracts={data['contracts']}/{data['symbols']}"
        )
        if data["other_apis"]:
            print("仅有文档或配置检查的调用", *data["other_apis"])


def main(argv: list[str] | None = None) -> int:
    """Return 0 for success, 1 for findings at threshold, 2 for input errors."""
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for name, text in [
        ("lookup", "按符号返回契约原文、约束、实现和示例行号"),
        ("list", "按名称前缀检索"),
        ("check", "检查应用源文件或目录"),
        ("verify", "核对参考版本、文档锚点和随附示例"),
    ]:
        sub = commands.add_parser(name, help=text)
        sub.add_argument("--json", action="store_true")
        sub.set_defaults(define=[], defines=[], irq=[], transfer_queue=[])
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
                help="GCC -dM -E 宏快照，可重复",
            )
        if name == "lookup":
            sub.add_argument("name")
        elif name == "list":
            sub.add_argument("prefix", nargs="?", default="")
            sub.add_argument("--checked", action="store_true")
        else:
            if name == "check":
                sub.add_argument("paths", type=pathlib.Path, nargs="+")
                sub.add_argument(
                    "--irq", action="append", metavar="NAME[:LOGICAL_PRIORITY]"
                )
                sub.add_argument(
                    "--transfer-queue",
                    action="append",
                    metavar="NAME",
                    help="成功发送即移交池块的队列",
                )
            sub.add_argument(
                "--strict", action="store_true", help="待复核也返回退出码 1"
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
