"""Conservative application checks for direct C calls and small wrappers.

Work on explicit translation units. No project code or preprocessor is run.
A finding is evidence at one site, not a whole-program safety proof.
"""
from __future__ import annotations

import collections
import dataclasses
import re

import bitrtos_contracts as contracts
import bitrtos_storage as storage


@dataclasses.dataclass(frozen=True)
class Finding:
    """An actionable location and one representative path to it."""

    path: str
    line: int
    rule: str
    function: str
    api: str
    message: str
    severity: str = "error"
    chain: tuple[str, ...] = ()
    document: str = ""


@dataclasses.dataclass
class _Call:
    pos: int
    api: str
    args: list
    masked: bool
    ignored: bool
    locals: list[str]


@dataclasses.dataclass
class _Function:
    path: str
    name: str
    local: bool
    params: list[str]
    words: list[str]
    lines: list[int]
    pairs: dict
    calls: list[_Call]
    end: int


# Consume literals before looking at their contents. Retain a placeholder so a
# literal argument (e.g. timer name) does not disappear from the argument list.
TOKEN = re.compile(
    r"(?P<skip>^[ \t]*\#(?:\\\r?\n|[^\n])*"
    r"|//(?:\\\r?\n|[^\n])*|/\*.*?\*/|\n|[^\S\n]+)"
    r"""|(?P<literal>"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')"""
    r"|\w+|->|==|!=|[^\s]",
    re.MULTILINE | re.DOTALL,
)
PAIRS = {"(": ")", "[": "]", "{": "}"}
IRQ = re.compile(
    r"(?:_IRQHandler|_from_irq|_from_isr)$|^(?:SysTick|PendSV|SVC)_Handler$"
    r"|^rtos_esp_irq_handler$"
)
_FAULTS = {
    "NMI_Handler",
    "HardFault_Handler",
    "MemManage_Handler",
    "BusFault_Handler",
    "UsageFault_Handler",
    "SecureFault_Handler",
}
MASK = {
    "rtos_diag_lock": 1,
    "rtos_diag_unlock": -1,
    "RTOS_PORT_DISABLE_INTERRUPTS": 1,
    "RTOS_PORT_ENABLE_INTERRUPTS": -1,
    "rtos_port_disable_interrupts": 1,
    "rtos_port_enable_interrupts": -1,
    "__disable_irq": 1,
    "__enable_irq": -1,
    "RTOS_PORT_ENTER_CRITICAL": 1,
    "rtos_port_enter_critical": 1,
    "RTOS_PORT_EXIT_CRITICAL": -1,
    "rtos_port_exit_critical": -1,
    "RTOS_PORT_ENTER_LOCAL_CRITICAL": 1,
    "rtos_port_enter_local_critical": 1,
    "RTOS_PORT_EXIT_LOCAL_CRITICAL": -1,
    "rtos_port_exit_local_critical": -1,
}
SUSPEND = {"rtos_sched_suspend": 1, "rtos_sched_resume": -1}
ZERO = re.compile(r"(?:0[xX])?0+[uUlL]*")


def _tokenize(source: str) -> tuple:
    """Skip preprocessor lines and preserve source locations and nesting."""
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
                    raise ValueError(
                        f"line {line}: mismatched delimiter {item}"
                    )
                start = stack.pop()
                pairs[start], pairs[index] = index, start
        line += item.count("\n")
    if stack:
        raise ValueError(f"line {lines[stack[-1]]}: unclosed delimiter")
    return words, lines, pairs


def _arguments(words: list, pairs: dict, opening: int) -> list:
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
    return values if values != [[]] else []


def _value(tokens: list) -> str:
    """Strip whole-expression parentheses and common type casts only."""
    while len(tokens) >= 3 and tokens[0] == "(":
        nesting = 0
        for index, token in enumerate(tokens):
            nesting += (token == "(") - (token == ")")
            if not nesting:
                break
        if index == len(tokens) - 1:
            tokens = tokens[1:-1]
        elif tokens[1:index] in (
            ["uint32_t"],
            ["size_t"],
            ["rtos_tick_t"],
            ["void", "*"],
        ):
            tokens = tokens[index + 1 :]
        else:
            break
    return "".join(tokens)


