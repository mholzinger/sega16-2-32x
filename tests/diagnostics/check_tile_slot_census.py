#!/usr/bin/env python3
"""Host checks for the conservative tile-slot placement census."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from tile_slot_census import dma_runs, md_set, md_set2, replay


class TileSlotCensus(unittest.TestCase):
    def refs(self, codes, map_id=7, background=0, color_set=None):
        if color_set is None:
            color_set = map_id
        return [((map_id << 16) | (background << 15) | code,
                 code, color_set, map_id, background) for code in codes]

    def test_shipping_hash_matches_unsigned_sh2_math(self):
        self.assertEqual(md_set(0x1234, 9, 1),
                         (0x1234 ^ (0x1234 >> 7) ^ (9 << 1) ^ 0x2b) & 127)
        self.assertEqual(md_set2(0x3fff, 127, 1),
                         ((((0x3fff * 2654435761) & 0xffffffff) >> 16) ^
                          (127 * 7) ^ 0x55) & 127)

    def test_dma_runs_obey_sixteen_pattern_limit(self):
        self.assertEqual(dma_runs(range(1, 20)), [16, 3])
        self.assertEqual(dma_runs((1, 2, 4, 5)), [2, 2])

    def test_hint_keeps_exact_identity_after_recent_cache_collision(self):
        refs = self.refs((0x100, 0x101, 0x100))
        result = replay(refs, "hint4")
        self.assertEqual(result["claims"], 2)
        self.assertEqual(result["tiles"], 2)

    def test_recent_cache_keeps_live_color_set_aliases_distinct(self):
        # Both color sets resolve to one canonical tag, but their direct-cache
        # indices are different in r60_claim.
        refs = self.refs((0x100,), color_set=2) + self.refs((0x100,), color_set=5)
        result = replay(refs, "shipping")
        self.assertEqual(result["claims"], 1)
        self.assertEqual(result["set_hits"], 1)

    def test_hint_groups_four_consecutive_codes(self):
        result = replay(self.refs(range(0x120, 0x124)), "hint4")
        self.assertEqual(result["claims"], 4)
        self.assertEqual(result["dmas"], 1)
        self.assertEqual(result["largest_run"], 4)


if __name__ == "__main__":
    unittest.main()
