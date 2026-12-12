"""Validate unedited F446 review/features UART captures, including a known negative control."""

import argparse
from pathlib import Path
import re
import sys


OLD_FAILURES = frozenset("""
    prestart_owner outside_cpu usb_two_readers usb_reset_timeout usb_mode_timeout
    usb_tx_timeout phase_keeps_target static_creator_protected static_child_cleanup
    static_creator_reuse dynamic_creator_protected dynamic_child_cleanup dynamic_creator_balance
""".split())

UINT32_MAX = (1 << 32) - 1


class Capture:
    """Consume the fixture protocol in order; unconsumed records are errors."""

    def __init__(self, raw):
        text = raw.decode("utf-8-sig").replace("\r\n", "\n")
        if not text.endswith("\n") or re.search(r"[^\x20-\x7e\n]", text):
            raise ValueError("incomplete final line or invalid UART bytes")
        self.lines = text[:-1].split("\n")
        self.index = 0
        self.checks = 0
        self.failures = 0

    def require(self, condition, message):
        if not condition:
            raise ValueError(f"line {self.index}: {message}")

    def peek(self):
        return self.lines[self.index] if self.index < len(self.lines) else None

    def take(self):
        line = self.peek()
        self.index += 1
        self.require(line is not None, "capture truncated")
        return line

    def expect(self, *lines):
        for expected in lines:
            actual = self.take()
            self.require(actual == expected, f"expected {expected!r}, got {actual!r}")

    def match(self, pattern):
        line = self.take()
        match = re.fullmatch(pattern, line)
        self.require(match is not None, f"unexpected record {line!r}")
        return match.groups()

    def numbers(self, pattern):
        fields = self.match(pattern)
        values = [int(value, 0) for value in fields]
        self.require(all(0 <= value <= UINT32_MAX for value in values), "out of uint32 range")
        self.require(all(s.startswith("0x") or s == str(v) for s, v in zip(fields, values)),
                     "unexpected numeric padding")
        return values

    def results(self, family, names, failures=()):
        for name in names.split():
            failed = name in failures
            self.expect(f"{family}|{'FAIL' if failed else 'PASS'}|{name}")
            self.checks += 1
            self.failures += int(failed)

    def done(self, family):
        self.expect(f"{family}|DONE|checks={self.checks}|failures={self.failures}")

    def cycles(self, prefix, samples):
        average, = self.numbers(re.escape(f"RIPC|{prefix}|n={samples}|avg=") + r"([1-9]\d{0,9})")
        self.require(average <= UINT32_MAX // samples, "invalid cycle accumulator")


def check_review(log, baseline):
    failures = OLD_FAILURES if baseline else ()

    def checks(names):
        log.results("REVIEW", names, failures)

    if baseline:
        log.expect("[FAULT-TEST] send '1'..'9' via USART2 (each test halts, reset between):",
                   "  1: BusFault    precise read  @0x20020000",
                   "  2: INVSTATE    call non-Thumb address",
                   "  3: DIVBYZERO   (DIV_0_TRP enabled)",
                   "  4: stack demo  (margin + magic + BusFault)",
                   "  5: UNDEFINSTR  execute UDF halfword",
                   "  6: UNALIGNED ldrd misaligned (always faults)",
                   "  7: BusFault    write @0x20020000 (imprecise expected)",
                   "  8: real stack overflow (SP below base)",
                   "  9: fault inside USART2 ISR (send '9', then any byte)")
        log.expect("REVIEW|START|tcb=148|node=52|kernel=244")
    else:
        log.expect("REVIEW|START|tcb=140|node=48|kernel=240")
    checks("prestart_owner")
    before, after, busy = log.numbers(
        r"RIPC\|outside\|before=(\d{1,10})\|after=(\d{1,10})\|busy_x100=(\d{1,10})")
    log.require(before == after > 0, "untracked task did not stay blocked across reset")
    log.require(0 < busy <= 10000 if baseline else busy == 0, "unexpected CPU percentage")
    checks("outside_fixture outside_cpu")
    log.cycles("snapshot|basic=0|rows=18", 32)
    checks("full_rows")
    if not baseline:
        log.cycles("snapshot|basic=1|rows=18", 32)
        checks("basic_rows")
    checks("outside_cleanup")
    log.cycles("expiry|waiters=8", 8)
    checks("expiry_donation expiry_release expiry_deinit")
    log.cycles("pool|indexed=0|blocks=65", 32)
    checks("legacy_pool")
    if not baseline:
        checks("pool_bitmap_reject")
        log.cycles("pool|indexed=1|blocks=65", 32)
        checks("indexed_pool pool_bitmap_edges pool_legacy_reset basic_invalid tracked_cpu long_window")

    # The two workers each have a mandatory teardown assertion with the same name.
    checks("usb_init usb_readers_blocked usb_one_packet usb_two_readers")
    checks("usb_delete_reader usb_delete_reader")
    for name in ("usb_reset_timeout", "usb_mode_timeout", "usb_tx_timeout"):
        log.expect("[I/USB] ========== dwc2 dcd params ==========",
                   "[I/USB] CID:00000000", "[I/USB] GSNPSID:4f54420a",
                   *(f"[I/USB] GHWCFG{i}:00000000" for i in range(1, 5)),
                   "[I/USB] dwc2 has 1 endpoints and dfifo depth(32-bit words) is 320")
        if baseline or name == "usb_tx_timeout":
            log.expect("[I/USB] fifo0 size:0010, offset:00b0")
        checks(name)
    checks("phase_interrupted phase_keeps_target phase_cleanup")
    if not baseline:
        checks("exit_live_busy exit_switched_out exit_old_id_rejected exit_replacement_busy "
               "exit_external_delete")
    checks("static_creator_paused static_creator_protected static_child_cleanup static_creator_reuse")
    checks("dynamic_creator_paused dynamic_creator_protected dynamic_child_cleanup "
           "dynamic_creator_balance")
    log.done("REVIEW")
    return "EXPECTED_BASELINE_FAILURES" if baseline else "REVIEW"


def check_guard_report(log: Capture, address: int, legacy_elf: bool) -> None:
    """Require the exact symbolization hint for the selected firmware era."""
    elf = "f446_rtos.elf" if legacy_elf else "BitRTOS.elf"
    log.expect("", "", "==================== FAULT REPORT ====================", "",
               "--- Exception context ---", "EXC_RETURN = 0xFFFFFFFD", "Mode       : Thread",
               "Stack frame: PSP, basic frame (8 words)")
    sp, = log.numbers(r"Frame SP   = (0x[0-9A-F]{8}) \(valid\)")
    log.expect("", "FAULT|MASK|basepri=0x00000000|primask=0x00000000|faultmask=0x00000000"
               "|crit_depth=0x00000000", "", "--- Saved registers (exception frame) ---")
    pc, = log.numbers(r"PC   = (0x[0-9A-F]{8})    faulting instruction \(reliable on precise faults\)")
    log.require(0x08000000 <= pc < 0x08080000 and pc % 2 == 0, "invalid F446 flash PC")
    log.match(r"LR   = 0x[0-9A-F]{8}    return address \(valid only if fault is inside a callee\)")
    log.match(r"R0   = 0x[0-9A-F]{8}    R1  = 0x[0-9A-F]{8}")
    log.match(r"R2   = 0x[0-9A-F]{8}    R3  = 0x[0-9A-F]{8}")
    log.match(r"R12  = 0x[0-9A-F]{8}")
    xpsr, = log.numbers(r"xPSR = (0x[0-9A-F]{8})    IPSR = 0 \(Thread\)")
    log.require(xpsr & 0x010001FF == 0x01000000, "unexpected xPSR mode")
    log.expect("", "--- RTOS task ---")
    log.match(r'Task       : "audit" \(priority 9, id [1-9]\d*\)')
    base, = log.numbers(r"Task stack : base (0x[0-9A-F]{8}), size 0x00001000 bytes")
    used, = log.numbers(r"Stack usage: (0x[0-9A-F]{8}) bytes including exception frame")
    free, = log.numbers(r"Stack free : (0x[0-9A-F]{8}) bytes below frame SP")
    log.require(0x20000000 <= base <= 0x20020000 - 4096 and base % 4 == 0,
                "audit stack outside F446 SRAM")
    log.require(address == ((base + 31) & ~31) and address + 32 <= sp,
                "write does not target the first aligned guard in the active stack")
    log.require(sp % 8 == 0 and sp == base + free and used >= 32 and used + free == 4096,
                "invalid frame address or stack accounting")
    log.expect("", "--- Fault status registers ---", "CFSR = 0x00000082",
               "  MemManage faults:", "    DACCVIOL    data access violates MPU policy",
               "    MMARVALID   MMFAR holds the faulting address", f"MMFAR = 0x{address:08X} (valid)",
               "BFAR  = not valid", "SHCSR = 0x00070001", "", "--- Action ---",
               "System halted. Fault context also mirrored in g_fault (debugger access).",
               f"Locate source: arm-none-eabi-addr2line -e {elf} -f -C <PC>",
               "======================================================")


def check_features(log: Capture, legacy_elf: bool) -> str:
    """Validate feature results and the complete optional MPU fault report."""
    profile, guard, sleep, heap, tcb = log.numbers(
        r"FEATURE\|START\|profile=([0-4])\|guard=([01])\|sleep=([01])\|heap=(\d+)\|tcb=(\d+)")
    small = profile == 1
    log.require((heap, tcb) == ((2048, 132) if small else (32768, 140)), "profile mismatch")
    ticks, us, hal, irqs = log.numbers(
        r"FEATURE\|sleep\|ticks=(\d+)\|us=(\d+)\|hal=(\d+)\|irqs=(\d+)")
    log.require(ticks == hal == 235 and 234000 <= us < 236000, "TIM5/HAL/kernel clock mismatch")
    log.require(0 < irqs < 10 if sleep else irqs == ticks, "SysTick count disagrees with mode")
    log.results("FEATURE", "clock suppressed" if sleep else "clock periodic")
    log.expect("FEATURE|early|hits=24")
    log.results("FEATURE", "early_wake")
    if not small:
        log.results("FEATURE", "create past late anchored delete submit pending retire invalid full drain")
    log.results("FEATURE", "wd_null wd_invalid wd_init wd_forward wd_replay wd_exact wd_latched "
                "wd_isolated wd_recover wd_half wd_long_gap")
    if guard:
        log.results("FEATURE", "mpu_conflict guard")
        address, = log.numbers(r"FEATURE\|WRITE\|(0x[0-9A-F]{8})")
    log.done("FEATURE")
    if guard:
        check_guard_report(log, address, legacy_elf)
    return f"FEATURE profile={profile} guard={guard} tickless={sleep}"


def validate(
    raw: bytes, baseline: bool = False, *, legacy_elf: bool = False
) -> str:
    """Validate one capture. Historical MPU reports require explicit opt-in."""
    log = Capture(raw)
    log.expect("System init done")
    if not baseline and (log.peek() or "").startswith("FEATURE|"):
        family = check_features(log, legacy_elf)
    else:
        family = check_review(log, baseline)
    log.require(log.peek() is None, "unexpected data after end of capture")
    return f"{family} checks={log.checks} failures={log.failures}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, help="old review log with 13 known failures")
    parser.add_argument(
        "--legacy-guard-elf",
        action="store_true",
        help="expect f446_rtos.elf in MPU reports captured before the rename",
    )
    parser.add_argument("logs", type=Path, nargs="*", help="current review or features logs")
    args = parser.parse_args()
    paths = ([args.baseline] if args.baseline else []) + args.logs
    if not paths:
        parser.error("at least one capture is required")
    if len({path.resolve() for path in paths}) != len(paths):
        parser.error("duplicate capture path")
    status = 0
    for path in paths:
        try:
            outcome = validate(
                path.read_bytes(),
                baseline=path == args.baseline,
                legacy_elf=args.legacy_guard_elf,
            )
            print(f"{path}: {outcome}")
        except (OSError, ValueError) as error:
            print(f"{path}: REJECTED {error}", file=sys.stderr)
            status = 1
    return status


if __name__ == "__main__":
    sys.exit(main())
