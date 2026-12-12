#!/usr/bin/env python3
"""Heuristic, read-only checks for direct RTOS calls in application C source."""
import argparse
from dataclasses import asdict, dataclass
import json
from pathlib import Path
import re
import sys


@dataclass(frozen=True)
class Finding:
    path: str
    line: int
    rule: str
    function: str
    api: str
    message: str


# Consume literals before looking at their contents. Retain a placeholder so a
# literal argument (e.g. timer name) does not disappear from the argument list.
TOKEN = re.compile(
    r"(?P<skip>^[ \t]*\#(?:\\\r?\n|[^\n])*|//(?:\\\r?\n|[^\n])*|/\*.*?\*/|\n|[^\S\n]+)"
    r"""|(?P<literal>"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')"""
    r"|\w+|->|==|!=|[^\s]", re.MULTILINE | re.DOTALL
)
PAIRS = {"(": ")", "[": "]", "{": "}"}
IRQ = re.compile(r"(?:_IRQHandler|_from_irq|_from_isr)$|^(?:SysTick|PendSV|SVC)_Handler$")
CHECK_RESULT = {
    "rtos_init", "rtos_start", "rtos_task_create", "rtos_task_create_static",
    "rtos_mutex_init", "rtos_sem_init", "rtos_event_init", "rtos_queue_init",
    "rtos_mempool_init", "rtos_mempool_init_indexed", "rtos_timer_create",
    "rtos_timer_init", "rtos_usb_init", "rtos_usb_cdc_init", "rtos_watchdog_init",
}
THREAD_ONLY = {
    "rtos_init", "rtos_start", "rtos_task_create", "rtos_task_create_static",
    "rtos_task_delete", "rtos_task_get_id", "rtos_task_check_exit",
    "rtos_task_yield", "rtos_task_delay", "rtos_task_delay_until", "rtos_task_notify_wait",
    "rtos_sched_suspend", "rtos_sched_resume", "rtos_mutex_take", "rtos_mutex_give",
}
# Zero-based timeout argument index. Nonliteral timeouts require review.
TIMEOUT = {"rtos_queue_send": 2, "rtos_queue_recv": 2, "rtos_sem_take": 1,
           "rtos_event_wait": 3, "rtos_mutex_take": 1, "rtos_task_notify_wait": 0,
           "rtos_task_delay": 0, "rtos_task_delay_until": 1}
RETAINED = {"rtos_task_create_static": (0, 1, 4), "rtos_task_create": (3,),
            "rtos_timer_create": (0, 1, 3), "rtos_mempool_init": (0, 1),
            "rtos_mempool_init_indexed": (0, 1), "rtos_queue_init": (0, 1),
            "rtos_mutex_init": (0,)}
MASK = {"RTOS_PORT_ENTER_CRITICAL": 1, "rtos_port_enter_critical": 1,
        "RTOS_PORT_EXIT_CRITICAL": -1, "rtos_port_exit_critical": -1,
        "RTOS_PORT_ENTER_LOCAL_CRITICAL": 1, "rtos_port_enter_local_critical": 1,
        "RTOS_PORT_EXIT_LOCAL_CRITICAL": -1, "rtos_port_exit_local_critical": -1}
SUSPEND = {"rtos_sched_suspend": 1, "rtos_sched_resume": -1}
ZERO = re.compile(r"(?:0[xX])?0+[uUlL]*")
# Ordinary tasks may block on a full timer command queue. ISR calls never wait.
TIMER_COMMAND = {"rtos_timer_start", "rtos_timer_start_at", "rtos_timer_stop",
                 "rtos_timer_change_period", "rtos_timer_delete"}


def tokenize(source):
    words, lines, pairs, stack = [], [], {}, []
    line = 1
    for match in TOKEN.finditer(source):
        item = match.group()
        if match.lastgroup != "skip":
            index = len(words)
            words.append("<literal>" if match.lastgroup == "literal" else item)
            lines.append(line)
            if item in PAIRS:
                stack.append(index)
            elif item in PAIRS.values():
                if not stack or PAIRS[words[stack[-1]]] != item:
                    raise ValueError(f"line {line}: mismatched delimiter {item}")
                start = stack.pop()
                pairs[start], pairs[index] = index, start
        line += item.count("\n")
    if stack:
        raise ValueError(f"line {lines[stack[-1]]}: unclosed delimiter")
    return words, lines, pairs


def arguments(words, pairs, opening):
    """Split around unparenthesized commas, including nested casts and calls."""
    start = cursor = opening + 1
    values = []
    while cursor < pairs[opening]:
        if words[cursor] == ",":
            values.append(words[start:cursor])
            start = cursor + 1
        if words[cursor] in PAIRS:
            cursor = pairs[cursor]
        cursor += 1
    values.append(words[start:cursor])
    return values


def simple_value(tokens):
    """Strip whole-expression parentheses and common type casts only."""
    while len(tokens) >= 3 and tokens[0] == "(":
        nesting = 0
        for index, token in enumerate(tokens):
            nesting += (token == "(") - (token == ")")
            if not nesting:
                break
        if index == len(tokens) - 1:
            tokens = tokens[1:-1]
        elif tokens[1:index] in (["uint32_t"], ["size_t"], ["rtos_tick_t"], ["void", "*"]):
            tokens = tokens[index + 1:]
        else:
            break
    return "".join(tokens)


def ignored(words, pairs, pos):
    if words[pairs[pos + 1] + 1:pairs[pos + 1] + 2] != [";"]:
        return False
    if words[pos - 3:pos] == ["(", "void", ")"]:
        pos -= 3
    if words[pos - 1] == ")":
        return words[pairs[pos - 1] - 1] in {"if", "for", "while"}
    return words[pos - 1] in {"{", "}", ";", ":", "else"}