def _ignored(words: list, pairs: dict, pos: int) -> bool:
    if words[pairs[pos + 1] + 1 : pairs[pos + 1] + 2] != [";"]:
        return False
    if words[pos - 3 : pos] == ["(", "void", ")"]:
        pos -= 3
    if words[pos - 1] == ")":
        return words[pairs[pos - 1] - 1] in {"if", "for", "while"}
    return words[pos - 1] in {"{", "}", ";", ":", "else"}


def _declaration(words: list, scope: dict) -> None:
    """Track simple declarations and block-scope shadowing."""
    declaration = " ".join(words)
    match = re.fullmatch(
        r"(?:(?:_Alignas|alignas) \( \w+ \) )?"
        r"(?P<qual>(?:(?:static|extern|const|volatile|register|auto) )*)"
        r"(?:\w+_t|int|char|short|long|bool|float|double|"
        r"unsigned(?: int)?|struct \w+) "
        r"(?:\* )*(?P<name>[a-zA-Z_]\w*)"
        r"(?P<array>(?: \[ [^]]*\])*)(?: = .*)?",
        declaration,
    )
    if match:
        local = not {"static", "extern"}.intersection(match["qual"].split())
        scope[match["name"]] = (local, bool(match["array"]))


def _local_reference(tokens: list, scopes: list) -> str:
    value = _value(tokens)
    match = re.fullmatch(r"(&?)([A-Za-z_]\w*)(?:\[.*\])?", value)
    if match:
        address, name = match.groups()
        for scope in reversed(scopes):
            if name in scope:
                local, array = scope[name]
                if local and (address or (array and "[" not in value)):
                    return name
                break
    return ""


_CONTROL = {
    "if",
    "while",
    "switch",
    "for",
    "sizeof",
    "return",
    "_Alignof",
    "_Static_assert",
    "alignof",
    "__attribute__",
    "volatile",
    "__volatile__",
    "__volatile",
    "_Alignas",
}
_IDENT = re.compile(r"[a-zA-Z_]\w*")
_CONSTANT = re.compile(r"(?:0[xX][\da-fA-F]+|\d+)[uUlL]*|RTOS_WAIT_FOREVER")
_ASM = {"asm", "__asm", "__asm__"}
_MAX_STATES = 64


def _calls(words: list, pairs: dict, start: int) -> list[_Call]:
    result = []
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
            _declaration(words[statement:pos], scopes[-1])
        if api in ("{", "}", ";"):
            statement = pos + 1
            continue
        if api in _ASM:
            result.append(
                _Call(pos, "<asm>", [], bool(critical or suspended), False, [])
            )
            continue
        if words[pos + 1] != "(" or api in _CONTROL:
            continue
        if api == ")" and words[pairs[pos] + 1] == "*":
            api = "<indirect>"
        elif not _IDENT.fullmatch(api):
            continue
        elif words[pos - 1] in (".", "->"):
            api = "<indirect>"
        critical = max(0, critical + MASK.get(api, 0))
        suspended = max(0, suspended + SUSPEND.get(api, 0))
        args = _arguments(words, pairs, pos + 1)
        result.append(
            _Call(
                pos,
                api,
                args,
                bool(critical or suspended),
                _ignored(words, pairs, pos),
                [_local_reference(a, scopes) for a in args],
            )
        )
    return result


def _functions(path: str, source: str) -> list[_Function]:
    words, lines, pairs = _tokenize(source)
    result = []
    start = pos = 0
    while pos < len(words):
        if words[pos] == "{":
            if pos > 1 and words[pos - 1] == ")" and pairs[pos - 1] > 0:
                opening = pairs[pos - 1]
                name = words[opening - 1]
                params = _arguments(words, pairs, opening)
                names = [
                    p[-1] if p and _IDENT.fullmatch(p[-1]) else ""
                    for p in params
                    if p != ["void"]
                ]
                result.append(
                    _Function(
                        path,
                        name,
                        "static" in words[start:opening],
                        names,
                        words,
                        lines,
                        pairs,
                        _calls(words, pairs, pos),
                        pairs[pos],
                    )
                )
            pos = pairs[pos]
        if words[pos] in (";", "}"):
            start = pos + 1
        pos += 1
    return result


