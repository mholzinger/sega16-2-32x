#!/usr/bin/env python3
"""Exercise the visual verdicts without requiring game assets or an emulator."""
import csv
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
import sprite_replay as replay


class SpriteReplayTest(unittest.TestCase):
    def test_zombie_layer_and_fragmentation(self):
        image = Image.new('RGB', replay.SIZE, 'green')
        purple = (146, 55, 180)
        image.paste(purple, (130, 130, 140, 155))
        self.assertIsNone(replay.inspect_frame('zombie', image))
        image.paste('green', (130, 130, 140, 155))
        self.assertIn('missing torso', replay.inspect_frame('zombie', image))
        for x in range(120, 140, 2):
            image.paste(purple, (x, 130, x + 1, 155))
        self.assertIn('fragmented', replay.inspect_frame('zombie', image))

    def test_aggar_hit_flash_and_damage(self):
        image = Image.new('RGB', replay.SIZE, 'gray')
        image.paste('red', (255, 120, 286, 174))
        self.assertIsNone(replay.inspect_frame('aggar', image))
        image.paste('gray', (255, 143, 267, 144))
        self.assertIn('background', replay.inspect_frame('aggar', image))
        image.paste('blue', (255, 120, 286, 174))
        self.assertIn('colors', replay.inspect_frame('aggar', image))
        for x in range(255, 286):
            image.paste((175 + x % 2, 70, 50), (x, 120, x + 1, 174))
        self.assertIn('fragmented', replay.inspect_frame('aggar', image))

    def test_repeated_crystal_pattern_and_blackout(self):
        image = Image.new('RGB', replay.SIZE, (116, 0, 172))
        for x in range(135, 215):
            image.paste((200 + x % 30, 95, 220), (x, 72, x + 1, 154))
        self.assertIsNone(replay.inspect_frame('crystal', image))
        for x in range(135, 215):
            image.paste((200 + x % 8, 95, 220), (x, 72, x + 1, 154))
        self.assertIn('repeated', replay.inspect_frame('crystal', image))
        image.paste('black', (0, 0, *replay.SIZE))
        self.assertIn('backdrop', replay.inspect_frame('crystal', image))

    def test_misaligned_or_missing_input_is_not_a_pass(self):
        digest = hashlib.sha256(bytes(1024)).hexdigest()
        rows = [{'frame': '0', 'gameframe': '40', 'sdram:0x28400:0x400': '00' * 1024},
                {'frame': '1', 'gameframe': '381', 'sdram:0x2fc94:0x2': 'FD02'},
                {'frame': '2', 'sdram:0x2fd42:0x2': '0100'}]
        with patch.multiple(replay, END=3, WINDOWS={'zombie': (0, 0, 40, digest)}, PORTRAIT=(1,)):
            replay.verify_route(rows)
            with self.assertRaisesRegex(ValueError, 'incomplete'):
                replay.verify_route(rows[:-1])
            for i, key, wrong in [(0, 'gameframe', '41'), (0, 'sdram:0x28400:0x400', '01' * 1024),
                                  (1, 'sdram:0x2fc94:0x2', 'FD01'), (2, 'sdram:0x2fd42:0x2', '0000')]:
                with self.subTest(key=key), patch.dict(rows[i], {key: wrong}), self.assertRaises(ValueError):
                    replay.verify_route(rows)

    def test_single_bad_frame_and_incomplete_capture(self):
        table = bytes(1024)
        digest = hashlib.sha256(table * 3).hexdigest()
        windows = {'zombie': (0, 2, 40, digest)}
        with tempfile.TemporaryDirectory() as tmp, patch.multiple(
                replay, END=3, WINDOWS=windows, PORTRAIT=()):
            out = Path(tmp)
            frames = out / 'frames'
            frames.mkdir()
            (out / 'capture.json').write_text(json.dumps(dict(rom='fixture', frames=3)))
            with (out / 'state.csv').open('w') as f:
                writer = csv.writer(f)
                writer.writerow(['frame', 'gameframe', 'sdram:0x28400:0x400', 'sdram:0x2fd42:0x2'])
                for i in range(3):
                    writer.writerow([i, 40 + i, table.hex(), '0100'])
            (out / 'flips.csv').write_text('frame,event\n0,flip\n2,flip\n')
            body = Image.new('RGB', replay.SIZE, 'green')
            body.paste((146, 55, 180), (130, 130, 140, 155))
            for i in range(3):
                body.save(frames / f'{i}.png')
            self.assertEqual(replay.audit(out)['status'], 'PASS')
            # Check every presented frame, including one without a flip.
            Image.new('RGB', replay.SIZE, 'green').save(frames / '1.png')
            result = replay.audit(out)
            self.assertEqual(result['status'], 'FAIL')
            failures = result['scenes']['zombie']['failures']
            self.assertEqual([(r['frame'], r['tick']) for r in failures], [(1, 41)])
            (frames / '1.png').unlink()
            with self.assertRaises(FileNotFoundError):
                replay.audit(out)

    def test_exact_mode_catches_a_single_changed_pixel_outside_the_boxes(self):
        image = Image.new('RGB', replay.SIZE, 'black')
        other = image.copy()
        self.assertIsNone(replay.compare_grid(image, other))
        other.putpixel((13, 30), (0, 0, 1))
        self.assertIn('(13, 30)', replay.compare_grid(image, other))

    def test_geometry_and_frame_count(self):
        with self.assertRaises(ValueError):
            replay.inspect_frame('zombie', Image.new('RGB', (320, 224)))
        frames = [n for _, n in replay.samples()]
        self.assertEqual(len(set(frames)), 1369)
        self.assertEqual(frames, sorted(frames))


if __name__ == '__main__':
    unittest.main()
