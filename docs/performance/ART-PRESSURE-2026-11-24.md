# Art-fetch pressure, 2026-11-24

This measurement separates the remaining renderer cadence cost into tile and
sprite work.  It is an ares ranking result, not a hardware frame-rate claim.

## Reproducer

The control is the level-one GOD/tape measurement ROM `tgmblockg01.32x`.
`tools/art_pressure.py` samples the renderer's existing cumulative counters and
classifies a frame as presented only when `DIAG2[11]`, the applied-flip counter,
advances.

```sh
python3 tools/art_pressure.py build/port/rom/tgmblockg01.32x \
  --frames 36000 --start 900 \
  --out build/art-pressure/tgmblockg01-full
```

The trace reports 29,773 presented and 5,327 held intervals (84.82%).  Tile
DMAs are 5.41 times more frequent on held intervals, but are concentrated in
level and cut loads.  During sustained play, sprite work is the larger pressure:
held intervals copy 1.21 times as many baked rows and spend 1.34 times as many
measured copy ticks.

The two smoke windows make the split explicit:

| window | presented | tile DMAs | sprite records | sprite rows | copy ticks / interval |
| --- | ---: | ---: | ---: | ---: | ---: |
| boss transform smoke, frames 30600..30899 | 40.33% | 0 | 1,604 | 89,185 | 24,737 |
| boss death smoke, frames 33500..34199 | 66.00% | 0 | 3,396 | 132,743 | 15,799 |

## Fresh prepared-sprite proof

The installed `sprite_macros.mc1` was packed from a 2026-11-16 capture and made
166 live attempts on the current route without one admission.  A fresh 1 KiB
sprite-table capture of the current route found 216 exact owner-safe smoke
patterns.  Across the two windows, composing the final visible pixels removes
46.65% of scalar framebuffer stores in the offline census.

A 224,284-byte test pack selected 30 current patterns covering 84 observed
frames.  The test-only `tgmmacrocur02.32x` admitted 34 patterns, completed all
34 plans, and recorded zero post-plan failures.  Relative to the control in the
boss-transform window:

| metric | control | fresh packet pack | change |
| --- | ---: | ---: | ---: |
| presented | 40.33% | 44.67% | +4.34 points |
| ordinary sprite copy ticks | 7,421,216 | 5,850,787 | -21.2% |
| ordinary sprite records | 1,604 | 1,321 | -17.6% |
| ordinary sprite rows | 89,185 | 72,477 | -18.7% |

The route did not move: both ROMs reach game tick `0x742F` at host frame 30,649
and `0x81FF` at host frame 34,185.  This is evidence that prepared compositions
remove renderer work; it is not a player candidate or a whole-game parity claim.

## Direct-draw packed assets

MC1 v3 stores four 4-bit source pens in each 16-bit word.  It does not expand
the art into a temporary buffer: the renderer expands each word at the final
framebuffer address and applies the palette bank only to nonzero pens.  This
preserves transparent pixels, record ownership and foreground punch order.

The combined smoke pack is 224,240 bytes.  It contains 326 shared assets and
57 exact patterns representing 163 captured frames.  The previous shared-raw
format could spend approximately the same page budget on only one smoke phase.
The host decoder tests byte-exact output and malformed/truncated input under
ASan and UBSan.

The first live C decoder, `tgmmacron401.32x`, completed the level-one tape with
61 admissions, 61 completed plans and zero post-plan failures.  Relative to
the no-macro control, presentation rose from 40.33% to 46.33% in transform
smoke and from 66.00% to 66.43% in death smoke.  Overall presentation was
84.88%.

## Page-resident SH-2 decoder

The production draw leaf now handles both raw and packed records inside the
existing page-resident closure.  The packed leaf is 184 bytes; the complete
closure is 2,204 bytes, has no external relocations and remains below its
4 KiB slot.  It replaces the C decoder's per-word work without changing the
packet or admission contract.  Its final inner loop keeps the opacity bias and
320-byte row stride in registers, so drawing a packed group performs no
constant load from the cartridge/code page.

