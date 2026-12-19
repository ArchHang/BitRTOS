"""Decode one frozen BitRTOS BD1 capture. No device access or dependencies."""

from __future__ import annotations

import pathlib
import re

_U32 = (1 << 32) - 1
_CLOCKS = ("tick", "dwt", "ccount", "bsp")
_MASKS = ("primask", "basepri", "mie_inverted", "intlevel")
_STATES = ("short", "coarse", "match", "stalled", "drift", "range", "changed")
_PHASES = ("", "begin", "irq", "publish", "take", "done")
_NAMES = {
    "begin": "请求发起",
    "irq": "进入中断",
    "publish": "发布",
    "take": "取走",
    "done": "提交",
}
_HINTS = {
    "CLOCK_SHORT": "不足较慢时基的 8 个单位，延长观察后再换算。",
    "CLOCK_COARSE": "只有 Tick，临界区耗时和亚 Tick 延迟不可用。",
    "CLOCK_STALLED": "两路时基中一路未前进，核对计数使能、休眠及中断屏蔽。",
    "CLOCK_DRIFT": "计数与 Tick 不一致，核对频率声明、重装节拍和停钟。",
    "CLOCK_RANGE": "计数超出可信范围，请缩短窗口。",
    "CLOCK_CHANGED": "计数器使能或时钟声明已变化，固定时钟后重新采集。",
    "LOST": "窗口内有记录被覆盖或拒绝，先缩小采集范围或增加容量。",
    "EMPTY": "未观察到业务标记，检查触发条件、插桩和采样起止点。",
    "CRITICAL": "外层临界区超过阈值，检查所列入口和更高优先级抢占。",
    "ORDER": "阶段重复、逆序或失败后仍有标记，核对抢占和请求编号复用。",
    "GAP": "阶段缺失，检查窗口截断、记录丢失和插桩覆盖。",
    "NO_PUBLISH": "未观察到发布，检查上游触发、中断路径和窗口结束点。",
    "NO_TAKE": "发布后未观察到取走，核对消费者就绪状态及队列积压。",
    "NO_DONE": "取走后未观察到提交，核对锁、外设完成、错误分支和窗口结束点。",
    "REJECTED": "发布返回错误，核对返回码和背压策略。",
    "ERROR_STAGE": "某阶段返回错误，沿该请求的错误处理路径检查。",
    "BUDGET": "已观测链路超过预算，先检查最长相邻阶段及相关临界区。",
}


def _require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError("BD1 " + message)


def _fields(row: str, tag: str, names: str) -> dict:
    keys = names.split()
    prefix, kind, *raw = row.split("|")
    _require(prefix == "BD1" and kind == tag, f"应为 {tag} 帧")
    _require(len(raw) == len(keys), f"{tag} 帧字段数错误")
    result = {}
    for key, word in zip(keys, raw):
        if key == "file":
            _require(word.isprintable() and bool(word), "文件名非法")
            result[key] = word
            continue
        _require(bool(re.fullmatch("[0-9]{1,10}", word)), f"{key} 格式错误")
        value = int(word)
        _require(value <= _U32, f"{key} 超出 uint32")
        result[key] = value
    return result


def _frames(data: bytes) -> list[str]:
    """Allow unrelated UART lines, reject torn, joined or repeated captures."""
    _require(len(data) <= 1048576, "一次只读取不超过 1 MiB 的单窗口日志")
    rows = []
    checksum = 2166136261
    for raw in data.removeprefix(b"\xef\xbb\xbf").splitlines():
        if b"BD1|" not in raw:
            continue
        _require(raw.startswith(b"BD1|") and len(raw) <= 222, "帧边界错误")
        rows.append(raw.decode("utf-8"))
        _require(len(rows) <= 260, "记录过多或存在多个窗口")
        if not raw.startswith(b"BD1|Z|"):
            for byte in raw:
                checksum = (checksum ^ byte) * 16777619 & _U32
    _require(len(rows) >= 4, "缺少完整窗口")
    tail = _fields(rows[-1], "Z", "session checksum")
    _require(checksum == tail["checksum"], "校验失败，请重新采集原始输出")
    return rows


def _elapsed(end: int, begin: int) -> int:
    return (end - begin) & _U32


