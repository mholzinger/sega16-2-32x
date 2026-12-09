#!/usr/bin/env python3
"""The compact tile store must reproduce every logical 8x8 tile exactly."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# gen_tiles.py writes the three files where the rom is built: the out-of-tree port build
# (build/port) when there is one, the tree itself otherwise
SRC = next((d for d in (ROOT/'build/port/sh_src', ROOT/'sh_src') if (d/'tiles_unique.bin').exists()), None)
if SRC is None:
    print('tile dedup: SKIP (no tiles_unique.bin: build the rom first)')
    raise SystemExit(0)
raw = (SRC/'tiles.bin').read_bytes()
unique = (SRC/'tiles_unique.bin').read_bytes()
index = (SRC/'tiles_index.bin').read_bytes()

assert len(raw) % 64 == 0 and len(unique) % 64 == 0
assert len(index) == len(raw) // 32
for logical in range(len(raw) // 64):
    physical = int.from_bytes(index[logical * 2:logical * 2 + 2], 'big')
    assert physical * 64 < len(unique)
    assert raw[logical * 64:logical * 64 + 64] == unique[physical * 64:physical * 64 + 64]
assert len(unique) + len(index) < len(raw)
print('tile dedup: PASS (%d -> %d bytes, %d unique tiles)' %
      (len(raw), len(unique) + len(index), len(unique) // 64))
