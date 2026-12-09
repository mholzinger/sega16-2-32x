#!/usr/bin/env python3
"""Known conversion, map parsing, snapshot and placement cases."""
import struct
import sys
import tempfile
import unittest
from argparse import Namespace
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from tile_generation_map import (c_array, physical_code, placement_order,
                                 snapshot, tgm1_lookup, tgm2_lookup,
                                 tile_at, vdp_pattern, verify_prefixes)


class TileGenerationMap(unittest.TestCase):
    def test_source_addressing_and_plane_zero(self):
        self.assertEqual(physical_code(0x9123, 2), 0x2123)
        source = bytes(range(8)) * 8
        pen_map = bytes((7, 6, 5, 4, 3, 2, 1, 0))
        foreground = vdp_pattern(source, pen_map, False)
        background = vdp_pattern(source, pen_map, True)
        self.assertEqual(foreground[:4], bytes.fromhex("06543210"))
        self.assertEqual(background[:4], bytes.fromhex("76543210"))

    def test_c_array_and_page_selection(self):
        with tempfile.TemporaryDirectory() as tmp:
            header = Path(tmp) / "maps.h"
            header.write_text("static const unsigned char mdr_s_map[1][8] = {\n"
                              " { 0, 1, 2, 3, 4, 5, 6, 7 }\n};\n")
            self.assertEqual(c_array(header, "mdr_s_map", 8),
                             [list(range(8))])
        pages = [page for page in range(4) for _ in range(2048)]
        self.assertEqual([tile_at(pages, 0x3210, col, row, 4)
                          for col, row in ((0, 0), (64, 0), (0, 32), (64, 32))],
                         [0, 1, 2, 3])

    def test_snapshot_lookup_and_macro_dedup(self):
        with tempfile.TemporaryDirectory() as tmp:
            prefix = Path(tmp) / "ev_1"
            tilemap = bytearray(4096)
            # Two source aliases render identically: solid source pen one.
            struct.pack_into(">HH", tilemap, 0, 1, 2)
            text = bytearray(4096)
            struct.pack_into(">H", text, 0x740 * 2, 0)
            struct.pack_into(">H", text, 0x741 * 2, 0)
            struct.pack_into(">H", text, 0x74c * 2, 192)
            struct.pack_into(">H", text, 0x74d * 2, 192)
            wram = bytearray(16384)
            art = bytearray(16384 * 64)
            art[64:128] = bytes([1]) * 64
            art[128:192] = bytes([1]) * 64
            Path(f"{prefix}_tilemap.bin").write_bytes(tilemap)
            Path(f"{prefix}_text.bin").write_bytes(text)
            Path(f"{prefix}_wram.bin").write_bytes(wram)
            args = Namespace(valid_pages=1, bank_offset=0x3095,
                             round_offset=0x3142, coverage="visible",
                             map_source="static")
            patterns = {}
            aliases, frequency = defaultdict(set), Counter()
            lookups, macros, adjacency = Counter(), Counter(), Counter()
            report = snapshot(prefix, art, [list(range(8)) * 128], args,
                              patterns, aliases, frequency, lookups,
                              macros, adjacency)
            self.assertEqual(report["round_table"], 0)
            self.assertEqual(len(patterns), 1)
            self.assertEqual(len(aliases[0]), 4)  # two codes x two plane-zero rules
            self.assertEqual(len(lookups), 4)  # two aliases on each plane
            self.assertTrue(macros)

            args.coverage = "selected-pages"
            patterns = {}
            aliases, frequency = defaultdict(set), Counter()
            lookups, macros, adjacency = Counter(), Counter(), Counter()
            selected = snapshot(prefix, art, [list(range(8)) * 128], args,
                                patterns, aliases, frequency, lookups,
                                macros, adjacency)
            self.assertEqual(selected["planes"][0]["covered_cells"], 2048)
            self.assertEqual(selected["planes"][0]["nonblank_cells"], 2)

    def test_live_snapshot_uses_canonical_map_owner(self):
        with tempfile.TemporaryDirectory() as tmp:
            prefix = Path(tmp) / "live"
            tilemap = bytearray(4096)
            struct.pack_into(">H", tilemap, 0, 1 | (5 << 6))
            text = bytearray(4096)
            struct.pack_into(">H", text, 0x740 * 2, 0)
            struct.pack_into(">H", text, 0x741 * 2, 0)
            struct.pack_into(">H", text, 0x74c * 2, 192)
            struct.pack_into(">H", text, 0x74d * 2, 192)
            wram = bytearray(16384)
            art = bytearray(16384 * 64)
            art[321 * 64:322 * 64] = bytes(range(8)) * 8
            smap = bytearray(1024)
            smap[9 * 8:9 * 8 + 8] = bytes((1, 2, 3, 4, 5, 6, 7, 8))
            mapid = bytearray(range(128))
            mapid[5] = 9
            sline = bytearray(128)
            sline[5] = sline[9] = 1
            for name, value in (("tilemap", tilemap), ("text", text),
                                ("wram", wram), ("smap", smap),
                                ("mapid", mapid), ("sline", sline)):
                Path(f"{prefix}_{name}.bin").write_bytes(value)
            args = Namespace(valid_pages=1, bank_offset=0x3095,
                             round_offset=0x3142, coverage="visible",
                             map_source="live")
            patterns = {}
            aliases, frequency = defaultdict(set), Counter()
            lookups, macros, adjacency = Counter(), Counter(), Counter()
            report = snapshot(prefix, art, None, args, patterns, aliases,
                              frequency, lookups, macros, adjacency)
            self.assertEqual(report["map_source"], "live")
            self.assertEqual(len(patterns), 2)  # plane-zero rule differs
            self.assertEqual({key[0] for key in lookups}, {0x12345678})
            self.assertEqual({key[1] for key in lookups}, {321})
            by_id = {pattern_id: pattern for pattern, pattern_id in patterns.items()}
            generated = {key[:-1]: by_id[key[-1]] for key in lookups}
            verified = verify_prefixes([prefix], art, None, args, generated)
            self.assertEqual(verified["reference_hit_percent"], 100.0)
            self.assertEqual(verified["missing_references"], 0)
            missed = verify_prefixes([prefix], art, None, args, {})
            self.assertEqual(missed["hit_references"], 0)
            self.assertGreater(missed["missing_references"], 0)

    def test_weighted_neighbors_are_placed_together(self):
        order = placement_order(4, Counter({0: 10, 1: 9, 2: 2, 3: 1}),
                                Counter({(0, 2): 20, (1, 3): 10}))
        positions = {value: index for index, value in enumerate(order)}
        self.assertEqual(abs(positions[0] - positions[2]), 1)
        self.assertEqual(abs(positions[1] - positions[3]), 1)

    def test_placement_preserves_the_strongest_whole_path(self):
        adjacency = Counter({(0, 1): 100, (0, 2): 90,
                             (1, 2): 80, (2, 3): 70})
        order = placement_order(4, Counter({0: 4, 1: 3, 2: 2, 3: 1}),
                                adjacency)
        positions = {value: index for index, value in enumerate(order)}
        retained = sum(weight for (left, right), weight in adjacency.items()
                       if abs(positions[left] - positions[right]) == 1)
        self.assertEqual(sorted(order), list(range(4)))
        self.assertEqual(retained, 260)

    def test_tgm1_direct_lookup_and_miss(self):
        lookups = Counter({(0, 3, 0x80, 0, 0): 5,
                           (0, 3, 0x81, 0, 1): 2})
        blob, info = tgm1_lookup(lookups, {0: 1, 1: 0}, 2)
        magic, tables, groups, patterns, _reserved, index_at, bases_at, entries_at = \
            struct.unpack_from(">4sHHHHIII", blob)
        self.assertEqual((magic, tables, groups, patterns), (b"TGM1", 1, 1, 2))
        self.assertEqual(info["entries_offset"], entries_at)
        block = struct.unpack_from(">H", blob, index_at + 3 * 2)[0]
        self.assertEqual(struct.unpack_from(">H", blob, bases_at + block * 2)[0], 2)
        self.assertEqual(struct.unpack_from(">H", blob, entries_at + block * 128)[0], 1)
        self.assertEqual(struct.unpack_from(">H", blob, entries_at + block * 128 + 2)[0], 0)
        self.assertEqual(struct.unpack_from(">H", blob, index_at + 4 * 2)[0], 0xffff)

    def test_tgm2_live_direct_lookup_and_miss(self):
        # Verify exact map identity, not a transient colour-set number, selects
        # one sparse 64-code block and then the generated pixels directly.
        lookups = Counter({(0x01234567, 0x80, 0, 0): 5,
                           (0x89abcdef, 0x81, 1, 1): 2,
                           (0x11111111, 0x82, 0, 2): 1})
        blob, info = tgm2_lookup(lookups, {0: 2, 1: 0, 2: 1}, 3)
        (magic, version, maps, blocks, patterns, _reserved, maps_at,
         index_at, entries_at) = struct.unpack_from(">4sHHHHIIII", blob)
        self.assertEqual((magic, version, maps), (b"TGM2", 1, 3))
        self.assertEqual((blocks, patterns, maps_at), (3, 3, 28))
        self.assertLess(index_at, entries_at)
        self.assertEqual(len(blob), entries_at + blocks * 64 * 2)
        self.assertEqual(info["find"](0x01234567, 0x80), 2)
        self.assertEqual(info["find"](0x89abcdef, 0x4081), 0)
        self.assertEqual(info["find"](0x89abcdef, 0x0081), 0xffff)


if __name__ == "__main__":
    unittest.main()
