# Bare 4 MiB background DMA test

**Hardware candidate only.** Use `Altered-Beast-Bare-WRAM-97dd5ec2.32x` on
a console that showed intact sprites and a missing or garbled background.
Leave the current release and the launcher unchanged. No original 32X or
MiSTer result is available for this build.

## What this isolates

The [Packed ZBProofs](PACKED-ZB-PROOFS-2026-12-28.md) player uses a flat
4 MiB cart. Its usual plane queue already resides in Genesis work RAM.
A display hold, a direct packet or a cut can still feed the Genesis VDP
an address in the 32X framebuffer. In our BlastEm build the normal DMA
decoder returns a work RAM mirror there. That reproduces the damaged
scenery with sprites intact. This is a plausible explanation for the
hardware report. The experiment establishes the emulator behavior only.

Build the same Bare Packed Idle96 player with `R60ZBPROOFS=1` and add
`R60WRAMDMA=1` to PORT_EXTRA. It requires `R60WRAMPLANES=1` and
`PALFIRST=1`. No launcher, forced inputs or replay code. Disabling the
new option reproduces the 8ec2e8d4 player outside the 48-byte build stamp.

* The 68000 still reads the framebuffer. It copies direct tile runs,
  single tiles and name-table segments into a 64-word scratch row before
  starting each VRAM DMA. Already queued data goes straight to the VDP.
* Direct palettes use the existing pending buffer. Check the safe CRAM
  window after copying. CPU scroll writes and SH-2 code are unchanged.
* The row starts at 0xff4a20. BSS ends at 0xff4b30, 208 bytes below
  0xff4c00. The ROM image ends at 0x1dfeec, 276 bytes below 0x1e0000.
  Recheck both before growing either buffer or code.

## Evidence

Instrumented BlastEm, same scripted credit and first start. Count every
VDP DMA source word before address decoding. Toggle only the decoder
for word addresses 0x420000 through 0x42ffff (byte addresses 0x840000
through 0x85ffff) between mirror and framebuffer behavior.

| ROM and decoder | Frames | FB words | Work RAM words | Other | End tick |
|---|---:|---:|---:|---:|---:|
| 8ec2e8d4 mirror | 2352 | 94825 | 9576 | 0 | 511 |
| WRAM either, per run | 2352 | 0 | 106103 | 0 | 511 |
| 97dd5ec2 either, per run | 6000 | 0 | 126673 | 0 | 2335 |

The stamped ROM matched the shorter test build except for its stamp.
Both mappings produced identical RGB at 419, 680, 1000, 1500, 2149 and
2350. The title, attract scenery and first stage were restored. The
longer run extends the DMA count, not the screenshot coverage.

**Rejected copy loop.** A generic volatile C copy eliminated FB DMA
but left 157 wrong plane A cells in six rows at both 1500 and 2149.
Four postincrement MOVE.L instructions per eight words plus a word tail
cleared these mismatches without extending a timeout. Compare VRAM at
0xc000 and 0xe000 with the SH-2 shadow at 0x060009c8, excluding invalid
0xffff and released 0x0400 entries. Delaying the start input by 1, 7,
23, 48, 90 or 120 frames gave zero differing valid cells in all twelve
samples at 1650 and 1840. Check for stripes on a slower real setup.

All 49 host diagnostics passed, including 6,425 transfer cases and
palette tests across all 256 beam values. The host mock replaces the
68000 moves and does not model timing. The 2,250-frame ares demo matched
MAME object and sprite samples 237/237 and 175/175. Objects, priorities,
score and entry RAM matched the control on all 1,631 shared keys.
Three of five full captures matched. Frame 600 differed on row 241 and
1360 in a 64 × 16 rectangle. This is not a full visual or game clear.

## Delivery on modified ares

Same normal input, frames 1800–4799. The bus settings were
`bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78`. Count frames containing
a flip once. Subtract the matching 1,800-frame profile for pooled stalls.

| Metric | Packed ZBProofs | WRAM |
|---|---:|---:|
| Flip frames per 1,000 | 596 / 699 / 974 | 609 / 702 / 894 |
| Flip frames | 2,269 | 2,205 |
| Three-frame gaps / longer gaps | 47 / 0 | 60 / 0 |
| Ending tick | 3,924 | 3,927 |
| Modeled SDRAM stall cycles | 250,927,723 | 250,512,633 |

The WRAM run had 64 fewer flip frames (2.8%). Gameplay diverged.
Only 67 of 2,997 shared unique ticks had identical sprite tables, with
38 and 44 flip frames respectively. This does not isolate a 68000 copy
cost or predict console speed. FEN warnings remain in the ares log.

## Handoff

Local artifacts live under `build/wram-dma-20261229/`. See
`comparison.html`, `release-test.log`, `suite.log`, `validate.py`,
`scan.py`, `sweep_stats.py`, `stats.py` and `verify.py`.
The tester ZIP contains the 4,194,304-byte ROM and instructions.

SHA-256 of ROM
`7877b0cd2ccf9c389119a65c435f60afb9028e01d68559baa0dc84602ee4c100`

Cold boot both Bare ROMs on the same console and cart. Compare title,
attract mode, Round 1 scroll, the first transformation and reset.
Record console, region, cart, firmware and first bad scene. If the
title is restored but horizontal bands persist, trace plane packet
ownership during display holds before changing mapper code.