def _finding(
    fn: _Function,
    call: _Call,
    rule: str,
    message: str,
    chain: tuple = (),
    severity: str = "error",
) -> Finding:
    return Finding(
        fn.path,
        fn.lines[call.pos],
        rule,
        fn.name,
        call.api,
        message,
        severity,
        chain or (fn.name,),
    )


def _guard(fn: _Function, call: _Call) -> tuple[int, int]:
    """Limit a proof to a simple success block or a fail-fast return."""
    w, pairs = fn.words, fn.pairs
    pos = call.pos
    end = pairs[pos + 1] + 1
    if w[pos - 2 : pos] == ["if", "("]:
        if w[pos - 3] not in ("{", "}", ";"):
            return 0, 0
    else:
        # Also accept "status = call(...); if (status ...)".
        if (
            w[pos - 1] != "="
            or w[end : end + 4] != [";", "if", "(", w[pos - 2]]
            or not _IDENT.fullmatch(w[pos - 2])
        ):
            return 0, 0
        if w[pos - 3] not in ("{", "}", ";", "rtos_status_t", "int"):
            return 0, 0
        end += 4
    if w[end + 1 : end + 3] != ["RTOS_OK", ")"]:
        return 0, 0
    branch = end + 3
    if w[end] == "==" and w[branch] == "{":
        return branch, pairs[branch]
    if w[end] != "!=":
        return 0, 0
    if w[branch] == "{":
        if w[branch + 1] != "return":
            return 0, 0
        after = pairs[branch] + 1
    elif w[branch] == "return":
        after = w.index(";", branch) + 1
    else:
        return 0, 0
    close = next(
        i for i in range(after, fn.end + 1) if w[i] == "}" and pairs[i] < pos
    )
    return after, close


def _proof(fn: _Function, call: _Call, pos: int, token: str = "") -> bool:
    low, high = _guard(fn, call)
    if not low or not low <= pos < high:
        return False
    if token:
        # A different value written to the ticket/ID invalidates the proof.
        if not _IDENT.fullmatch(token):
            return False
        if _modified(fn, token, pos, low):
            return False
    return True


def _confirmed(fn: _Function, actions: list, target: str, reuse: int) -> bool:
    """Recognise only paired, ordered checks on the same object and token."""
    deletes = [
        (i, kind, call)
        for i, (kind, call, args) in enumerate(actions)
        if args[0] == target and kind in ("task_delete", "timer_delete")
    ]
    if not deletes:
        return True
    at, kind, delete = deletes[-1]
    if not _proof(fn, delete, reuse):
        return False
    if kind == "timer_delete":
        prefix = actions[at + 1 :]
        acquire, consume = "fence_submit", "fence_poll"
    else:
        prefix = actions[:at]
        acquire, consume = "task_identity", "task_exit"
    for role, call, args in reversed(prefix):
        if role != acquire or (role == "task_identity" and args[0] != target):
            continue
        token = args[-1].removeprefix("&")
        if args[-1] != "&" + token or not _proof(fn, call, reuse, token):
            continue
        for key, poll, values in actions[at + 1 :]:
            if key != consume or poll.pos <= call.pos or values[-1] != token:
                continue
            if key == "task_exit" and values[0] != target:
                continue
            if _proof(fn, poll, reuse):
                return True
    return False


