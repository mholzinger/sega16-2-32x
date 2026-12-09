#!/usr/bin/env python3
"""The object census must not mistake simultaneous slots for persistence."""

import os
import sys
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "../.."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import parity_compare as parity


def row(frame):
    return {"frame": frame, "level": 0, "demo": 0, "f028": 1, "scroll": 0}


class CensusPersistenceTests(unittest.TestCase):
    def test_two_slots_in_one_frame_are_one_temporal_sample(self):
        machine = {
            "tl": [row(60)],
            "byframe": {60: row(60)},
            "cs": [(60, 1, 0x8900, 0x8358), (60, 2, 0x8900, 0x8358)],
            "hang": None,
        }
        entry = parity.range_census(machine)[(0, "1-15")][0x8358]
        self.assertEqual(entry[0], 2)
        self.assertEqual(entry[1], 60)
        self.assertEqual(entry[2], {60})
        self.assertLess(len(entry[2]), 2)

    def test_same_handler_in_two_frames_is_persistent(self):
        rows = [row(60), row(120)]
        machine = {
            "tl": rows,
            "byframe": {r["frame"]: r for r in rows},
            "cs": [(60, 1, 0x8900, 0x8358), (120, 2, 0x8900, 0x8358)],
            "hang": None,
        }
        entry = parity.range_census(machine)[(0, "1-15")][0x8358]
        self.assertEqual(entry[2], {60, 120})
        self.assertGreaterEqual(len(entry[2]), 2)


if __name__ == "__main__":
    unittest.main()
