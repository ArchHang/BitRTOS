"""Check an unedited review UART stream against the F446 SRAM TX witness."""

import argparse
from collections.abc import Sequence
import hashlib
import importlib
import json
import pathlib
import struct
import sys
from typing import Any, Optional

# hil is a namespace package. Resolve its sibling for both script and -m use.
check_review = importlib.import_module(
    ".check_review" if __package__ else "check_review", __package__
)
_RECORD = struct.Struct("<24I4096s")
_FIELDS = """
    magic boot_count boot_inverse reset_csr previous_stage previous_done
    previous_sent_bytes stage checks failed_checks requests requested_bytes
    successes sent_bytes failures overflow_bytes stored_bytes last_status
    last_size in_flight done previous_requests previous_failures previous_reset_csr
""".split()
_STAGES = {
    1: "boot", 2: "controller", 3: "observer", 4: "mutex_expiry",
    5: "pool", 6: "usb", 7: "tasks", 8: "before_done", 9: "after_done",
}
_STATUS = {0: "HAL_OK", 1: "HAL_ERROR", 2: "HAL_BUSY", 3: "HAL_TIMEOUT"}
_EXPECTED = "REVIEW checks=42 failures=0"
# F446 RCC_CSR SFTRSTF / IWDGRSTF / WWDGRSTF. The review controller
# never resets itself during a successful test. A pin reset can be the probe.
_INTERNAL_RESET = (1 << 28) | (1 << 29) | (1 << 30)


def _stream(raw: bytes) -> dict[str, Any]:
    """Require a single full review run, including every ordered assertion."""
    errors = []
    try:
        outcome = check_review.validate(raw)
    except ValueError as error:
        errors.append(str(error))
    else:
        if outcome != _EXPECTED:
            errors.append(f"expected {_EXPECTED!r}, got {outcome!r}")

    return {
        "bytes": len(raw),
        "sha256": hashlib.sha256(raw).hexdigest(),
        "start_records": raw.count(b"REVIEW|START|"),
        "done_records": raw.count(b"REVIEW|DONE|"),
        "complete": not errors,
        "errors": errors,
    }


def _transfers(header: dict[str, int]) -> list[str]:
    """Validate HAL accounting without inferring delivery on a failed TX."""
    errors = []
    if header["in_flight"] != 0:
        errors.append("TX still in flight")
    if not header["requests"] or header["requests"] != header["successes"]:
        errors.append("expected one HAL success per request")
    if header["failures"] or header["last_status"]:
        status = _STATUS.get(header["last_status"], "UNKNOWN")
        errors.append(f"TX failures={header['failures']} last={status}")
    if header["successes"] + header["failures"] != header["requests"]:
        errors.append("request ledger mismatch")
    if not 0 < header["last_size"] <= min(header["requested_bytes"], 65535):
        errors.append("invalid last TX size")
    if header["sent_bytes"] < header["successes"]:
        errors.append("fewer successful bytes than successful requests")
    if header["requested_bytes"] != header["sent_bytes"]:
        errors.append("requested and successful byte counts differ")
    if header["overflow_bytes"] or header["stored_bytes"] > 4096:
        errors.append("witness payload overflow")
    if header["sent_bytes"] != header["stored_bytes"]:
        errors.append("successful and stored byte counts differ")
    return errors


