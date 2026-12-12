"""Check deterministic heap business captures and pool DWT samples by configuration."""

import argparse
from collections import defaultdict
import json
from pathlib import Path
import re


TRACES = {
    "fixed": (384, "21896bc5"),
    "telemetry": (2304, "48324885"),
    "burst": (2304, "48324885"),
    "sessions": (1536, "7d04edc5"),
    "fragment": (1, "9e4aaf0d"),
}
OPERATIONS = ("alloc", "free", "miss")
RECOVERY = ("first_miss", "repeat_miss", "recovery_free", "retry_alloc", "final_free")
RECOVERY_COUNTS = dict(zip(RECOVERY, (1, 64, 1, 1, 1)))
REGIONS = {"axi": (0x24000000, 512 * 1024), "dtcm": (0x20000000, 128 * 1024)}
STAT_FIELDS = {"n", "sum", "min", "max", "ticks"}
DETAIL_OPERATIONS = {"empty": ("stamp",), "few": ("alloc", "free"), "fragment": RECOVERY}
DETAIL_COUNTS = {("empty", "stamp"): 1024, ("few", "alloc"): 1024, ("few", "free"): 1024,
                 **{("fragment", op): n for op, n in RECOVERY_COUNTS.items()}}
DETAIL_CASES = {"few", "fragment"}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def fields(tokens):
    result = {}
    for token in tokens:
        key, separator, value = token.partition("=")
        require(key and separator and value and key not in result, f"bad field {token}")
        result[key] = value
    return result


def matching(lines, prefix):
    return [(index, line) for index, line in enumerate(lines) if line.startswith(prefix)]


def configuration(lines, start, header):
    configs = matching(lines[:start], "H743HEAP|CONFIG|")
    if not configs:
        require(not matching(lines[:start], "H743|BOOT|"), "H743 heap configuration missing")
        require(header["hz"] == 168_000_000, "unidentified benchmark platform")
        return {"platform": "F446", "memory": "sram", "icache": "n/a", "dcache": "n/a",
                "opt": "unknown"}

    require(len(configs) == 1, "expected one H743 heap configuration")
    index, config_line = configs[0]
    config = fields(config_line.split("|")[2:])
    require(config["memory"] in REGIONS, "unknown arena region")
    require(config["icache"] in ("off", "on") and config["dcache"] in ("off", "on"),
            "unknown cache setting")
    require(re.fullmatch(r"O[0123sg]", config["opt"]) is not None, "unknown optimization")
    if "backend" in config:
        require(config["backend"] == header["backend"], "backend metadata mismatch")
    if "budget" in config:
        require(int(config["budget"]) == header["budget"], "arena budget metadata mismatch")
    if "arena" in config:
        arena = int(config["arena"], 16)
        base, size = REGIONS[config["memory"]]
        require(base <= arena and arena + header["budget"] <= base + size and arena % 32 == 0,
                "arena address falls outside configured memory or violates alignment")
    boot_records = matching(lines[:index], "H743|BOOT|")
    if boot_records:
        boot_index, boot_line = boot_records[-1]
        boot = fields(boot_line.split("|")[2:])
        require(int(boot["cpu_hz"]) == header["hz"], "CPU clock mismatch")
        layout_records = matching(lines[boot_index + 1:index], "H743|LAYOUT|")
        ready_records = matching(lines[boot_index + 1:index], "H743|READY|")
        require(len(layout_records) == len(ready_records) == 1
                and layout_records[0][0] < ready_records[0][0], "expected LAYOUT and then READY after BOOT")
        layout = fields(layout_records[0][1].split("|")[2:])
        for cache in ("icache", "dcache"):
            require(int(layout[cache]) == (config[cache] == "on"), f"{cache} mismatch")
    return {"platform": "H743", **config}


def statistics(record):
    require(record.keys() == STAT_FIELDS, "unexpected statistic fields")
    row = {key: int(value) for key, value in record.items()}
    n, low, high = (row[key] for key in ("n", "min", "max"))
    require(0 <= row["ticks"] <= n and 0 <= low <= high and n * low <= row["sum"] <= n * high,
            "invalid cycle statistics")
    require((n > 0 and low > 0) or not (low or high or row["sum"]), "inconsistent empty samples")
    return row