def _lifetime(fn: _Function, entries: dict, emit) -> None:
    actions = []
    pending = {}
    reuse = {
        "memset": 0,
        "memcpy": 0,
        "free": 0,
        "rtos_free": 0,
        "rtos_heap_free": 0,
        "rtos_mempool_free": 1,
        "rtos_timer_create": 0,
        "rtos_task_create_static": 0,
        "rtos_task_handle_create_static": 1,
    }
    for call in fn.calls:
        policy = entries.get(call.api, {}).get("contract", {})
        args = [_value(a) for a in call.args]
        if not args:
            continue
        kind = policy.get("lifetime")
        if kind:
            actions.append((kind, call, args))
            if kind in ("timer_delete", "task_delete"):
                pending[args[0]] = kind
            continue
        if (
            policy.get("wait") == "timer_command"
            and pending.get(args[0]) == "timer_delete"
        ):
            emit(
                call,
                "RTOS006",
                "删除后又向同一定时器提交命令，核对生产者停用顺序",
                "review",
                "rtos_timer_delete",
            )
        index = reuse.get(call.api, -1)
        if index < 0 or index >= len(args) or args[index] not in pending:
            continue
        target = args[index]
        if _confirmed(fn, actions, target, call.pos):
            del pending[target]
            continue
        if pending[target] == "timer_delete":
            emit(
                call,
                "RTOS006",
                f"{target} 删除后复用前须停用生产者，"
                "确认删除与 fence_submit 成功并用同一票号 poll 到 RTOS_OK",
                "review",
                "rtos_timer_delete",
            )
        else:
            emit(
                call,
                "RTOS007",
                f"{target} 静态任务复用前须用存活期取得的" "同代 ID 检查退出成功，并排除其他引用",
                "review",
                "rtos_task_check_exit",
            )


def _ownership(fn: _Function, queues: set[str], emit) -> None:
    """Opt-in check for a direct pointer handoff, never for value queues."""
    if not queues:
        return
    acquired = {}
    w = fn.words
    for i, call in enumerate(fn.calls):
        args = [_value(a) for a in call.args]
        if call.api == "rtos_mempool_alloc" and args and w[call.pos - 1] == "=":
            acquired[w[call.pos - 2]] = args[0]
        if (
            call.api not in ("rtos_queue_send", "rtos_queue_send_until")
            or len(args) < 2
            or args[0].removeprefix("&") not in queues
        ):
            continue
        ptr = args[1].removeprefix("&")
        if ptr not in acquired or args[1] != "&" + ptr:
            emit(call, "RTOS008", "未识别直接池块指针，请人工核对收发双方归属", "review")
            continue
        end = fn.pairs[call.pos + 1] + 1
        if w[call.pos - 1] == "=" and w[end : end + 4] == [
            ";",
            "if",
            "(",
            w[call.pos - 2],
        ]:
            end += 4
        elif w[call.pos - 2 : call.pos] != ["if", "("]:
            end = 0
        failure = end and w[end : end + 4] == ["!=", "RTOS_OK", ")", "{"]
        released = False
        for other in fn.calls[i + 1 :]:
            if other.api == "rtos_mempool_alloc" and w[other.pos - 2] == ptr:
                break
            if other.api == "rtos_mempool_free" and [
                _value(a) for a in other.args
            ] == [acquired[ptr], ptr]:
                if (
                    failure
                    and end + 3 < other.pos < fn.pairs[end + 3]
                    and not released
                ):
                    released = True
                else:
                    emit(
                        other,
                        "RTOS008",
                        f"确认 {ptr} 没有在成功移交后或重复归还",
                        "review",
                        call.api,
                    )
        if not released:
            emit(call, "RTOS008", f"未识别 {ptr} 在入队失败分支归还原池的路径", "review")


