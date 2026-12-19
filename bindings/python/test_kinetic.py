"""Unit & NXL compliance tests for the Python ctypes bindings."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kinetic  # noqa: E402


class KineticPythonBindingsTest(unittest.TestCase):
    def test_version_and_info(self) -> None:
        self.assertEqual(kinetic.version(), "kinetic-1.0.0")
        with kinetic.KineticBoard(0) as board:
            info = board.get_info()
            self.assertEqual(info["fw"], "kinetic-1.0.0")
            self.assertEqual(info["arch"], "open-bolt-1sol")
            self.assertEqual(info["nxl_floor_us"], 95239)

    def test_nxl_four_pull_string_and_zero_trailing_shots(self) -> None:
        with kinetic.KineticBoard(0) as board:
            shots: list[int] = []
            prev_sol = False
            pulls = [100_000, 260_000, 420_000, 580_000]

            for t in range(0, 950_001, 500):
                trig = any(p <= t < p + 20_000 for p in pulls)
                ball = True
                if shots and 3_000 <= (t - shots[-1]) < 10_000:
                    ball = False
                inp = kinetic.KineticInputs(
                    trigger_raw=1 if trig else 0,
                    eye_ball_raw=1 if ball else 0,
                    tourney_lock=1,
                    battery_mv=4000,
                )
                out = board.tick(t, inp)
                if out.solenoid_active and not prev_sol:
                    shots.append(t)
                prev_sol = bool(out.solenoid_active)

            self.assertGreaterEqual(len(shots), 5)
            for a, b in zip(shots, shots[1:]):
                self.assertGreaterEqual(b - a, 95239)
            self.assertLessEqual(shots[-1], 780_000)

            telem = board.get_telem(950_000)
            self.assertEqual(telem.session_shots, len(shots))
            self.assertEqual(telem.ramping_active, 0)

    def test_tourney_lock_and_config_crc_roundtrip(self) -> None:
        with kinetic.KineticBoard(0) as board:
            # Unlock -> set custom dwell -> export -> corrupt -> verify recovery
            self.assertEqual(board.set_param("dwell_tenths_ms", 125), "OK")
            blob = board.export_config()
            board.reset(0)
            self.assertTrue(board.import_config(blob, 0))
            self.assertEqual(board.get_config()["dwell"], 125)

            bad = bytearray(blob)
            bad[16] ^= 0xFF
            self.assertFalse(board.import_config(bytes(bad), 0))
            self.assertEqual(board.get_config()["dwell"], 100)

            # Activate tourney lock on tick and verify ROF write rejection
            board.tick(1000, kinetic.KineticInputs(tourney_lock=1, battery_mv=4000))
            self.assertEqual(
                board.set_param("rof_cap_eyes_on_tenths", 180, now_us=1000),
                "ERR TOURNEY_LOCKED",
            )

    def test_smc_dwell_and_fsdo(self) -> None:
        with kinetic.KineticBoard(0) as board:
            # Default profile: 10.0 ms dwell + 1.5 ms FSDO on shot #1 = 11.5 ms
            on_us = None
            off_us = None
            for t in range(0, 40_000, 100):
                inp = kinetic.KineticInputs(
                    trigger_raw=1 if 1000 <= t < 15_000 else 0,
                    eye_ball_raw=1,
                    battery_mv=4000,
                )
                out = board.tick(t, inp)
                if out.solenoid_active and on_us is None:
                    on_us = t
                if not out.solenoid_active and on_us is not None and off_us is None:
                    off_us = t
            self.assertIsNotNone(on_us)
            self.assertIsNotNone(off_us)
            self.assertEqual(off_us - on_us, 11_500)


if __name__ == "__main__":
    unittest.main()