def declaration(words, scope):
    """Track simple one-variable declarations, including block-scope shadowing."""
    declaration = " ".join(words)
    match = re.fullmatch(
        r"(?:(?:_Alignas|alignas) \( \w+ \) )?"
        r"(?P<qual>(?:(?:static|extern|const|volatile|register|auto) )*)"
        r"(?:\w+_t|int|char|short|long|bool|float|double|unsigned(?: int)?|struct \w+) "
        r"(?:\* )*(?P<name>[a-zA-Z_]\w*)"
        r"(?P<array>(?: \[ [^]]*\])*)(?: = .*)?", declaration)
    if match:
        local = not {"static", "extern"}.intersection(match["qual"].split())
        scope[match["name"]] = (local, bool(match["array"]))


def local_reference(tokens, scopes):
    value = simple_value(tokens)
    match = re.fullmatch(r"(&?)([A-Za-z_]\w*)(?:\[.*\])?", value)
    if match:
        address, name = match.groups()
        for scope in reversed(scopes):
            if name in scope:
                local, array = scope[name]
                if local and (address or (array and "[" not in value)):
                    return name
                break
    return None


def inspect_function(path, name, start, words, lines, pairs, irq):
    critical = suspended = 0
    scopes = [{}]
    statement = start + 1
    for pos in range(start + 1, pairs[start]):
        api = words[pos]
        if api == "{":
            scopes.append({})
        elif api == "}":
            scopes.pop()
        elif api == ";":
            declaration(words[statement:pos], scopes[-1])
        if api in ("{", "}", ";"):
            statement = pos + 1
            continue
        if words[pos + 1] != "(" or not api.startswith(("rtos_", "RTOS_PORT_")):
            continue
        critical = max(0, critical + MASK.get(api, 0))
        suspended = max(0, suspended + SUSPEND.get(api, 0))
        args = arguments(words, pairs, pos + 1)

        def finding(rule, message):
            return Finding(str(path), lines[pos], rule, name, api, message)

        if api in CHECK_RESULT and ignored(words, pairs, pos):
            yield finding("RTOS001", "检查创建或初始化结果，失败时停止发布对象")
        index = TIMEOUT.get(api)
        timeout = simple_value(args[index]) if index is not None and index < len(args) else None
        may_wait = timeout is not None and timeout != "RTOS_NO_WAIT" and not ZERO.fullmatch(timeout)
        target = simple_value(args[0]) if api in {"rtos_task_suspend", "rtos_task_delete"} else ""
        self_control = target in {"NULL", "rtos_task_get_current()"} or ZERO.fullmatch(target)
        if irq and (api in THREAD_ONLY or may_wait or self_control):
            yield finding("RTOS002", "检查中断上下文限制及是否显式使用 RTOS_NO_WAIT")
        if (critical or suspended) and (may_wait or self_control or (not irq and api in TIMER_COMMAND)):
            yield finding("RTOS003", "存在外层临界区或调度挂起，退出后再执行可能阻塞的操作")
        for index in RETAINED.get(api, ()):
            if index < len(args):
                variable = local_reference(args[index], scopes)
                if variable:
                    yield finding("RTOS004", f"检查局部变量 {variable} 是否覆盖全部引用的寿命")
        if api in {"rtos_task_create", "rtos_task_create_static"}:
            index = 1 if api == "rtos_task_create" else 2
            if index < len(args) and re.fullmatch(r"sizeof(?:\(\w+\)|\w+)",
                                                   simple_value(args[index])):
                yield finding("RTOS005", "任务栈容量以 32 位字计，sizeof 返回字节数")


def inspect_source(source, path="<memory>", irq_names=()):
    words, lines, pairs = tokenize(source)
    pos = 0
    while pos < len(words):
        if words[pos] == "{":
            if pos > 1 and words[pos - 1] == ")" and pairs[pos - 1] > 0:
                name = words[pairs[pos - 1] - 1]
                irq = bool(IRQ.search(name)) or name in irq_names
                yield from inspect_function(path, name, pos, words, lines, pairs, irq)
            pos = pairs[pos]
        pos += 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paths", nargs="+", type=Path, help="application .c files or directories")
    parser.add_argument("--irq", action="append", default=[], help="additional IRQ callback name")
    parser.add_argument("--json", action="store_true", help="emit one JSON object to stdout")
    args = parser.parse_args()
    files = set()
    findings, errors = [], []
    for path in args.paths:
        if path.is_dir():
            files.update(path.rglob("*.c"))
        elif path.is_file():
            files.add(path)
        else:
            errors.append(f"not found: {path}")
    if not files:
        errors.append("no C files selected")
    for path in sorted(files):
        try:
            findings.extend(inspect_source(path.read_text(encoding="utf-8-sig"), path, args.irq))
        except (OSError, ValueError) as exc:
            errors.append(f"{path}: {exc}")
    if args.json:
        print(json.dumps({"files": len(files), "findings": [asdict(item) for item in findings],
                          "errors": errors}, ensure_ascii=False))
    else:
        for item in findings:
            print(f"{item.path}:{item.line}: {item.rule} {item.function} {item.api} {item.message}")
        for error in errors:
            print(error, file=sys.stderr)
        print(f"files={len(files)} findings={len(findings)} errors={len(errors)}")
    return 2 if errors else int(bool(findings))


if __name__ == "__main__":
    sys.exit(main())