On the same deterministic ares route, `tgmmacron402.32x` completed 70
admissions and plans with zero post-plan failures.  Presentation was 85.37%
overall, 47.00% in transform smoke and 66.43% in death smoke.  Game tick
`0x742F` remained at host frame 30,649 and `0x81FF` remained at host frame
34,185, exactly matching the C-decoder candidate.

These are measurement ROMs with a fixed tape, not player candidates.  The
matched MiSTer timing-overlay A/B sampled equivalent dense smoke frames.  In
entrance smoke the C packed decoder averaged 2.87 vblanks per renderer pass;
the page-resident SH-2 leaf averaged 2.05.  In death smoke the same comparison
was 4.03 versus 2.99.  The pictures remained clean and the measured V-int body
stayed in the same approximately 1,200--1,360-cycle range.  The sampled pass
cost therefore fell about 29% and 26% without moving work into V-int.

## Next engine step

The current combined pack is selected strictly by saved stores per added byte.
That naturally spends most of the page on transform smoke: 48 selected
patterns cover that phase, while 9 cover boss-death smoke.  After the hardware
A/B, the packer gained generic, non-overlapping tick-range weights.  A 3:4
entrance/death test selected 36 and 24 patterns.  It improved death-smoke
presentation from 66.43% to 66.86%, but reduced entrance smoke from 47.00% to
44.67%; overall presentation was effectively flat at 85.33%.  That policy is
too aggressive to promote, but proves death coverage can be bought without a
larger page.  The constant-resident leaf kept both window counts and milestones
exact and raised that test's overall presentation slightly to 85.35%.

A milder 4:5 policy reached 70.00% in death smoke and 85.41% overall, but still
reduced entrance smoke to 44.67%.  A gentle 7:8 policy restored entrance smoke
to 46.67%, but death smoke returned to 66.29% and overall presentation fell to
85.32%.  Since entrance smoke is the primary player-facing health check, the
unweighted 47.00% / 66.43% pack remains the player candidate.  Keep the weight
mechanism as an engine facility; use it when packet pages can switch by phase
or level instead of forcing both stress scenes to compete for one 224 KiB pool.

Tile prepared blocks remain the companion path for level and cut transitions.
They are not the next sustained-play bottleneck.

## Phase-specific working-set page prototype

Reweighting cannot recover both stress windows within one asset pool.  Packed
independently, entrance smoke uses 224,120 bytes for 56 patterns / 154 captured
frames; death smoke uses 221,900 bytes for 60 patterns / 126 captured frames.
An even half-page split covers only 77 and 67 frames, so it is worse than the
combined pack for the primary entrance metric.

The opt-in `R60MACROPACKETS2` path therefore adds one complete 512 KiB physical
working-set image after the level-art pages.  Both images have the same atlas,
virtual addresses and byte-identical 4 KiB code region.  Only their verified
MC1 pools differ.  The title event classifier maps page 7 for entrance smoke
and the new page for death smoke; the normal generation/lease boundary clears
all retained page identities.  The 68K sound lane explicitly treats the new
page's prefix as sound page 8.  The page number is derived from the configured
level-page count rather than fixed to Altered Beast's two-page layout.

`phasepacks01.32x` completed the deterministic level-one route with 71
admissions, 71 plans and zero post-plan failures.  Presentation was 47.33% in
entrance smoke, 68.43% in death smoke and 85.43% overall, versus 47.00%,
66.43% and 85.37% for the one-page assembly candidate.  The first playable
tick starts one host frame later and that constant offset remains unchanged
through both mapper switches; no extra game tick is lost at either event.

The interactive launcher candidate is `phaseplayer01.32x`, 6,291,456 bytes,
SHA-256 `faace022ed477bab77b4da2bda4b4b6e6ee2f7f29c8b581af7d1ff47c374a191`.
It passed a headless launcher boot and a native MiSTer cold-launch screenshot.
Gameplay and smoke/audio on the MiSTer remain a player acceptance gate before
this optional second input becomes the default line.
