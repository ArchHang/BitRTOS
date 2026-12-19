"""BitRTOS index validation and read-only compiler configuration checks."""
from __future__ import annotations

import hashlib
import json
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[1]
INDEX = ROOT / "docs/api_index.json"
API = ROOT / "docs/api.md"
API_EN = ROOT / "docs/en/api.md"
_CONFIG = {
    "USE_DIAG",
    "USE_HEAP",
    "USE_DYNAMIC_TASKS",
    "NVIC_PRIO_BITS",
    "MAX_SYSCALL_INTERRUPT_PRIORITY",
    "PROFILE",
}
_REQUIRED = {"RTOS_CONFIG_" + key for key in _CONFIG}
_SWITCHES = {
    "RTOS_CONFIG_" + key
    for key in (
        "MPU_STACK_GUARD",
        "USE_USB",
        "USB_USE_HID",
        "USB_USE_MSC",
        "USE_PERF_MONITOR",
        "PERF_HOTPATH_STATS",
    )
}
_OPTIONAL = _SWITCHES | {
    "RTOS_CONFIG_MAX_PRIORITIES",
    "RTOS_CONFIG_MINIMAL_STACK_SIZE",
}
CONTRACT_CLASSES = ("application", "public", "osal-adapter")
# Defined in rtos_usb.h only. Missing in a non-USB unit is legitimate.
_USB_LOCAL = {
    "RTOS_CONFIG_USB_" + key
    for key in (
        "VID",
        "PID",
        "CDC_EP_OUT_BUF_SIZE",
        "CDC_RX_BUF_SIZE",
        "CDC_TX_BUF_SIZE",
    )
}
_ENUMS = {
    "irq": {
        "forbidden",
        "syscall",
        "zero_wait",
        "other_task",
        "observe",
        "irq_entry",
    },
    "transfer": {"borrow_block", "return_block", "copy_item", "receive_copy"},
    "lifetime": {
        "task_delete",
        "task_identity",
        "task_exit",
        "timer_delete",
        "fence_submit",
        "fence_poll",
    },
}
_UNITS = {
    "ticks",
    "absolute_tick",
    "deadline",
    "ms",
    "words32",
    "bytes",
    "items",
    "clock_units",
}
_BOUNDS = {
    "positive",
    "priority",
    "period",
    "budget",
    "stack_words",
    "at_most_max_cnt",
}


def _unique(pairs: list) -> dict:
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key: {key}")
        result[key] = value
    return result


def read_json(path: pathlib.Path) -> dict:
    """Read a UTF-8 object without silently accepting a duplicate rule."""
    result = json.loads(
        path.read_text(encoding="utf-8-sig"), object_pairs_hook=_unique
    )
    if not isinstance(result, dict):
        raise ValueError(f"expected an object in {path}")
    return result


def parameters(entry: dict) -> list[str]:
    """Recover argument order from the real function, not a disabled stub."""
    for form in entry["source_forms"]:
        if form["kind"] in ("function", "inline"):
            raw = form["parameters"].strip()
            if raw in ("", "void"):
                return []
            return [re.search(r"\w+$", p.strip())[0] for p in raw.split(",")]
    raise ValueError(f"{entry['name']}: no function form for policy")