def _clock(header: dict) -> str:
    """Independently check the firmware classification using integer ratios."""
    counts = _elapsed(header["end"], header["start"])
    ticks = _elapsed(header["end_tick"], header["start_tick"])
    hz = header["hz"]
    rate = header["tick_hz"]
    _require(hz > 0 and rate > 0, "时钟频率为零")
    if header["source"] == 0:
        _require(counts == ticks and hz == rate and header["limit"] == 0,
                 "Tick 声明矛盾")
    if header["state"] == 6:
        return "changed"
    observed = counts * rate
    expected = ticks * hz
    if max(ticks, counts) > _U32 // 2 or expected > (_U32 // 2) * rate:
        return "range"
    if header["source"] == 0:
        return "coarse"
    unit = max(hz, rate)
    if not ticks and observed >= 8 * unit or not counts and expected >= 8 * unit:
        return "stalled"
    if expected < 8 * unit:
        return "short"
    if abs(observed - expected) > 2 * unit + expected // 50:
        return "drift"
    return "match"


def _request(events: list[dict], header: dict, critical: dict,
             budget_us: int | None) -> dict:
    """Group by flow and sequence. Never join mismatched or failed requests."""
    phases = [event["stage"] for event in events]
    first = events[0]
    request = {
        "flow": first["flow"], "sequence": first["sequence"],
        "events": events, "segments": [], "findings": [],
        "observed_us": None, "longest": None,
    }
    findings = request["findings"]
    if (phases != sorted(set(phases), key=_PHASES.index)
            or any(event["status"] for event in events[:-1])):
        findings.append("ORDER")
        return request
    if ("take" in phases and "publish" not in phases
            or "done" in phases and "take" not in phases):
        findings.append("GAP")
        return request
    last = events[-1]
    if last["status"]:
        code = "REJECTED" if phases[-1] == "publish" else "ERROR_STAGE"
        findings.append(code)
    elif phases[-1] != "done":
        findings.append({"publish": "NO_TAKE", "take": "NO_DONE"}.get(
            phases[-1], "NO_PUBLISH"))
    precise = header["clock"] == "match"
    coarse = header["clock"] == "coarse"
    hz = header["hz"]
    for left, right in zip(events, events[1:]):
        begin = _elapsed(left["stamp"], header["start"])
        end = _elapsed(right["stamp"], header["start"])
        duration = _elapsed(right["stamp"], left["stamp"])
        overlap = []
        if precise:
            for kind, stats in critical.items():
                start = _elapsed(stats["start"], header["start"])
                if max(start, begin) < min(start + stats["maximum"], end):
                    overlap.append(kind)
        request["segments"].append({
            "from": left["stage"], "to": right["stage"],
            "counts": duration, "overlapping_maxima": overlap,
            "ticks": _elapsed(right["tick"], left["tick"]),
            "us": duration * 1000000 // hz if precise else None,
        })
    if not request["segments"] or not (precise or coarse):
        return request
    total = _elapsed(last["stamp"], first["stamp"])
    request["observed_ticks"] = _elapsed(last["tick"], first["tick"])
    if precise:
        request["observed_us"] = total * 1000000 // hz
        peak = max(request["segments"], key=lambda part: part["counts"])
        if peak["counts"]:
            request["longest"] = [peak["from"], peak["to"]]
        if budget_us is not None and total * 1000000 > budget_us * hz:
            findings.append("BUDGET")
    return request


def diagnose(path: pathlib.Path, budget_us: int | None = None) -> dict:
    """Read one BD1 window. Raise ValueError on invalid data or budget."""
    with path.open("rb") as stream:
        return diagnose_bytes(stream.read(1048577), budget_us)


