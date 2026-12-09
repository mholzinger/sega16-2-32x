#!/usr/bin/env python3
"""Pack the tile art from one byte a pixel to four bits a pixel.

    python3 tools/pack_tiles4.py sh_src/tiles.bin sh_src/tiles4.bin

tiles.bin (tools/gen_tiles.py) is 64 bytes a tile, one pen 0-7 a byte. The
output is 32 bytes a tile: a row is one big-endian 32-bit word, eight pens,
the leftmost in the top nibble. The rom carries this form under R60TILES4=1
and unpacks it where it used to read the bytes (sh_src/r60/r60_tiles.h).
"""
import sys

src, dst = sys.argv[1:3]
d = open(src, 'rb').read()
if len(d) % 64 or max(d) > 7:
    sys.exit('pack_tiles4: %s is not 64 bytes a tile of pens 0-7' % src)
out = bytes((d[i] << 4) | d[i + 1] for i in range(0, len(d), 2))
# the pack is lossless: unpack and compare before writing
back = bytearray()
for b in out:
    back += bytes((b >> 4, b & 15))
if bytes(back) != d:
    sys.exit('pack_tiles4: round trip failed')
open(dst, 'wb').write(out)
print('pack_tiles4: %d tiles, %d -> %d bytes' % (len(d) // 64, len(d), len(out)))