def _local(
    fn,
    entries,
    config,
    queues,
    findings,
    declarations,
    capacities,
    require_capacity,
) -> None:
    def emit(call, rule, message, level="error", api=""):
        item = _finding(fn, call, rule, message, severity=level)
        findings.append(_linked(item, entries, api or call.api))

    _lifetime(fn, entries, emit)
    _ownership(fn, queues, emit)
    for call in fn.calls:
        entry = entries.get(call.api, {})
        for requirement in entry.get("requires", []):
            key, expected = requirement.split("=")
            if key in config and config[key] != int(expected):
                emit(call, "RTOS009", f"{call.api} 需要 {requirement}")
                break
        policy = entry.get("contract")
        if not policy:
            continue
        for condition in entry.get("effective_when", []):
            key, expected = condition.split("=")
            if key in config and config[key] != int(expected):
                emit(
                    call,
                    "RTOS015",
                    f"{condition} 未满足，接口可能只返回占位值，核对预处理结果",
                    "review",
                )
                break
        if policy.get("check_result") and call.ignored:
            message = "检查调用结果，失败时停止依赖该结果的操作"
            if call.api.startswith("rtos_diag_"):
                message = "检查诊断接口返回码，失败时标识缺失证据"
            elif call.api.startswith("rtos_watchdog_"):
                message = "检查看门狗返回码，超时或进度停滞时禁止继续喂狗"
            emit(call, "RTOS001", message)
        params = contracts.parameters(entry)
        if len(params) != len(call.args):
            emit(call, "RTOS010", f"应有 {len(params)} 个实参，核对宏展开和原型", "review")
        elif "bounds" in policy or "storage" in policy:
            named = dict(zip(params, map(_value, call.args)))
            evidence = storage.check(
                fn, call, named, policy, config, declarations, emit
            )
            if evidence:
                capacities.append(evidence)
                if require_capacity and evidence["status"] == "UNRESOLVED":
                    emit(call, "RTOS016", "无法静态核对容量，请提供带行标记的 .i 或显式检查缓冲区")
        for i, param in enumerate(params[: len(call.args)]):
            if param in policy.get("retain", []) and call.locals[i]:
                emit(
                    call,
                    "RTOS004",
                    f"检查局部变量 {call.locals[i]} 是否覆盖" "全部引用的寿命",
                    "review",
                )
            unit = policy.get("units", {}).get(param)
            value = _value(call.args[i])
            if unit == "words32" and re.fullmatch(
                r"sizeof(?:\(.+\)|\w+)", value
            ):
                # Only a bare sizeof, never an element-count expression.
                if (
                    call.args[i].count("sizeof") == 1
                    and "/" not in call.args[i]
                ):
                    emit(call, "RTOS005", "栈容量以 32 位字计，sizeof 返回字节数")
            if unit == "deadline" and (
                _CONSTANT.fullmatch(value)
                or value == "RTOS_NO_WAIT"
                or value.startswith(
                    ("rtos_deadline_remaining(", "rtos_sched_get_tick_count(")
                )
            ):
                emit(
                    call,
                    "RTOS005",
                    f"{param} 需传入 rtos_deadline_after 或 at 构造的值",
                )
            if unit == "ms" and value.startswith("rtos_usb_timeout_ticks("):
                emit(call, "RTOS005", f"{param} 需要毫秒，传入值已经换算为 tick")


def _linked(item: Finding, entries: dict, name: str) -> Finding:
    entry = entries.get(name)
    if not entry:
        return item
    return dataclasses.replace(
        item, document=f"{entry['document']}#{entry['anchor']}"
    )


