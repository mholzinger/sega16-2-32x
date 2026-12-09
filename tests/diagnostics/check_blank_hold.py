#!/usr/bin/env python3
"""Keep long scene loads on the arcade's latch-preserving vblank path."""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / "sh_src/port_l2.c").read_text()


class BlankHoldTest(unittest.TestCase):
    def test_paced_load_does_not_clear_frame_latch(self):
        match = re.search(
            r"PORTCODE byte port_blank_off\(.*?\n\}\n",
            SOURCE,
            re.DOTALL,
        )
        self.assertIsNotNone(match)
        body = match.group(0)
        self.assertIn("port_frame_hold();", body)
        self.assertNotIn("port_frame_wait();", body)

    def test_cold_hold_variant_stays_out_of_full_port_window(self):
        self.assertRegex(SOURCE, r"PORTGAPCODE uint port_frame_hold\(void\)")


if __name__ == "__main__":
    unittest.main()
