"""Offline regressions for the F446 review UART and SRAM evidence checker."""

import importlib
import json
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest

check_review_witness = importlib.import_module(
    ".check_review_witness" if __package__ else "check_review_witness",
    __package__,
)
_HIL = pathlib.Path(__file__).resolve().parent
_RAW = _HIL / "evidence" / "2026-12-12" / "raw"


def _dump(payload: bytes, *changes: tuple[int, int]) -> bytes:
    """Build an independent fixture using the C layout and word offsets."""
    count = payload.count(b"\n")
    size = len(payload)
    last = len(payload.splitlines(keepends=True)[-1]) if payload else 0
    words = [
        0x52565731, 1, 0xFFFFFFFE, 0x08000000, 0, 0, 0, 9, 42, 0,
        count, size, count, size, 0, max(0, size - 4096), min(size, 4096),
        0, last, 0, 1, 0, 0, 0,
    ]
    for offset, value in changes:
        words[offset] = value
    return struct.pack("<24I4096s", *words, payload)


class WitnessTest(unittest.TestCase):
    """Use real raw captures and explicitly synthetic witness records."""

    @classmethod
    def setUpClass(cls) -> None:
        cls.good = (_RAW / "log_replay3.txt").read_bytes()
        cls.short = (_RAW / "log_final3.txt").read_bytes()
        cls.dump = _dump(cls.good)

    def test_complete_and_previous_boot(self) -> None:
        """An older failure is retained without rejecting this clean boot."""
        self.assertEqual(len(self.good), 2464)
        previous = _dump(
            self.good, (1, 12), (2, 0xFFFFFFF3), (4, 4), (5, 0), (6, 361),
            (21, 11), (22, 1), (23, 0x10000000),
        )
        result = check_review_witness.validate(self.good, previous)
        self.assertTrue(result["passed"])
        self.assertTrue(result["board"]["complete"])
        self.assertTrue(result["uart"]["complete"])
        self.assertTrue(result["comparison"]["equal"])
        self.assertEqual(result["board"]["header"]["previous_stage"], 4)
        self.assertEqual(result["board"]["header"]["previous_failures"], 1)

    def test_internal_reset_with_lost_first_boot(self) -> None:
        """A clean suffix alone must not hide an interrupted software reset."""
        for flags in (0x14000000, 0x24000000, 0x44000000):
            with self.subTest(flags=flags):
                dump = _dump(
                    self.good, (1, 2), (2, 0xFFFFFFFD), (3, flags), (4, 4),
                    (6, 361), (21, 11),
                )
                result = check_review_witness.validate(self.good, dump)
                self.assertFalse(result["passed"])
                self.assertTrue(result["comparison"]["equal"])
                self.assertTrue(result["uart"]["complete"])

    def test_recorded_f446_pairs(self) -> None:
        """Replay complete F446 runs and deliberate on-board negative controls."""
        folder = _RAW.parent / "serial"
        positive = ("w3p", "w0p", "w2b", "w3b", "ps51")
        for tag in (*positive, "txbusy", "restarted", "halted"):
            with self.subTest(tag=tag):
                uart = (folder / f"log_{tag}.txt").read_bytes()
                dump = (folder / f"witness_{tag}.sram").read_bytes()
                result = check_review_witness.validate(uart, dump)
                self.assertEqual(result["passed"], tag in positive)
                self.assertEqual(result, json.loads(
                    (folder / f"compare_{tag}.json").read_text(encoding="utf-8")
                ))
                if tag == "restarted":
                    # Simulate losing every UART byte from the first boot.
                    clean_tail = uart[361:]
                    alone = check_review_witness.validate(clean_tail, dump)
                    self.assertTrue(alone["uart"]["complete"])
                    self.assertTrue(alone["comparison"]["equal"])
                    self.assertFalse(alone["passed"])

    def test_actual_722_bytes_keep_both_partial_runs(self) -> None:
        """Compare the original repeated prefix against a synthetic witness."""
        self.assertEqual(len(self.short), 722)
        self.assertEqual(self.short, self.good[:361] * 2)
        result = check_review_witness.validate(self.short, self.dump)
        self.assertFalse(result["passed"])
        self.assertTrue(result["board"]["complete"])
        self.assertFalse(result["uart"]["complete"])
        self.assertEqual(result["uart"]["start_records"], 2)
        self.assertEqual(result["uart"]["done_records"], 0)
        comparison = result["comparison"]
        self.assertEqual(comparison["first_difference"], 361)
        self.assertEqual(comparison["repeated_prefix_bytes"], 361)
        self.assertIn("duplicate", comparison["issues"])
        self.assertIn("truncated", comparison["issues"])

    def test_no_splicing_on_reboot(self) -> None:
        """A full final run cannot rescue an earlier partial capture."""
        witness = _dump(
            self.good, (1, 2), (2, 0xFFFFFFFD), (4, 4), (6, 361),
        )
        raw = self.good[:361] + self.good
        result = check_review_witness.validate(raw, witness)
        self.assertTrue(result["board"]["complete"])
        self.assertFalse(result["uart"]["complete"])
        self.assertFalse(result["passed"])
        self.assertIn("duplicate", result["comparison"]["issues"])

    def test_byte_differences(self) -> None:
        """Report gaps, repeats and altered bytes independently."""
        for data, reason in (
            (b"", "missing"),
            (self.good[:361], "truncated"),
            (self.good[:-1], "truncated"),
            (self.good[:240] + self.good[247:], "missing"),
            (self.good[:240] + self.good[229:], "duplicate"),
            (self.good * 2, "duplicate"),
            (self.good + b"\0", "extra"),
            (b"\xff" + self.good[1:], "mismatch"),
        ):
            with self.subTest(size=len(data), reason=reason):
                result = check_review_witness.validate(data, self.dump)
                self.assertFalse(result["passed"])
                self.assertIn(reason, result["comparison"]["issues"])

    def test_valid_protocol_cannot_hide_different_bytes(self) -> None:
        """Even valid cycle readings or line endings must match exactly."""
        for data in (
            self.good.replace(b"avg=31554", b"avg=31555"),
            self.good.replace(b"\r\n", b"\n"),
        ):
            with self.subTest(size=len(data)):
                result = check_review_witness.validate(data, self.dump)
                self.assertTrue(result["board"]["complete"])
                self.assertTrue(result["uart"]["complete"])
                self.assertFalse(result["comparison"]["equal"])
                self.assertFalse(result["passed"])

    def test_matching_corruption_still_fails_protocol(self) -> None:
        """Reject a matching wrong fixture, failure or incomplete record."""
        for data in (
            self.good.replace(b"PASS", b"FAIL", 1),
            self.short,
            (_RAW / "log_sleep_off.txt").read_bytes(),
        ):
            with self.subTest(size=len(data)):
                result = check_review_witness.validate(data, _dump(data))
                self.assertTrue(result["comparison"]["equal"])
                self.assertFalse(result["board"]["payload"]["complete"])
                self.assertFalse(result["uart"]["complete"])
                self.assertFalse(result["passed"])

    def test_hal_busy_keeps_both_failure_causes(self) -> None:
        """HAL_BUSY survives later successful writes and a matching trace."""
        line = self.good.splitlines(keepends=True)[11]
        self.assertTrue(line.startswith(b"RIPC|expiry|"))
        sent = self.good.replace(line, b"", 1)
        witness = _dump(
            sent, (10, self.good.count(b"\n")), (11, len(self.good)),
            (14, 1), (17, 2), (18, len(line)),
        )
        result = check_review_witness.validate(sent, witness)
        board = result["board"]
        self.assertFalse(result["passed"])
        self.assertTrue(result["comparison"]["equal"])
        self.assertFalse(result["uart"]["complete"])
        self.assertEqual(board["last_status_name"], "HAL_BUSY")
        self.assertEqual(board["header"]["last_size"], len(line))
        self.assertTrue(board["errors"])
        self.assertTrue(board["payload"]["errors"])

    def test_incomplete_or_invalid_ledger(self) -> None:
        """Keep the serial verdict independent of bad accounting."""
        for changes in (
            ((0, 1),), ((1, 0), (2, 0xFFFFFFFF)), ((2, 0),),
            ((7, 8),), ((8, 41),), ((9, 1),), ((10, 0),),
            ((11, 2465),), ((12, 1),), ((13, 2463),), ((14, 1),),
            ((15, 1),), ((16, 4097),), ((17, 3),), ((18, 0),),
            ((19, 1),), ((20, 0),), ((20, 2),),
        ):
            with self.subTest(changes=changes):
                dump = _dump(self.good, *changes)
                result = check_review_witness.validate(self.good, dump)
                self.assertFalse(result["passed"])
                self.assertTrue(result["uart"]["complete"])
                self.assertTrue(result["board"]["errors"])

    def test_witness_size_and_overflow(self) -> None:
        """Reject partial dumps, extra bytes and exhausted shadow storage."""
        for dump in (b"", self.dump[:-1], self.dump + b"\0"):
            with self.subTest(size=len(dump)):
                result = check_review_witness.validate(self.good, dump)
                self.assertFalse(result["passed"])
                self.assertTrue(result["uart"]["complete"])
                self.assertIsNone(result["comparison"]["equal"])
        overflow = _dump(self.good * 2)
        result = check_review_witness.validate(self.good, overflow)
        self.assertFalse(result["passed"])
        self.assertIn("witness payload overflow", result["board"]["errors"])

    def test_cli_preserves_inputs_on_success_and_failure(self) -> None:
        """Run the real command line and ensure the evidence stays intact."""
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            uart = root / "capture.bin"
            swd = root / "witness.bin"
            output = root / "report.json"
            swd.write_bytes(self.dump)
            command = [
                sys.executable, "-B", str(_HIL / "check_review_witness.py"),
                "--uart", str(uart), "--witness", str(swd), "--output",
            ]
            for data, expected in ((self.good, 0), (self.short, 1)):
                uart.write_bytes(data)
                run = subprocess.run(
                    command + [str(output)], check=False, capture_output=True
                )
                self.assertEqual(run.returncode, expected, run.stderr)
                report = json.loads(output.read_text(encoding="utf-8"))
                self.assertEqual(report["passed"], expected == 0)
                self.assertEqual(uart.read_bytes(), data)
            denied = subprocess.run(
                command + [str(swd)], check=False, capture_output=True
            )
            self.assertEqual(denied.returncode, 2)
            self.assertEqual(swd.read_bytes(), self.dump)


if __name__ == "__main__":
    unittest.main()