def _check_policy(entry: dict) -> None:
    name = entry["name"]
    policy = entry["contract"]
    allowed = set(_ENUMS) | {
        "wait",
        "units",
        "check_result",
        "self",
        "retain",
        "storage",
        "bounds",
    }
    if not isinstance(policy, dict) or not policy or set(policy) - allowed:
        raise ValueError(f"{name}: unknown or empty contract")
    for key, values in _ENUMS.items():
        if key in policy and policy[key] not in values:
            raise ValueError(f"{name}: invalid {key}")
    if policy.get("check_result", True) is not True:
        raise ValueError(f"{name}: invalid result check")
    units = policy.get("units", {})
    retained = policy.get("retain", [])
    if not isinstance(units, dict) or set(units.values()) - _UNITS:
        raise ValueError(f"{name}: bad units")
    if not isinstance(retained, list) or len(retained) != len(set(retained)):
        raise ValueError(f"{name}: invalid retained arguments")
    params = set(parameters(entry))
    referenced = set(units) | set(retained)
    bounds = policy.get("bounds", {})
    if not isinstance(bounds, dict) or set(bounds.values()) - _BOUNDS:
        raise ValueError(f"{name}: unsupported bounds")
    referenced.update(bounds)
    if "at_most_max_cnt" in bounds.values():
        referenced.add("max_cnt")
    if "storage" in policy:
        layout = policy["storage"]
        keys = {"buffer", "element", "count"}
        if not isinstance(layout, dict) or set(layout) - {"align"} != keys:
            raise ValueError(f"{name}: invalid storage formula")
        if layout.get("align", 1) not in (1, 4):
            raise ValueError(f"{name}: unsupported storage alignment")
        referenced.update([layout["buffer"], layout["count"]])
        element = layout["element"]
        if isinstance(element, str):
            referenced.add(element)
            if units.get(element) != "bytes":
                raise ValueError(f"{name}: element must be in bytes")
        elif type(element) is not int or element not in (1, 4):
            raise ValueError(f"{name}: invalid storage element")
        expected = (
            "items"
            if isinstance(element, str)
            else ("bytes" if element == 1 else "words32")
        )
        if units.get(layout["count"]) != expected:
            raise ValueError(f"{name}: inconsistent storage count unit")
    if "self" in policy:
        referenced.add(policy["self"])
    wait = policy.get("wait")
    if wait is not None and wait not in ("always", "timer_command"):
        referenced.add(wait)
        if units.get(wait) not in ("ticks", "ms", "deadline"):
            raise ValueError(f"{name}: missing wait unit")
    if policy.get("irq") == "zero_wait" and wait not in params:
        raise ValueError(f"{name}: missing IRQ wait parameter")
    if policy.get("irq") == "other_task" and "self" not in policy:
        raise ValueError(f"{name}: missing task parameter")
    if referenced - params:
        raise ValueError(
            f"{name}: invalid parameters {sorted(referenced-params)}"
        )


def validate(index: dict) -> dict[str, dict]:
    """Reject unsupported formats and dangling parameter references."""
    if index["schema_version"] != 1 or index["contract_version"] != 1:
        raise ValueError("unsupported API index or policy version")
    entries = {}
    for entry in index["entries"]:
        name = entry["name"]
        if (
            name in entries
            or entry["anchor"] != f"api-{name}"
            or entry["document"] != "docs/api.md"
        ):
            raise ValueError(f"{name}: duplicate symbol or bad location")
        if "contract" in entry:
            _check_policy(entry)
        elif entry["classification"] in CONTRACT_CLASSES:
            raise ValueError(f"{name}: missing public contract")
        for requirement in entry.get("requires", []) + entry.get(
            "effective_when", []
        ):
            if (
                not re.fullmatch(r"RTOS_CONFIG_\w+=[01]", requirement)
                or requirement.split("=")[0] not in _REQUIRED | _SWITCHES
            ):
                raise ValueError(f"{name}: unsupported requirement")
        entries[name] = entry
    count = sum("contract" in entry for entry in entries.values())
    if not count or count != index["contract_count"]:
        raise ValueError("missing contract records")
    return entries


def fingerprint(entries: list[dict]) -> str:
    """Identify the reviewed text and public declarations across LF/CRLF."""
    digest = hashlib.sha256()
    data = json.dumps(entries, ensure_ascii=False, sort_keys=True)
    digest.update(data.encode("utf-8"))
    headers = {row["header"] for row in entries}
    examples = {
        p.relative_to(ROOT).as_posix()
        for p in (ROOT / "examples").glob("*")
        if p.suffix in {".c", ".h"}
    }
    manuals = {path.relative_to(ROOT).as_posix() for path in (API, API_EN)}
    for name in sorted(headers | examples | manuals):
        path = (ROOT / name).resolve()
        if ROOT not in path.parents:
            raise ValueError(f"unexpected header path: {name}")
        data = path.read_bytes().replace(b"\r\n", b"\n")
        digest.update(name.encode() + b"\0" + hashlib.sha256(data).digest())
    return digest.hexdigest()