def _context(
    fn: _Function,
    call: _Call,
    policy: dict,
    args: dict,
    irq: bool,
    urgent: bool,
    masked: bool,
    chain: tuple,
) -> list:
    results = []
    wait = policy.get("wait")
    timeout = args.get(wait, "")
    uncertain = False
    may_wait = wait == "always" or (wait == "timer_command" and not irq)
    if wait and wait not in ("always", "timer_command"):
        may_wait = timeout != "RTOS_NO_WAIT" and not ZERO.fullmatch(timeout)
        uncertain = may_wait and not _CONSTANT.fullmatch(timeout)
    if policy.get("units", {}).get(wait) == "deadline":
        duration = re.fullmatch(r"rtos_deadline_after\(([^()]+)\)", timeout)
        ticks = duration.group(1) if duration else ""
        may_wait = ticks != "RTOS_NO_WAIT" and not ZERO.fullmatch(ticks)
        uncertain = may_wait and not _CONSTANT.fullmatch(ticks)
    target = args.get(policy.get("self"), "")
    current = target in ("NULL", "rtos_task_get_current()") or ZERO.fullmatch(
        target
    )
    if irq:
        restriction = policy.get("irq")
        if restriction == "forbidden":
            results.append(_finding(fn, call, "RTOS002", "该接口仅限线程上下文", chain))
        elif urgent and restriction and restriction != "observe":
            results.append(
                _finding(fn, call, "RTOS002", "IRQ 优先级超出系统调用范围", chain)
            )
        elif restriction == "zero_wait" and may_wait:
            results.append(
                _finding(
                    fn,
                    call,
                    "RTOS002",
                    f"IRQ 要求 {wait}=RTOS_NO_WAIT，当前为 {timeout or '未知'}",
                    chain,
                    "review" if uncertain else "error",
                )
            )
        elif restriction == "other_task" and current:
            results.append(_finding(fn, call, "RTOS002", "IRQ 只能挂起其他任务", chain))
        elif restriction == "other_task" and policy.get("self") == "handle":
            results.append(
                _finding(
                    fn, call, "RTOS002", "核对句柄未指向被中断的当前任务", chain, "review"
                )
            )
    if policy.get("self") == "handle" and (masked or call.masked):
        results.append(
            _finding(fn, call, "RTOS003", "核对句柄不会在屏蔽期间删除或挂起自身", chain, "review")
        )
    if (masked or call.masked) and (may_wait or current):
        results.append(
            _finding(
                fn,
                call,
                "RTOS003",
                "退出临界区或恢复调度后再执行可能阻塞的操作",
                chain,
                "review" if uncertain else "error",
            )
        )
    return results


def _argument(tokens: list, bindings: dict) -> str:
    value = _value(tokens)
    return bindings.get(value, value)


def _walk(
    functions: list, entries: dict, irq_names: dict, reviews: bool
) -> list:
    """Explore each distinct restricted context once, with bounded fan-out."""
    graph = collections.defaultdict(list)
    work = collections.deque()
    for i, fn in enumerate(functions):
        graph[fn.name].append(i)
        fault = fn.name in _FAULTS
        irq = fault or bool(IRQ.search(fn.name)) or fn.name in irq_names
        if irq or any(c.masked for c in fn.calls):
            work.append(
                (
                    i,
                    irq,
                    fault or irq_names.get(fn.name, False),
                    False,
                    (),
                    (fn.name,),
                )
            )
    missing = irq_names.keys() - graph.keys()
    if missing:
        raise ValueError(f"IRQ entry not found: {sorted(missing)}")
    seen = collections.defaultdict(set)
    from_irq = set()
    results = []
    while work:
        i, irq, urgent, masked, values, chain = work.popleft()
        state = (irq, urgent, masked, values)
        if state in seen[i]:
            continue
        if len(seen[i]) >= _MAX_STATES:
            raise ValueError(f"too many contexts for {functions[i].name}")
        seen[i].add(state)
        if irq:
            from_irq.add(i)
        fn = functions[i]
        bindings = dict(zip(fn.params, values))
        for call in fn.calls:
            if not (irq or masked or call.masked):
                continue
            # Never assume a forwarded zero survives a write to the parameter.
            for param in list(bindings):
                if param and _modified(fn, param, call.pos):
                    del bindings[param]
            args = tuple(_argument(a, bindings) for a in call.args)
            entry = entries.get(call.api)
            if entry and "contract" in entry:
                named = dict(zip(contracts.parameters(entry), args))
                for item in _context(
                    fn,
                    call,
                    entry["contract"],
                    named,
                    irq,
                    urgent,
                    masked,
                    chain,
                ):
                    results.append(_linked(item, entries, call.api))
                continue
            if call.api in MASK or call.api in SUSPEND:
                continue
            matches = graph.get(call.api, [])
            local = [j for j in matches if functions[j].path == fn.path]
            targets = local or [j for j in matches if not functions[j].local]
            if len(targets) == 1:
                j = targets[0]
                work.append(
                    (
                        j,
                        irq,
                        urgent,
                        masked or call.masked,
                        args,
                        chain + (call.api,),
                    )
                )
            elif reviews and (
                not entry
                or entry["classification"]
                not in {"port_observation", "macro", "inline_port"}
            ):
                results.append(
                    _linked(
                        _finding(
                            fn,
                            call,
                            "RTOS011",
                            "缺少唯一调用目标或上下文规则，请核对实现",
                            chain,
                            "review",
                        ),
                        entries,
                        call.api,
                    )
                )
    if reviews:
        for i, fn in enumerate(functions):
            if i in from_irq:
                continue
            for call in fn.calls:
                policy = entries.get(call.api, {}).get("contract", {})
                if policy.get("irq") == "irq_entry":
                    item = _finding(
                        fn,
                        call,
                        "RTOS002",
                        "未追溯到 USB 中断入口，请检查调用路径或传入 --irq",
                        severity="review",
                    )
                    results.append(_linked(item, entries, call.api))
    return results


