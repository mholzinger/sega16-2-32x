#!/usr/bin/env python3
"""Keep the Mega Drive/32X ROM-end header field honest.

The value at 0x1A4 is the inclusive end of the cartridge image.  It must
describe the final padded file, not an assumed build layout: mapper-aware
flash cartridges use it when deciding how many 512 KiB pages to load.

    rom_header.py sync-end ROM   rewrite the field from the file length
    rom_header.py check ROM      fail when the field and file disagree
"""
import os
import struct
import sys


ROM_END_OFFSET = 0x1A4
HEADER_BYTES = 0x200


def declared_end(header):
    return struct.unpack_from(">I", header, ROM_END_OFFSET)[0]


def actual_end(size):
    if size < HEADER_BYTES:
        raise ValueError("file is too small to contain a Mega Drive header")
    return size - 1


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("sync-end", "check"):
        raise SystemExit("usage: rom_header.py sync-end|check ROM")

    command, path = sys.argv[1:]
    with open(path, "rb") as src:
        header = src.read(HEADER_BYTES)
    want = actual_end(os.path.getsize(path))
    have = declared_end(header)

    if command == "check":
        if have != want:
            raise SystemExit(
                f"rom header: {path}: declares 0x{have:08X}, "
                f"file ends at 0x{want:08X}"
            )
        print(f"rom header: {os.path.basename(path)}: 0x{have:08X} PASS")
        return

    with open(path, "r+b") as rom:
        rom.seek(ROM_END_OFFSET)
        rom.write(struct.pack(">I", want))
    print(
        f"rom header: {os.path.basename(path)}: "
        f"0x{have:08X} -> 0x{want:08X}"
    )


if __name__ == "__main__":
    main()