def verify_fingerprint(index: dict) -> None:
    """Reject a mix of reference files from different BitRTOS revisions."""
    if fingerprint(index["entries"]) != index["reference_sha256"]:
        raise ValueError(
            "reference drift in API index, headers, manual or examples"
        )


def sections(entries: dict[str, dict], lang: str = "zh") -> dict[str, str]:
    """Read one reference and check its symbol set against the same index."""
    path = {"zh": API, "en": API_EN}[lang]
    text = path.read_text(encoding="utf-8-sig")
    result = {}
    chunks = re.split(r'<a id="([^"]+)"></a>', text)
    for anchor, body in zip(chunks[1::2], chunks[2::2]):
        if not anchor.startswith("api-"):
            continue
        name = anchor[4:]
        if name in result or not body.strip():
            raise ValueError(f"duplicate or empty contract: {name}")
        result[name] = body.strip()
    if result.keys() != entries.keys():
        raise ValueError(
            f"{lang} API anchor mismatch: {result.keys() ^ entries.keys()}"
        )
    if lang == "en":
        for name, body in result.items():
            signature = entries[name]["signature"]
            if f"```c\n{signature}\n```" not in body:
                raise ValueError(f"English API signature mismatch: {name}")
    return result


def _integer(value: str, macros: dict[str, str]) -> int:
    """Accept C integer literals, parentheses and simple macro aliases only."""
    visited = set()
    while value not in visited:
        visited.add(value)
        if value.startswith("(") and value.endswith(")"):
            value = value[1:-1].strip()
        elif value in macros:
            value = macros[value]
        elif re.fullmatch(r"(?:0[xX][0-9A-Fa-f]+|\d+)[uUlL]*", value):
            return int(value.rstrip("uUlL"), 0)
        else:
            break
    raise ValueError(f"unresolved macro value: {value}")


def _setting(raw: str, macros: dict, profile: int) -> int:
    """Recognize shipped profile tests without evaluating project C code."""
    expr = re.sub(r"\s+", "", raw)
    if expr == "((RTOS_CONFIG_PROFILE==0)||(RTOS_CONFIG_PROFILE>=3))":
        return int(profile == 0 or profile >= 3)
    compare = re.fullmatch(
        r"\(RTOS_CONFIG_PROFILE(==|!=)(RTOS_PROFILE_\w+)\)", expr
    )
    if compare:
        equals = profile == _integer(compare[2], macros)
        return int(equals if compare[1] == "==" else not equals)
    return _integer(raw, macros)


def _snapshot(path: pathlib.Path) -> tuple[dict, dict]:
    text = path.read_text(encoding="utf-8-sig")
    macros = _unique(
        re.findall(r"(?m)^#define[ \t]+(\w+)[ \t]+([^\n]+)$", text)
    )
    required = _REQUIRED
    if "RTOS_CONFIG_USE_DIAG" not in macros:
        required = required - {"RTOS_CONFIG_USE_DIAG"}
    esp = _integer(macros.get("RTOS_PORT_ESP", "0"), macros)
    if esp:
        if esp != 1 or ("__riscv" in macros) == ("__XTENSA__" in macros):
            raise ValueError(f"{path}: inconsistent ESP target")
        required = required - {
            "RTOS_CONFIG_NVIC_PRIO_BITS",
            "RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY",
        }
    missing = required - macros.keys()
    if missing:
        raise ValueError(f"{path}: missing {sorted(missing)}")
    values = {k: _integer(macros[k], macros) for k in sorted(required)}
    for key in sorted(_OPTIONAL.intersection(macros)):
        values[key] = _setting(
            macros[key], macros, values["RTOS_CONFIG_PROFILE"]
        )
    if esp:
        values["RTOS_PORT_ESP"] = 1
        values["__riscv" if "__riscv" in macros else "__XTENSA__"] = 1
    elif "__NVIC_PRIO_BITS" in macros:
        bits = _integer(macros["__NVIC_PRIO_BITS"], macros)
        if bits != values["RTOS_CONFIG_NVIC_PRIO_BITS"]:
            raise ValueError(f"{path}: CMSIS NVIC width mismatch")
    # Compare the active configuration conservatively, including expressions.
    # Never execute input expressions or build commands supplied by a project.
    identity = {
        k: values.get(k, v)
        for k, v in macros.items()
        if k.startswith(("RTOS_CONFIG_", "__ARM_ARCH_", "__ARM_FP"))
        or k.startswith(
            (
                "__riscv",
                "__XTENSA",
                "__XCHAL_",
                "CONFIG_IDF_TARGET_",
                "CONFIG_XTAL_FREQ_",
                "RTOS_ESP_",
            )
        )
        or k == "RTOS_PORT_ESP"
        or k
        in {
            "__ARM_PCS_VFP",
            "__SOFTFP__",
            "__SIZEOF_POINTER__",
            "__ARM_FEATURE_CMSE",
            "__ARM_SIZEOF_MINIMAL_ENUM",
        }
    }
    return values, identity


