"""Check direct C array extents against reviewed 32-bit BitRTOS contracts."""
from __future__ import annotations

import dataclasses
import math
import re

_MAX = (1 << 32) - 1
_HALF = _MAX >> 1
_BYTES = {
    "char": 1,
    "uint8_t": 1,
    "int8_t": 1,
    "uint16_t": 2,
    "int16_t": 2,
    "uint32_t": 4,
    "int32_t": 4,
    "rtos_stack_t": 4,
    "rtos_tick_t": 4,
    "uint64_t": 8,
    "int64_t": 8,
    "uintptr_t": 4,
    "size_t": 4,
}
_NUMBER = re.compile(r"(0[xX][\da-fA-F]+|0[0-7]*|[1-9]\d*)[uUlL]*")
_NAME = re.compile(r"[A-Za-z_]\w*")
_TYPE = re.compile(r"\w+_t|char|int|float|double|short|long|unsigned|void")
_SIZE = re.compile(r"sizeof\((\w+)(\[0\])?\)")


def _constant(value: str, constants: dict) -> int | None:
    match = _NUMBER.fullmatch(value)
    if match and len(match[1]) <= 22:
        base = 8 if match[1].startswith("0") and len(match[1]) > 1 else 10
        if match[1].lower().startswith("0x"):
            base = 16
        return int(match[1], base)
    return constants.get(value)


@dataclasses.dataclass(frozen=True)
class _Array:
    count: int
    width: int | None


class Declarations:
    """Index simple declarations once, keeping scope ends and unknown shadows."""

    def __init__(self, words: list, pairs: dict):
        self._objects = {}
        self.constants = {
            "RTOS_WAIT_FOREVER": _MAX,
            "RTOS_NO_WAIT": 0,
            "UINT32_MAX": _MAX,
            "INT32_MAX": _HALF,
        }
        ends = [len(words)]
        for i, word in enumerate(words):
            if word == "{":
                ends.append(pairs[i])
                if len(ends) == 2 and "enum" in words[max(i - 2, 0) : i]:
                    self._enum(words[i + 1 : pairs[i]])
            elif word == "}":
                ends.pop()
            elif _TYPE.fullmatch(word) and i + 2 < len(words):
                pos = i + 1
                while words[pos] in ("*", "const", "volatile"):
                    pos += 1
                    if pos >= len(words) - 1:
                        break
                if pos + 1 >= len(words) or not _NAME.fullmatch(words[pos]):
                    continue
                if words[pos + 1] not in ("[", ";", "=", ",", ")"):
                    continue
                array = None
                if pos == i + 1 and words[pos + 1] == "[":
                    array = self._array(word, words, pairs, pos + 1)
                self._objects.setdefault(words[pos], []).append(
                    (pos, ends[-1], array)
                )

    def _enum(self, words: list) -> None:
        for i in range(len(words) - 2):
            name = words[i]
            if (
                (i and words[i - 1] != ",")
                or words[i + 1] != "="
                or words[i + 3 : i + 4] not in ([], [","])
            ):
                continue
            value = _constant(words[i + 2], {})
            if value is not None:
                self.constants[name] = None if name in self.constants else value

    def _array(self, kind, words, pairs, pos) -> _Array | None:
        shape = []
        while pos < len(words) and words[pos] == "[":
            end = pairs[pos]
            left = pos + 1
            right = end
            while words[left] == "(" and pairs[left] == right - 1:
                left += 1
                right -= 1
            if right != left + 1:
                return None
            length = _constant(words[left], self.constants)
            if not length or length > _MAX or len(shape) == 8:
                return None
            shape.append(length)
            pos = end + 1
        width = _BYTES.get(kind)
        return _Array(shape[0], width and width * math.prod(shape[1:]))

    def visible(self, name: str, pos: int, params: list) -> _Array | None:
        if name in params:
            return None
        matches = [
            arr
            for start, end, arr in self._objects.get(name, ())
            if start < pos < end
        ]
        return matches[0] if len(matches) == 1 else None


def _number(value: str, lookup, constants: dict) -> int | None:
    ratio = re.fullmatch(r"sizeof\((\w+)\)/sizeof\(\1\[0\]\)", value)
    if ratio:
        array = lookup(ratio[1])
        return array.count if array else None
    size = _SIZE.fullmatch(value)
    if size:
        if not size[2] and size[1] in _BYTES:
            return _BYTES[size[1]]
        array = lookup(size[1])
        if array and array.width:
            return array.width * (1 if size[2] else array.count)
        return None
    return _constant(value, constants)


