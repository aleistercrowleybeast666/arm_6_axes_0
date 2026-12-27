"""Small offline regressions. Run with python tools/arm_sim/test_demo_tracking.py."""
import gc
import json
import struct
from pathlib import Path
import tempfile
import tracemalloc
import unittest

import numpy as np

from demo_tracking import (ArmV14Model, CASES, PROFILES, HOME, encode_cybergear,
                           reference, suite, valid_result)


class DemoTrackingTest(unittest.TestCase):
    def test_mixed_bus_physical_scales_and_signed_feedback(self):
        from firmware_loop import decode, feedback
        commands = np.zeros((5, 6))
        # Actual payloads, no C structs. J1 is at +4 pi, J2 has negative
        # rotor position, speed and torque; both use output-side gains.
        can = struct.pack(">4H", 65535, 0, 65535, 65535)
        uart = b"\xfe\xee\x12" + struct.pack("<hhiHH", -256, -256, -32768, 5120, 410) + b"\0\0"
        self.assertEqual(decode(0x01FFFF01, can, uart, commands), (0, 1))
        np.testing.assert_allclose(commands[:, 0], [4*np.pi, -30., 12., 500., 5.])
        np.testing.assert_allclose(commands[:, 1], [-2*np.pi/6.33, -2*np.pi/6.33, -6.33,
                                                     4*6.33**2, 410*6.33**2/1280])
        packet = feedback(0, 1, *commands[:3])
        self.assertEqual(struct.unpack(">4H", packet[:8]), (65535, 0, 65535, 300))
        self.assertEqual(struct.unpack("<hhi", packet[8:]), (-256, -256, -32768))
        with self.assertRaises(ValueError):
            decode(0x01FFFF02, can, uart, commands)

    def test_repeated_kinematics_does_not_retain_frame_allocations(self):
        model = ArmV14Model()
        q = np.radians(HOME)
        prior = model.fk_all(q)
        expected = np.array(prior)
        prior[0][0, 0] = prior[3][1, 1] = 9.0
        np.testing.assert_array_equal(model.fk_all(q), expected)
        model.gravity_torque(q, payload_kg=.15)
        # Before caching identities this loop retained >10 MiB locally.
        tracemalloc.start()
        try:
            gc.collect()
            start = tracemalloc.get_traced_memory()[0]
            for _ in range(512):
                model.fk_tcp(q)
                model.gravity_torque(q, payload_kg=.15)
            gc.collect()
            growth = tracemalloc.get_traced_memory()[0] - start
        finally:
            tracemalloc.stop()
        self.assertLess(growth, 1024 * 1024)

    def test_timing_and_limits(self):
        from demo_tracking import VMAX, AMAX
        for path, duration in [("demo", 16.712), ("prone", 24.916), ("complete", 41.328),
                               ("complete_dwell", 43.728)]:
            t, q, v, a = reference(path)
            np.testing.assert_allclose(q[-1], q[0], atol=1e-12)
            self.assertAlmostEqual(t[-1], duration)
            # Integer millisecond duration quantisation.
            self.assertLess(np.max(np.abs(v) / VMAX), .1001)
            self.assertLess(np.max(np.abs(a) / AMAX), .1001)
            self.assertEqual(np.max(np.abs(v[[0, -1]])), 0)
        self.assertGreater(np.max(np.abs(reference("stress")[3]) / AMAX), 1.5)
        self.assertLess(np.max(np.abs(reference("limited")[3]) / AMAX), 1)
        step = 60 / 65535
        self.assertAlmostEqual(encode_cybergear(0, step), -.5 * step)
        self.assertAlmostEqual(encode_cybergear(40, step), 30)
        self.assertAlmostEqual(encode_cybergear(-40, step), -30)

    def test_resume_rejects_truncation_wrong_model_parameters_and_mismatched_errors(self):
        from dataclasses import asdict
        with tempfile.TemporaryDirectory() as folder:
            directory = Path(folder)
            tasks = list(suite(directory))
            self.assertEqual(len(tasks), len(set(tasks)))
            task = (CASES["demo"], PROFILES["velocity"], 5, directory)
            summary = directory / "demo-velocity-5.json"
            trace = summary.with_suffix(".npz")
            record = dict(case=asdict(task[0]), profile=asdict(task[1]), substeps=5, seconds=.01,
                          tcp_rms_mm=0, tcp_peak_1ms_mm=0)
            summary.write_text(json.dumps(record))
            q, xyz = np.zeros((11, 6)), np.zeros((11, 3))
            np.savez_compressed(trace, t=np.arange(11)*.001, q=q, ref=q, tau=q,
                                error=np.zeros(11), xyz=xyz, tcp_ref=xyz)
            self.assertTrue(valid_result(task))
            for patch in ({"profile": {}}, {"substeps": 2}, {"tcp_rms_mm": 1}):
                summary.write_text(json.dumps({**record, **patch}))
                self.assertFalse(valid_result(task))
            summary.write_text(json.dumps(record))
            trace.write_bytes(trace.read_bytes()[:60])
            self.assertFalse(valid_result(task))


if __name__ == "__main__":
    unittest.main()