def configuration(paths: list[pathlib.Path], defines: list[str]) -> dict:
    """Compare GCC -dM snapshots or parse a small explicit config subset."""
    if paths and defines:
        raise ValueError("do not override compiler snapshots with -D")
    values = {}
    previous = None
    optional = {}
    for path in paths:
        values, current = _snapshot(path)
        for key in _USB_LOCAL.intersection(current):
            item = current.pop(key)
            prior, origin = optional.setdefault(key, (item, path))
            if item != prior:
                raise ValueError(f"{origin} vs {path}: incompatible {key}")
        if previous is not None and current != previous:
            changed = sorted(
                k
                for k in previous.keys() | current.keys()
                if previous.get(k) != current.get(k)
            )
            raise ValueError(f"{paths[0]} vs {path}: incompatible {changed}")
        previous = current
    for item in defines:
        key, _, raw = item.partition("=")
        if key not in _REQUIRED | _OPTIONAL or key in values:
            raise ValueError(f"unknown or duplicate option: {key}")
        values[key] = _integer(raw, {})
    heap = values.get("RTOS_CONFIG_USE_HEAP")
    if not 1 <= values.get("RTOS_CONFIG_MAX_PRIORITIES", 32) <= 32:
        raise ValueError("expected 1..32 priorities")
    if values.get("RTOS_CONFIG_MINIMAL_STACK_SIZE", 1) < 1:
        raise ValueError("invalid minimum stack size")
    for key in sorted(_SWITCHES.intersection(values)):
        if values[key] not in (0, 1):
            raise ValueError(f"{key} must be 0 or 1")
    if values.get("RTOS_CONFIG_USE_DIAG", 0) not in (0, 1):
        raise ValueError("RTOS_CONFIG_USE_DIAG must be 0 or 1")
    if heap is not None:
        values.setdefault("RTOS_CONFIG_USE_DYNAMIC_TASKS", heap)
    dynamic = values.get("RTOS_CONFIG_USE_DYNAMIC_TASKS")
    if any(v not in (None, 0, 1) for v in (heap, dynamic)):
        raise ValueError("heap and dynamic task switches must be 0 or 1")
    if heap == 0 and dynamic == 1:
        raise ValueError("dynamic tasks require RTOS_CONFIG_USE_HEAP=1")
    bits = values.get("RTOS_CONFIG_NVIC_PRIO_BITS")
    mask = values.get("RTOS_CONFIG_MAX_SYSCALL_INTERRUPT_PRIORITY")
    if bits is not None and not 2 <= bits <= 8:
        raise ValueError("invalid NVIC width")
    if mask is not None and (
        not 0 < mask < 256 or (bits and mask % (1 << (8 - bits)))
    ):
        raise ValueError("invalid encoded syscall priority")
    if values.get("RTOS_CONFIG_PROFILE", 0) not in range(5):
        raise ValueError("invalid RTOS_CONFIG_PROFILE")
    return values
