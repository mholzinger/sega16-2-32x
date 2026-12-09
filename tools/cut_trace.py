#!/usr/bin/env python3
"""Decode the R60CUTCENSUS plane return trace from a MiSTer or raw ares PNG."""
import argparse
import csv
import functools
import operator
import sys

from PIL import Image

from active_area import RAW, crop_active


def decode(image):
    image = image.convert("RGB")
    if image.size not in ((320, 224), RAW):
        raise ValueError("expected a native MiSTer or raw ares capture")
    image = crop_active(image)
    spans = []
    for y in range(192, 208):
        words = []
        for field in range(9):
            word = 0
            for bit in range(16):
                pixel = image.getpixel((2 * (field * 16 + bit) + 1, y))
                word = (word << 1) | (min(pixel) >= 192)
            words.append(word)
        if not any(words):
            continue
        if functools.reduce(operator.xor, words) != 0x710C:
            raise ValueError(f"trace checksum failed on display row {y}")
        _, vint, tick, prepared, copied, packet_ids, flags, closed, ack = words
        spans.append((vint, tick, flags & 7, prepared, copied,
                      packet_ids >> 8, packet_ids & 255,
                      (flags >> 4) & 3, (flags >> 6) & 1,
                      (flags >> 7) & 1, (flags >> 8) & 3,
                      (flags >> 10) & 3, (flags >> 12) & 1,
                      closed, (ack >> 8) & 3, int(ack == 0), (ack >> 10) & 1))
    if not spans or spans[-1][2] != 0:
        raise ValueError("completed return trace is missing")
    return spans


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture")
    args = parser.parse_args()
    try:
        with Image.open(args.capture) as image:
            spans = decode(image)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"{args.capture}: {exc}\n")
    writer = csv.writer(sys.stdout)
    writer.writerow(("vint", "native_tick", "cut_phase", "prepared", "copied",
                     "a_sequence", "b_sequence", "pending_before_copy",
                     "new_stage", "deferred", "fb_markers", "display_hold",
                     "flip_requested", "close_vint", "md_applied", "timeout", "md_staged"))
    writer.writerows(spans)


if __name__ == "__main__":
    main()
