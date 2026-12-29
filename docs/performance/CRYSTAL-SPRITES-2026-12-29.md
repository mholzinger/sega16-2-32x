# Crystal ball and composite sprites

Local flat Launcher candidate `Altered-Beast-Flat-Launcher-7860f574.32x` uses
the [4 MiB player settings](FLAT-LAUNCHER-2026-12-29.md). The reference
player was `03a0edcd`. The changes address three renderer failures.
The existing public builds are unchanged. The final player image matches
the smoke-tested image outside its 48-byte stamp. SHA-256 follows.

`b3ac9a4ced003960fad151b66a5efb37479a9b04c737e5f0410439f546780b0b`

## Crystal ball

In ares NTSC-U, a test-only hook raised bit 5 of the stage-clear byte
at 0xFFF026 on play tick 1464. The normal transition then showed repeated
patterns on black through the entire portrait. Entering the scene directly
from the title gave a clean image and missed this failure.

The 68000 last-consumed counters for both planes jumped from sequence
0x3E to 0x40. The renderer had already updated its shadow, so the static
scene never requested the lost art again. All 2,240 visible map cells
matched. The transparent foreground tile at slot 689 still held nonzero
pixels, and the solid background at slot 504 held fragments of an old
pattern. The issue occurred in a fixed cartridge image with no page changes.

Commit `a4810e93` keeps a direct packet staged until both framebuffer markers
are clear. The master writes A, which carries art for both planes. The slave
completes B once. A previously published sequence no longer reclaims B
while the master is trying to land the next pair. The host test
`tests/diagnostics/check_hold_packet.py` exercises both parities, including
the odd-packet stub and separate delays on A and B.

The settled-scene audit in `tools/tile_vram_audit.py` recomputed expected
patterns using the ROM's decoded tiles, the SH-2 pen map, hardware scroll
and the resident slot tags. The failing timing had 196 of 438 patterns
wrong (11,671 incorrect pixel indices). The combined player with the test
hook had zero wrong cells, invalid descriptors or incorrect pattern pixels
at all ten trigger ticks (1284, 1464, 1560, 1573, 1645, 1802, 1912, 2000,
2116 and 2145). Each run checked 438 patterns.

## Exit into the cave

The outgoing portrait could appear on the left with unfinished scenery
on the right. A full-length portrait triggered at either tick 1284 or
1464 produced seven consecutive split frames. The game dropped bit 5
in its display request at 0xFFF018 a tick before the output latch
reflected it. The next camera position was already being applied.

Commit `7860f574` blanks when either signal is off. Both must be enabled
before the normal fill gate can open. A title without this optional
work RAM address keeps the old port check. Both full-length tests now
give zero split frames. A single partially black scanout remains when
the display goes off. Retest that edge on hardware.

## Zombie and Aggar

Commit `29909a34` revisits overlapping lower layers when a later sprite
record matches its last draw but still requires a repaint. Clearing that
record's old spans could remove the lower sprite's pixels on one framebuffer.
The new check propagates through overlapping retained boxes and leaves
disjoint sprites alone. `tests/diagnostics/check_sprite_recheck.py` covers
both banks and a reverse chain across all 64 records.

The 11,000-frame assisted ares runs used the level1_full tape, held lives,
form 3 from tick 120 and the existing Neff replay scroll-lock shortcut.
The reference and combined runs had identical game-frame counters and
sprite tables at every frame in the two measured intervals. The replay
reached level 2. These are local visual checks with stock ares timing.

| Inclusive video frames | Symptom | Before | After | Distinct flip frames before / after |
|---|---|---:|---:|---:|
| 6034–6309 | Missing purple torso | 27 | 0 | 276 / 276 |
| 8000–9089 | Gray horizontal gap in Aggar | 15 | 0 | 670 / 665 |

The image checks use nearest-neighbour 352 × 243 captures with origin
offset (14, 10). The zombie box [80,170) × [116,164) flagged fewer than
100 pixels with blue above green by more than 12 and red above green by
more than 10. The boss box [241,272) × [110,164) flagged a row with at
least 12 grayscale pixels. Check frames 6163 and 8233 by eye. A red flash
on damage is separate. These checks cover the sampled poses only.

## Recheck

Mike confirmed the visual improvement in play. The [automated sprite
replay](SPRITE-REPLAY.md) reproduces the two combat failures and checks
the repaired route. Run `make check-sprite-unit` for the fast check or
`make check-sprite-replay` with the prepared inputs for the full capture.

Run `python3 tests/diagnostics/check_hold_packet.py` and
`python3 tests/diagnostics/check_sprite_recheck.py` for the CPU-side
checks. All 51 local diagnostic scripts passed. The unmodified player
passed the ares, PicoDrive and stock BlastEm launch checks plus two
instrumented BlastEm runs for DMA and round selection. Cold boot the new ROM
and avoid carrying a save state across builds. Check the crystal fade
both with and without early input. Hardware and FPGA playtests remain
open.

The local evidence directory is `build/crystal-20261229` in the parent
checkout. It includes the timing sweep, traces, assisted replays and
`Comparison.html`. Use the player image for playtests. Probe images have
injected inputs or altered logic.
