#!/usr/bin/env python3
"""Convert planar tile ROMs to chunky 8bpp for the SH-2 renderer.

Output: sh_src/tiles.bin — 16384 tiles x 64 bytes, row-major, one pen
(0-7) per byte.  The companion unique blob and big-endian uint16 index preserve
the same logical tile numbers while storing identical tiles only once.
Same plane significance as tools/decode_gfx.py.
"""
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parent.parent
import os
GAME = os.environ.get('GAME', 'altbeast')
ROMS = ROOT / 'roms' / GAME
# per-game plane files: each entry is the list of files concatenated into
# one 128KB plane. The Japanese set 7 splits each US plane in two halves
# (byte-equal to the US files; MAME places the halves 0x20000 apart in
# the region, which the SH-2 folds back with a code remap under
# GAME_ALTBEASTJ).
PLANES = {
    'altbeast':  [['opr-11674.a14'], ['opr-11675.a15'], ['opr-11676.a16']],
    'goldnaxe':  [['epr-12385.ic19'], ['epr-12386.ic20'], ['epr-12387.ic21']],   # 3 x 128 KB, one plane each (mame -listxml offsets 0/0x20000/0x40000)
    'altbeastj': [['epr-11722.a14', 'epr-11736.b14'],
                  ['epr-11723.a15', 'epr-11737.b15'],
                  ['epr-11724.a16', 'epr-11738.b16']],
}[GAME]

planes = [b''.join((ROMS / n).read_bytes() for n in files) for files in PLANES]
ntiles = len(planes[0]) // 8
out = bytearray(ntiles * 64)
i = 0
for t in range(ntiles):
    for y in range(8):
        b0, b1, b2 = (p[t * 8 + y] for p in planes)
        for bit in range(7, -1, -1):
            out[i] = (((b2 >> bit) & 1) << 2) | (((b1 >> bit) & 1) << 1) | ((b0 >> bit) & 1)
            i += 1
(ROOT / 'sh_src' / 'tiles.bin').write_bytes(out)
unique = []
numbers = {}
index = []
for offset in range(0, len(out), 64):
    tile = bytes(out[offset:offset + 64])
    number = numbers.get(tile)
    if number is None:
        number = len(unique)
        numbers[tile] = number
        unique.append(tile)
    index.append(number)
if len(unique) > 0x10000:
    raise SystemExit('tile dedup index exceeds uint16')
(ROOT / 'sh_src' / 'tiles_unique.bin').write_bytes(b''.join(unique))
(ROOT / 'sh_src' / 'tiles_index.bin').write_bytes(
    b''.join(struct.pack('>H', number) for number in index))
print(f'tiles.bin: {ntiles} tiles, {len(out)} bytes; '
      f'{len(unique)} unique, {len(unique) * 64 + len(index) * 2} packed bytes')