def diagnose_bytes(data: bytes, budget_us: int | None = None) -> dict:
    """Decode one in-memory BD1 capture with the same checks as a UART log."""
    _require(budget_us is None or budget_us > 0, "预算必须为正整数微秒")
    rows = _frames(data)
    header = _fields(
        rows[0], "B", "session source hz tick_hz start start_tick end end_tick "
        "state limit total overwritten rejected mask")
    tail = _fields(rows[-1], "Z", "session checksum")
    _require(tail["session"] == header["session"] != 0, "窗口不一致")
    _require(header["source"] < 4 and header["mask"] < 4, "未知端口")
    _require(header["state"] < len(_STATES), "未知时钟状态")
    _require(header["total"] - header["overwritten"] == len(rows) - 4,
             "业务记录数不符")
    _require(not header["overwritten"] or len(rows) > 4, "覆盖后环为空")
    _require(not header["rejected"] or header["total"] == _U32,
             "记录序号未耗尽")
    header["clock"] = _clock(header)
    _require(header["clock"] == _STATES[header["state"]], "时钟判定不符")
    header["source_name"] = _CLOCKS[header["source"]]
    header["mask_name"] = _MASKS[header["mask"]]
    precise = header["clock"] == "match"
    warnings = []
    if not precise:
        warnings.append("CLOCK_" + header["clock"].upper())
    if header["overwritten"] or header["rejected"]:
        warnings.append("LOST")
    if len(rows) == 4:
        warnings.append("EMPTY")
    critical = {}
    span = _elapsed(header["end"], header["start"])
    for kind, tag, row in zip(("global", "local"), "GL", rows[1:3]):
        item = _fields(
            row, tag, "count over_limit pre_masked maximum start line "
            "saved_mask primask depth task_id epoch irq file")
        _require(item["count"] >= max(item["over_limit"], item["pre_masked"]),
                 "临界区次数矛盾")
        valid = precise and bool(item["count"])
        item["maximum_us"] = None
        if valid:
            end = _elapsed(item["start"], header["start"]) + item["maximum"]
            _require(end <= span and item["depth"] > 0, "临界区超出窗口")
            limit = header["limit"]
            exceeded = bool(limit and item["maximum"] > limit)
            _require(bool(item["over_limit"]) == exceeded, "超限统计矛盾")
            item["maximum_us"] = item["maximum"] * 1000000 // header["hz"]
            if exceeded:
                warnings.append("CRITICAL")
        critical[kind] = item
    groups = {}
    offset = 0
    for index, row in enumerate(rows[3:-1], header["overwritten"] + 1):
        event = _fields(row, "E", "index flow sequence stage status stamp tick "
                        "task_id epoch irq")
        _require(event["index"] == index, "帧丢失、重复或乱序")
        _require(0 < event["flow"] <= 65535 and 1 <= event["stage"] <= 5
                 and event["status"] <= 10, "非法事件")
        _require(event["epoch"] <= 65535 and event["irq"] <= 65535
                 and (event["stage"] != 2 or event["irq"]), "事件上下文矛盾")
        if header["clock"] == "coarse":
            _require(event["tick"] == event["stamp"], "Tick 记录矛盾")
        if precise or header["clock"] == "coarse":
            current = _elapsed(event["stamp"], header["start"])
            _require(offset <= current <= span, "时间戳逆序或跨越窗口")
            offset = current
        event["stage"] = _PHASES[event["stage"]]
        event["status"] = -event["status"]
        key = event["flow"], event["sequence"]
        groups.setdefault(key, []).append(event)
    requests = []
    for events in groups.values():
        request = _request(events, header, critical, budget_us)
        requests.append(request)
        warnings.extend(request["findings"])
    return {
        "schema_version": 1, "command": "diagnose",
        "status": "REVIEW" if warnings else "PASS", "errors": [],
        "header": header, "critical": critical, "budget_us": budget_us,
        "requests": requests,
        "findings": [{"code": key, "hint": _HINTS[key]}
                     for key in dict.fromkeys(warnings)],
    }


def render(data: dict) -> str:
    """Summarize the same verified values and uncertainty as JSON."""
    head = data["header"]
    lines = [
        f"{data['status']} 窗口 {head['session']}  {head['source_name']} "
        f"{head['hz']} Hz  {head['clock']}  {head['mask_name']}",
        f"共 {head['total']} 条，覆盖 {head['overwritten']}，"
        f"拒绝 {head['rejected']}",
    ]
    for name, item in data["critical"].items():
        text = (f"{name}  共 {item['count']} 次，"
                f"进入前已有屏蔽 {item['pre_masked']} 次")
        if item["maximum_us"] is not None:
            text += (f"，最长 {item['maximum_us']} μs，"
                     f"超限 {item['over_limit']} 次，"
                     f"{item['file']}:{item['line']} 深度 {item['depth']} "
                     f"任务 {item['epoch']}/{item['task_id']} "
                     f"异常号 {item['irq']} 原屏蔽 {item['saved_mask']:#x} "
                     f"PRIMASK {item['primask']}")
        lines.append(text)
    for request in data["requests"]:
        labels = " ".join(request["findings"]) or "OK"
        lines.append(f"业务 {request['flow']}/{request['sequence']}  {labels}")
        for part in request["segments"]:
            duration = "时间不可判定"
            if part["us"] is not None:
                duration = f"{part['us']} μs"
            elif head["clock"] == "coarse":
                duration = f"{part['ticks']} Tick"
            start = _NAMES[part["from"]]
            text = f"  {start} → {_NAMES[part['to']]}  {duration}"
            for kind in part["overlapping_maxima"]:
                text += f"  与 {kind} 最长区间重叠"
            lines.append(text)
        for event in request["events"]:
            if event["status"]:
                lines.append(f"  {_NAMES[event['stage']]}返回 {event['status']}")
    for finding in data["findings"]:
        lines.append(f"{finding['code']}  {finding['hint']}")
    return "\n".join(lines)