def pool(samples):
    n = sum(sample["n"] for sample in samples)
    return {
        "n": n,
        "sum": sum(sample["sum"] for sample in samples),
        "min": min((sample["min"] for sample in samples if sample["n"]), default=0),
        "max": max((sample["max"] for sample in samples if sample["n"]), default=0),
        "ticks": sum(sample["ticks"] for sample in samples),
    }


def continuous_growth(lines, header):
    records = matching(lines, "H7NH|GROWTH|")
    if header["backend"] != "native":
        require(not records, "unexpected libc growth records for the control allocator")
        return {}

    growth = {}
    previous = {"committed": 0, "high_water": 0, "calls": 0}
    for _, line in records:
        record = fields(line.split("|")[2:])
        stage = record.pop("stage")
        require(stage not in growth and record.keys() == previous.keys(), "bad libc growth record")
        snapshot = {key: int(value) for key, value in record.items()}
        require(0 <= snapshot["committed"] <= snapshot["high_water"] <= header["budget"] and
                snapshot["high_water"] >= previous["high_water"] and snapshot["calls"] >= previous["calls"],
                "inconsistent libc growth counters")
        growth[stage] = snapshot
        previous = snapshot

    require(tuple(growth) == ("before_trace", *TRACES), "incomplete libc growth records")
    require(growth["before_trace"]["committed"] < growth["fixed"]["committed"] and
            growth["before_trace"]["calls"] < growth["fixed"]["calls"], "no timed heap extension observed")
    return growth


def capture_window(path, prefix, raw):
    text = path.read_text(encoding="utf-8-sig")
    boot = text.rfind("H743|BOOT|")
    require(not raw or boot >= 0, "raw H743 capture has no BOOT record")
    # SWD may start the previous firmware. Its last UART line can be interrupted by reset.
    lines = (text[boot:] if boot >= 0 else text).splitlines()
    starts = matching(lines, f"{prefix}|START|")
    require(len(starts) == 1, f"expected one {prefix} start")
    start, start_line = starts[0]
    endings = matching(lines[start + 1:], f"{prefix}|DONE|")
    require(len(endings) == 1, f"expected one {prefix} completion after start")
    end = start + 1 + endings[0][0]
    start_fields = fields(start_line.split("|")[2:])
    header = {key: value if key == "backend" else int(value) for key, value in start_fields.items()}
    config = configuration(lines, start, header)
    require(header["hz"] > 0 and header["budget"] == 32768, "unexpected clock or arena budget")
    terminal = fields(endings[0][1].split("|")[2:])
    native_mode = matching(lines[:start], "H7NH|MODE|")
    if native_mode:
        require(prefix == "HIB" and config["platform"] == "H743" and header["backend"] in ("native", "current")
                and [line for _, line in native_mode] == ["H7NH|MODE|mode=continuous"],
                "invalid continuous benchmark mode")
        config["mode"] = "continuous"
        if terminal == {"status": "0", "checks": "5", "failures": "0"}:
            config["growth"] = continuous_growth(lines[:end], header)
    return header, config, [line for line in lines[start + 1:end] if line.startswith(f"{prefix}|")], terminal