def _board(raw: bytes) -> tuple[dict[str, Any], Optional[bytes]]:
    """Decode only the current boot. Preserve previous-boot fields verbatim."""
    board: dict[str, Any] = {
        "bytes": len(raw),
        "sha256": hashlib.sha256(raw).hexdigest(),
        "complete": False,
    }
    if len(raw) != _RECORD.size:
        board["errors"] = [f"expected exactly {_RECORD.size} witness bytes"]
        return board, None

    *words, storage = _RECORD.unpack(raw)
    header = dict(zip(_FIELDS, words))
    board["header"] = header
    board["stage_name"] = _STAGES.get(header["stage"], "unknown")
    board["last_status_name"] = _STATUS.get(header["last_status"], "UNKNOWN")
    errors = []
    if header["magic"] != 0x52565731:
        errors.append("bad witness magic")
    if header["boot_count"] == 0:
        errors.append("invalid boot count")
    if header["boot_count"] ^ header["boot_inverse"] != 0xFFFFFFFF:
        errors.append("bad boot count complement")
    if (header["boot_count"] > 1 and not header["previous_done"]
            and header["reset_csr"] & _INTERNAL_RESET):
        errors.append("internal reset interrupted the previous review run")
    if header["stage"] != 9 or header["done"] != 1:
        errors.append("board did not finish the DONE stage")
    if header["checks"] != 42 or header["failed_checks"] != 0:
        errors.append("expected 42 checks and zero failures")
    errors.extend(_transfers(header))
    board["errors"] = errors
    if header["stored_bytes"] > len(storage):
        return board, None

    payload = storage[:header["stored_bytes"]]
    board["payload"] = _stream(payload)
    board["complete"] = not errors and board["payload"]["complete"]
    return board, payload


def _issues(
        uart: bytes, payload: bytes, offset: int, repeated: bool
) -> list[str]:
    """Describe byte patterns without inferring a reset or a host error."""
    issues = []
    delta = len(uart) - len(payload)
    if repeated or uart.count(b"REVIEW|START|") > 1:
        issues.append("duplicate")
    if delta < 0:
        issues.append("missing")
        if offset == len(uart) or b"REVIEW|DONE|" not in uart:
            issues.append("truncated")
        if uart[offset:] != payload[offset - delta:]:
            issues.append("mismatch")
    elif delta > 0:
        if (delta <= offset and
                uart[offset - delta:offset] == uart[offset:offset + delta] and
                uart[offset + delta:] == payload[offset:]):
            if "duplicate" not in issues:
                issues.append("duplicate")
        else:
            issues.append("extra")
            if uart[offset + delta:] != payload[offset:]:
                issues.append("mismatch")
    else:
        issues.append("mismatch")
    return issues


def _compare(uart: bytes, payload: Optional[bytes]) -> dict[str, Any]:
    """Compare raw inputs. Never splice runs or normalize line endings."""
    if payload is None:
        return {"equal": None, "issues": ["unavailable"]}
    if uart == payload:
        return {"equal": True, "first_difference": None, "issues": []}

    offset = 0
    while offset < min(len(uart), len(payload)):
        if uart[offset] != payload[offset]:
            break
        offset += 1

    repeated = offset > 0 and uart[offset:].startswith(uart[:offset])

    return {
        "equal": False,
        "issues": _issues(uart, payload, offset, repeated),
        "first_difference": offset,
        "uart_byte": uart[offset] if offset < len(uart) else None,
        "board_byte": payload[offset] if offset < len(payload) else None,
        "uart_minus_stored_bytes": len(uart) - len(payload),
        "repeated_prefix_bytes": offset if repeated else 0,
    }


def validate(uart: bytes, witness: bytes) -> dict[str, Any]:
    """Check both complete input streams and their exact byte correspondence.

    Args:
        uart: Unedited serial bytes from one capture.
        witness: Full 4192-byte little-endian SWD dump of g_review_witness.

    Returns:
        A JSON-compatible report. Each source is checked independently even
        when the other is malformed. Difference offsets are zero-based.
    """
    serial = _stream(uart)
    board, payload = _board(witness)
    comparison = _compare(uart, payload)
    return {
        "passed": bool(
            board["complete"] and serial["complete"] and comparison["equal"]
        ),
        "board": board,
        "uart": serial,
        "comparison": comparison,
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    """Write UTF-8 JSON. Return 0 for success, 1 for rejection, 2 for I/O."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--uart", type=pathlib.Path, required=True)
    parser.add_argument("--witness", type=pathlib.Path, required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    args = parser.parse_args(argv)
    try:
        if args.output.exists() and any(
                args.output.samefile(path) for path in (args.uart, args.witness)
        ):
            parser.error("output must not overwrite either evidence file")
        report = validate(args.uart.read_bytes(), args.witness.read_bytes())
        args.output.write_text(
            json.dumps(report, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )
    except OSError as error:
        print(error, file=sys.stderr)
        return 2
    print(f"{'PASS' if report['passed'] else 'REJECTED'} {args.output}")
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
