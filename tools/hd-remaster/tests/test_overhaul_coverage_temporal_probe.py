"""Synthetic, no art files: independent temporal diagnostic contracts."""
from pathlib import Path
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "overhaul"))
import coverage_temporal_probe as temporal


class TemporalProbeTest(unittest.TestCase):
    def test_exact_group_rejects_missing_and_extra(self):
        with tempfile.TemporaryDirectory() as root:
            folder = Path(root)
            for i in range(temporal.FRAME_COUNT - 1):
                (folder / f"wt{i:02d}.ozj").touch()
            with self.assertRaisesRegex(ValueError, "wt31.ozj"):
                temporal.numbered_inputs(folder, ".ozj")
            (folder / "wt31.OZJ").touch()
            self.assertEqual(temporal.numbered_inputs(folder, ".ozj")[-1].name, "wt31.OZJ")
            (folder / "wt32.ozj").touch()
            with self.assertRaisesRegex(ValueError, "wt32.ozj"):
                temporal.numbered_inputs(folder, ".ozj")

    def test_duplicate_frames_and_mixed_scales_are_rejected(self):
        rng = np.random.default_rng(100)
        frames = [
            temporal.Frame(str(i), str(i), rng.integers(0, 255, (64, 64, 3), dtype=np.uint8))
            for i in range(32)
        ]
        self.assertEqual(temporal.require_group(frames, stock=True), 64)
        dup = frames[:-1] + [temporal.Frame("duplicate", "different container", frames[0].rgb)]
        with self.assertRaisesRegex(ValueError, "duplicated"):
            temporal.require_group(dup)
        mixed = frames[:-1] + [temporal.Frame("wrong size", "new", np.zeros((128, 128, 3), np.uint8))]
        with self.assertRaisesRegex(ValueError, "mixes rectangle"):
            temporal.require_group(mixed)

    def test_circular_phase_and_last_first_edge(self):
        rng = np.random.default_rng(11)
        base = rng.integers(32, 224, (64, 64, 3), dtype=np.uint8)
        self.assertEqual(temporal.relative_phase(base, np.roll(base, (1, -4), axis=(0, 1)))[0], [-4, 1])
        stock = [base, base + 2, base + 4]
        steps = temporal.transitions(stock)
        self.assertEqual(len(steps), 3)
        self.assertEqual(steps[-1]["rgb_mae"], 4)
        comparison = [dict(item) for item in steps]
        comparison[-1]["rgb_p95"] += 4
        self.assertEqual(
            temporal.transition_issues(steps, comparison, [([0, 0], 1.0)] * 3),
            ["transition 02: transition tail changed"],
        )


if __name__ == "__main__":
    unittest.main()