def parse(path, raw=False):
    header, config, records, terminal = capture_window(path, "HIB", raw)
    case_count = header["cases"]
    require(case_count in (1, len(TRACES)), "unexpected case count")
    expected_cases = tuple(TRACES)[:case_count]
    cases, stats = {}, {}
    for line in records:
        parts = line.split("|")
        kind = parts[1]
        if kind == "CASE":
            state = parts[-1]
            record = fields(parts[2:-1])
            name = record.pop("case")
            require(name not in cases and state in ("PASS", "FAIL"), f"bad case record {name}")
            trace_hash = record.pop("input")
            cases[name] = {"state": state, "input": trace_hash,
                           **{key: int(value) for key, value in record.items()}}
        elif kind == "STAT":
            record = fields(parts[2:])
            key = (record.pop("case"), record.pop("op"))
            require(key not in stats, f"duplicate STAT {key}")
            stats[key] = statistics(record)
        else:
            raise ValueError(f"unexpected HIB record {line}")

    failures = [(name, case["line"]) for name, case in cases.items() if case["state"] == "FAIL"]
    require(not failures and terminal == {"status": "0", "checks": str(case_count), "failures": "0"},
            f"fixture failed, case/line={failures}, terminal={terminal}")
    require(tuple(cases) == expected_cases, "incomplete or unexpected case list")
    require(stats.keys() == {(case, op) for case in cases for op in OPERATIONS}, "missing operation stats")
    for name, case in cases.items():
        require((case["completed"], case["input"]) == TRACES[name], f"trace identity mismatch in {name}")
        capacity = (case["initial"], case["restored"])
        if config.get("mode") == "continuous":
            expected = header["budget"] - 8 if name == "fragment" else 0
            valid_capacity = capacity == (expected, expected)
        else:
            valid_capacity = 0 < capacity[0] == capacity[1] <= header["budget"]
        require(case["line"] == 0 and valid_capacity, f"capacity recovery failed in {name}")
        alloc, free, miss = (stats[name, op]["n"] for op in OPERATIONS)
        require(alloc + (name == "fragment") == free and case["retried"] <= miss,
                f"operation ledger mismatch in {name}")
        if name == "fragment":
            require((alloc, free, miss) == (1, 2, 65), "unexpected failure/recovery window")
    return {"file": str(path), "header": header, "config": config,
            "cases": cases, "stats": stats}


def parse_detail(path, raw=False):
    header, config, records, terminal = capture_window(path, "H7HD", raw)
    require(header["cases"] == len(DETAIL_CASES), "unexpected detail case count")
    stats, cases = {}, {}
    for line in records:
        parts = line.split("|")
        if parts[1] == "STAT":
            record = fields(parts[2:])
            key = (record.pop("case"), record.pop("op"))
            require(key not in stats, f"duplicate detail statistic {key}")
            stats[key] = statistics(record)
        elif parts[1] == "CASE":
            state = parts[-1]
            record = fields(parts[2:-1])
            name = record.pop("case")
            require(name not in cases and state == "PASS", f"detail case {name} failed: {line}")
            cases[name] = {key: int(value) for key, value in record.items()}
        else:
            raise ValueError(f"unexpected detail record {line}")
    require(terminal == {"status": "0", "checks": str(header["cases"]), "failures": "0"},
            f"detail fixture failed, terminal={terminal}")
    require(stats.keys() == {(case, op) for case, ops in DETAIL_OPERATIONS.items() for op in ops},
            "missing or unknown detail statistics")
    require(cases.keys() == DETAIL_CASES, "missing or unknown detail cases")
    for name, case in cases.items():
        require(case["line"] == 0 and 0 < case["initial"] == case["restored"] <= header["budget"],
                f"capacity recovery failed in detail {name}")
    require(all(stats[key]["n"] == n for key, n in DETAIL_COUNTS.items()), "unexpected detail counts")
    return {"file": str(path), "header": header, "config": config, "cases": cases, "stats": stats}


def with_units(stats, hz):
    n = stats["n"]
    cycles = {"mean": stats["sum"] / n, "min": stats["min"], "max": stats["max"]} if n else None
    return {"n": n, "sum_cycles": stats["sum"], "tick_crossings": stats["ticks"],
            "cycles": cycles,
            "us": {key: value * 1_000_000 / hz for key, value in cycles.items()} if cycles else None}


def rollup(cases, hz):
    calls = sum(row["total"]["n"] for row in cases)
    cycles = sum(row["total"]["sum_cycles"] for row in cases)
    completed = sum(row["total_completed"] for row in cases)
    return {"calls": calls, "cycles": cycles, "completed": completed,
            "misses": sum(row["ops"]["miss"]["n"] for row in cases),
            "retried": sum(row["total_retried"] for row in cases),
            "tick_crossings": sum(row["total"]["tick_crossings"] for row in cases),
            "cycles_per_api": cycles / calls, "us_per_api": cycles / calls * 1_000_000 / hz,
            "cycles_per_completed": cycles / completed,
            "us_per_completed": cycles / completed * 1_000_000 / hz}