def _bound(kind: str, config: dict, values: dict) -> tuple:
    if kind == "priority":
        return 0, config.get("RTOS_CONFIG_MAX_PRIORITIES", 32) - 1
    if kind == "stack_words":
        minimum = 112 if config.get("RTOS_CONFIG_MPU_STACK_GUARD") else 96
        if config.get("RTOS_PORT_ESP"):
            minimum = config.get("RTOS_CONFIG_MINIMAL_STACK_SIZE", 128)
        return minimum, _HALF // 4
    if kind == "at_most_max_cnt":
        return 0, values.get("max_cnt")
    if kind == "budget":
        return 0, _HALF
    if kind == "period":
        return 1, _HALF
    return 1, _MAX


def limits(policy: dict, config: dict) -> dict:
    """Describe the same constant checks used by check, with their inputs."""
    result = {}
    for param, kind in policy.get("bounds", {}).items():
        low, high = _bound(kind, config, {})
        row = {"min": low, "max": high}
        if kind == "at_most_max_cnt":
            row["max_parameter"] = "max_cnt"
        if kind == "budget":
            row["also_allowed"] = [_MAX]
        if kind == "priority" and "RTOS_CONFIG_MAX_PRIORITIES" not in config:
            row["verify"] = "RTOS_CONFIG_MAX_PRIORITIES"
        if kind == "stack_words":
            row["unit"] = "words32"
            row["verify"] = "target minimum, alignment and runtime stack demand"
        result[param] = row
    return result


def check(fn, call, named, policy, config, declarations, emit) -> dict | None:
    """Return independent evidence for each buffer, never guessing a C ABI."""

    def lookup(name):
        return declarations.visible(name, call.pos, fn.params)

    values = {
        k: _number(v, lookup, declarations.constants) for k, v in named.items()
    }
    for param, kind in policy.get("bounds", {}).items():
        value = values[param]
        if value is None or (kind == "budget" and value == _MAX):
            continue
        low, high = _bound(kind, config, values)
        if high is not None and not low <= value <= high:
            extra = "，永久等待可用 RTOS_WAIT_FOREVER" if kind == "budget" else ""
            emit(call, "RTOS014", f"{param}={value}，期望 {low}..{high}{extra}")

    layout = policy.get("storage")
    if not layout:
        return None
    pointer = named[layout["buffer"]]
    offset = re.fullmatch(r"&(\w+)\[(\w+)\]", pointer)
    name = offset[1] if offset else pointer.removeprefix("&")
    start = _constant(offset[2], declarations.constants) if offset else 0
    array = lookup(name)
    count = values[layout["count"]]
    key = layout["element"]
    width = values[key] if isinstance(key, str) else key
    align = layout.get("align", 1)
    required = available = None
    if width is not None and count is not None:
        required = ((width + align - 1) // align) * align * count
    remaining = None
    if array and start is not None:
        remaining = max(0, array.count - start)
        if array.width:
            available = array.width * remaining

    status = "UNRESOLVED"
    if required is not None and required > _MAX:
        emit(call, "RTOS013", f"所需 {required} B 超出 32 位容量")
        status = "FAIL"
    elif required is not None and available is not None:
        status = "PASS" if required <= available else "FAIL"
        if status == "FAIL":
            emit(call, "RTOS013", f"{pointer} 可用 {available} B，需要 {required} B")
    elif (
        remaining is not None
        and count is not None
        and align == 1
        and isinstance(key, str)
        and named[key] == f"sizeof({name}[0])"
    ):
        # Identical C element types cancel, including target-specific structs.
        status = "PASS" if count <= remaining else "FAIL"
        if status == "FAIL":
            emit(call, "RTOS013", f"{pointer} 可用 {remaining} 项，需要 {count} 项")
    return {
        "path": fn.path,
        "line": fn.lines[call.pos],
        "api": call.api,
        "buffer": pointer,
        "status": status,
        "available_bytes": available,
        "required_bytes": required,
        "remaining_elements": remaining,
        "count": count,
        "count_unit": policy["units"][layout["count"]],
    }