def _modified(fn: _Function, param: str, before: int, start: int = 0) -> bool:
    start = start or fn.pairs[fn.end] + 1
    for i in range(start, before):
        if fn.words[i] != param:
            continue
        w = fn.words
        if (
            w[i + 1] == "="
            or w[i - 1] == "&"
            or w[i + 1 : i + 4] in (["<", "<", "="], [">", ">", "="])
            or w[i + 1 : i + 3] in (["+", "+"], ["-", "-"])
            or w[i - 2 : i] in (["+", "+"], ["-", "-"])
            or (w[i + 1] in "+-*/|^&%<>" and w[i + 2] == "=")
        ):
            return True
    return False


def _names(
    fn: _Function, entries: dict, definitions: set, findings: list
) -> None:
    internal = {
        "internal_export",
        "internal-kernel-hook",
        "internal-task-entry",
        "initialization-internal",
    }
    for call in fn.calls:
        entry = entries.get(call.api)
        if entry and entry["classification"] in internal:
            message = "内核协作入口，请从公共应用 API 进入"
        elif (
            not entry
            and call.api.startswith("rtos_")
            and call.api not in definitions
        ):
            message = "索引未收录该名称，请核对拼写或外部包装函数"
        else:
            continue
        item = _finding(fn, call, "RTOS012", message, severity="review")
        findings.append(_linked(item, entries, call.api))


def inspect_files(
    sources: dict[str, str],
    entries: dict,
    irq_names: dict,
    config: dict,
    queues: set,
    reviews: bool = True,
    require_capacity: bool = False,
) -> dict:
    """Inspect a group of translation units with scoped static definitions."""
    functions = []
    findings = []
    declarations = {}
    capacities = []
    for path, source in sources.items():
        try:
            units = _functions(path, source)
            if units:
                declarations[path] = storage.Declarations(
                    units[0].words, units[0].pairs
                )
                functions.extend(units)
        except (ValueError, IndexError) as error:
            raise ValueError(f"{path}: {error}") from error
    if not functions:
        raise ValueError("no C function definitions found")
    transfers = {
        _value(c.args[0]).removeprefix("&")
        for fn in functions
        for c in fn.calls
        if c.api in ("rtos_queue_send", "rtos_queue_send_until") and c.args
    }
    if queues - transfers:
        raise ValueError(
            f"transfer queue not found: {sorted(queues-transfers)}"
        )
    definitions = {fn.name for fn in functions}
    for fn in functions:
        _local(
            fn,
            entries,
            config,
            queues,
            findings,
            declarations[fn.path],
            capacities,
            require_capacity,
        )
        if reviews:
            _names(fn, entries, definitions, findings)
    findings.extend(_walk(functions, entries, irq_names, reviews))
    result = list(dict.fromkeys(findings))
    covered = {
        c.api
        for fn in functions
        for c in fn.calls
        if c.api in entries and "contract" in entries[c.api]
    }
    other = {
        c.api
        for fn in functions
        for c in fn.calls
        if c.api in entries and c.api not in covered
    }
    return {
        "files": len(sources),
        "functions": len(functions),
        "checked_apis": sorted(covered),
        "other_apis": sorted(other),
        "capacities": capacities,
        "capacity_summary": dict(
            collections.Counter(row["status"] for row in capacities)
        ),
        "findings": [dataclasses.asdict(f) for f in result],
    }