def configurations(runs, repeats):
    groups = defaultdict(list)
    for run in runs:
        header, config = run["header"], run["config"]
        key = (config["platform"], header["backend"], config["memory"], config["icache"],
               config["dcache"], config["opt"], header["hz"], header["budget"],
               config.get("mode", "isolated"))
        groups[key].append(run)

    for key, captures in sorted(groups.items()):
        platform, backend, memory, icache, dcache, opt, hz, budget, mode = key
        require(repeats is None or len(captures) == repeats, f"expected {repeats} captures for {key}")
        reference = captures[0]["cases"]
        require(all(capture["cases"] == reference for capture in captures),
                f"case outcome changed across repetitions of {key}")
        counts = {op: stat["n"] for op, stat in captures[0]["stats"].items()}
        require(all({op: stat["n"] for op, stat in capture["stats"].items()} == counts
                    for capture in captures), f"operation counts changed across repetitions of {key}")
        yield {"platform": platform, "backend": backend, "memory": memory, "icache": icache,
               "dcache": dcache, "opt": opt, "hz": hz, "budget": budget, "mode": mode,
               "repeats": len(captures),
               "captures": [{"file": capture["file"], "arena": capture["config"].get("arena"),
                             **({"growth": capture["config"]["growth"]} if capture["config"].get("growth") else {})}
                            for capture in captures]}, captures


def aggregate(runs, repeats=None):
    output = []
    for group, captures in configurations(runs, repeats):
        hz = group["hz"]
        cases = []
        for name, case in captures[0]["cases"].items():
            stats = {op: pool([capture["stats"][name, op] for capture in captures])
                     for op in OPERATIONS}
            total = pool(list(stats.values()))
            completed = case["completed"] * len(captures)
            cases.append({"case": name, **case, "total_completed": completed,
                          "total_retried": case["retried"] * len(captures),
                          "ops": {op: with_units(stat, hz) for op, stat in stats.items()},
                          "total": with_units(total, hz),
                          "cycles_per_completed": total["sum"] / completed,
                          "us_per_completed": total["sum"] / completed * 1_000_000 / hz})

        output.append({**group, "cases": cases, "all_workloads": rollup(cases, hz),
                       "business_workloads": rollup([row for row in cases if row["case"] != "fragment"], hz)})
    return output


def aggregate_detail(runs, repeats=None):
    output = []
    for group, captures in configurations(runs, repeats):
        hz = group["hz"]
        cases = []
        for name, ops in DETAIL_OPERATIONS.items():
            stats = {op: pool([capture["stats"][name, op] for capture in captures]) for op in ops}
            total = pool(list(stats.values()))
            cycles_per_window = total["sum"] / group["repeats"]
            cases.append({"case": name, **captures[0]["cases"].get(name, {}),
                          "ops": {op: with_units(stat, hz) for op, stat in stats.items()},
                          "total": with_units(total, hz), "cycles_per_window": cycles_per_window,
                          "us_per_window": cycles_per_window * 1_000_000 / hz})
        output.append({**group, "cases": cases})
    return output


def measured(value, hz):
    return f"{value:.2f} ({value * 1_000_000 / hz:.3f})"


def label(group):
    mode = " / continuous" if group["mode"] == "continuous" else ""
    return (f'{group["backend"]} / {group["platform"]} {group["memory"]} / '
            f'I {group["icache"]}, D {group["dcache"]} / {group["opt"]}{mode}')


def operation_rows(groups):
    out = []
    for group in groups:
        for row in group["cases"]:
            for op, stat in row["ops"].items():
                times = " | ".join(measured(stat["cycles"][kind], group["hz"])
                                   for kind in ("min", "mean", "max")) if stat["n"] else "— | — | —"
                out.append(f'| {label(group)} | {row["case"]} | {op} | {stat["n"]} | '
                           f'{times} | {stat["tick_crossings"]} |')
    return out


def markdown(groups, details):
    out = ["计时单位为周期，括号内为微秒。`—` 表示该场景没有该类操作。", "",
           "| 配置 | 场景 | 复跑 | 分配成功均值 | 释放均值 | 分配失败均值 | 周期/API | 周期/完成项 |"
           " 失败调用 | 重试请求 | 初始连续 B | 跨 Tick |",
           "|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for group in groups:
        for row in group["cases"]:
            means = [measured(stat["cycles"]["mean"], group["hz"]) if stat["n"] else "—"
                     for stat in row["ops"].values()]
            capacity = row["initial"] or "—"
            out.append(f'| {label(group)} | {row["case"]} | {group["repeats"]} | '
                       + " | ".join(means) + " | "
                       + measured(row["total"]["cycles"]["mean"], group["hz"]) + " | "
                       + measured(row["cycles_per_completed"], group["hz"]) + " | "
                       f'{row["ops"]["miss"]["n"]} | {row["total_retried"]} | '
                       f'{capacity} | {row["total"]["tick_crossings"]} |')

    out += ["", "| 配置 | 汇总范围 | 完成项 | API 次数 | 全部计时周期 | 周期/API | 周期/完成项 |",
            "|---|---|---:|---:|---:|---:|---:|"]
    for group in groups:
        totals = [("全部场景", group["all_workloads"])]
        if group["all_workloads"] != group["business_workloads"]:
            totals.append(("常规业务", group["business_workloads"]))
        for scope, totals_row in totals:
            out.append(f'| {label(group)} | {scope} | {totals_row["completed"]} | {totals_row["calls"]} | '
                       f'{totals_row["cycles"]} | '
                       + measured(totals_row["cycles_per_api"], group["hz"]) + " | "
                       + measured(totals_row["cycles_per_completed"], group["hz"]) + " |")
    out += ["", "合计按实际 API 次数及完成项加权。常规业务排除合成碎片场景。碎片完成项包含"
            "第一次失败、64 次重复失败、两次释放和一次重试成功。布局、收尾及容量探测未计入。",
            "重试请求取夹具 `retried` 计数。定向碎片的失败和恢复用其专门窗口统计。",
            "计时保留 DWT 读数开销和跨 Tick 样本。", "",
            "| 配置 | 场景 | 操作 | 样本 | 最短 | 均值 | 最长 | 跨 Tick |",
            "|---|---|---|---:|---:|---:|---:|---:|"]
    out += operation_rows(groups)
    if details:
        out += ["", "## 独立定向复测", "",
                "定向测试独立于上面的业务回放，样本未计入业务平均。",
                "`empty/stamp` 记录空计时基线，表中数据保留计时开销。", "",
                "| 配置 | 复跑 | 碎片窗口均值 | 初始连续容量 B |",
                "|---|---:|---:|---:|"]
        for group in details:
            row = next(case for case in group["cases"] if case["case"] == "fragment")
            out.append(f'| {label(group)} | {group["repeats"]} | '
                       f'{measured(row["cycles_per_window"], group["hz"])} | {row["initial"]} |')
        out += ["",
                "| 配置 | 场景 | 操作 | 样本 | 最短 | 均值 | 最长 | 跨 Tick |",
                "|---|---|---|---:|---:|---:|---:|---:|"]
        out += operation_rows(details)
    return "\n".join(out) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="*", type=Path)
    parser.add_argument("--detail", nargs="+", type=Path, default=[], help="H7HD directed captures")
    parser.add_argument("--raw", action="store_true", help="require raw H743 BOOT and LAYOUT metadata")
    parser.add_argument("--require-repeats", type=int, help="required capture count per configuration")
    parser.add_argument("--json", type=Path)
    parser.add_argument("--markdown", type=Path)
    args = parser.parse_args()
    if args.require_repeats is not None and args.require_repeats < 1:
        parser.error("--require-repeats must be positive")
    inputs = args.logs + args.detail
    if not inputs:
        parser.error("provide HIB logs or H7HD --detail logs")
    if len({path.resolve() for path in inputs}) != len(inputs):
        parser.error("duplicate capture path")
    runs, detail_runs = [], []
    for paths, read, captures in ((args.logs, parse, runs), (args.detail, parse_detail, detail_runs)):
        for path in paths:
            try:
                captures.append(read(path, args.raw))
            except (OSError, KeyError, ValueError) as error:
                raise SystemExit(f"{path}: {error}") from error
    try:
        groups = aggregate(runs, args.require_repeats)
        details = aggregate_detail(detail_runs, args.require_repeats)
    except ValueError as error:
        raise SystemExit(str(error)) from error
    if args.json:
        args.json.write_text(json.dumps({"industry": groups, "detail": details}, indent=2) + "\n",
                             encoding="utf-8")
    table = markdown(groups, details)
    if args.markdown:
        args.markdown.write_text(table, encoding="utf-8")
    if not (args.json or args.markdown):
        print(table, end="")


if __name__ == "__main__":
    main()
