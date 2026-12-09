# Tile generation and cart-placement map

2026-11-21. This began as a build-time measurement and generator. The optional
`R60TILEGEN` runtime experiment described below now consumes its output; the
shipping line is still unchanged.

## Correct runtime identity

The first TGM1 pass used `pal_rounds_md.h` and keyed patterns by round and
colour-set number. That was useful as a comparison with the old bake, but it is
not the current renderer's identity: `pal_rounds_md.h` is no longer a runtime
input. R60 dynamically packs palette pens into `r60_smap`, and `md_tag` names
the canonical row through `r60_mapid`.

The live generator now keys an exact generated pattern by:

```
(eight packed pens from r60_smap[r60_mapid[cset]], physical tile code, plane-zero rule)
```

That identity is independent of level number, colour-set aliases and palette
plan renumbering. `tools/capture_tile_generation.py` resolves the moving R60
symbols from the exact ROM listing and captures the tile pages, text registers,
WRAM bank, live pen maps, canonical map IDs and active-set flags. It supports
exact cold-final captures and a single-route mode. The latter was checked by
comparing all six output regions at frames 10 and 8,000 against independent
cold-final captures; every byte matched.

## TGM2 direct layout

`tools/tile_generation_map.py` defaults to live captures and emits TGM2. It
does not hash on every tile. The palette planner can resolve each active packed
map once when the plan changes, after which a tile lookup is:

1. `index[generated_map][foreground_or_background][physical_code >> 6]`;
2. the low six code bits select one 16-bit pattern index in that sparse block;
3. `0xFFFF` at either stage uses today's inline converter.

The binary contains a packed-map dictionary, the direct block index, and only
the populated 64-code blocks. Its canonical pattern pool is a separate stream
of exact 32-byte Mega Drive VDP patterns. Every emitted lookup is replayed from
the decoded source art and live pen map before either file is written.

The initial four-checkpoint level-one sample produced:

| measurement | result |
| --- | ---: |
| selected-page nonblank references | 17,920 |
| exact live lookup entries | 1,216 |
| distinct packed pen maps | 6 |
| populated 64-code blocks | 28 |
| exact generated VDP patterns | 1,150 |
| generated pixel pool | 36,800 bytes |
| TGM2 direct lookup | 9,780 bytes |
| pattern + lookup bundle | 46,580 bytes |
| source aliases that fail exact replay | 0 |

The 35-checkpoint training half of a 500-frame level-one route census then
produced:

| measurement | result |
| --- | ---: |
| selected-page nonblank references | 235,230 |
| exact live lookup entries | 2,353 |
| distinct packed pen maps | 10 |
| populated 64-code blocks | 47 |
| exact generated VDP patterns | 2,207 |
| generated pixel pool | 70,624 bytes |
| TGM2 direct lookup | 16,324 bytes |
| pattern + lookup bundle | 86,948 bytes |
| source aliases that fail exact replay | 0 |

The 35 interleaved checkpoints were held out of generation. They contributed
239,277 references across 1,781 identities: 239,277 exact hits, zero misses and
zero wrong-pattern hits. This is strong level-one route coverage, not a sizing
promise or whole-game proof.

A focused 50-frame census then checked transformation, boss-death smoke and the
round transition. Transformation and death smoke were already exact. Frames
34,800 and 34,850 exposed 437 missing identities while the crystal-ball cut
temporarily selected tile bank 2; there were still zero wrong hits. Adding only
frame 34,800 to generation made frame 34,850 exact. The resulting 36-sample
bundle contains 2,639 patterns and 2,790 identities in 102,696 bytes. Its 45
held-out route and transition checkpoints contribute 302,547 references across
2,696 identities: every reference hits exact bytes, with zero misses and zero
wrong-pattern hits.

## All observed levels and attract

The existing 68K options screen supplied zero-code-cost later-level probes. Four
small input tapes hold B at cold boot, select rounds 2-5, and return to the
arcade; WRAM captures prove the selected zero-based level and round from frame
1,500 through frame 8,000. This avoided restoring the old `PORTROUND` code: that
probe grew the already-full `.portcode` by 124 bytes and correctly failed the
art-window linker fence.

The combined live corpus contains 105 generation checkpoints: the complete
level-one route and transitions above, alternating checkpoints from the first
6,500 game frames of levels 2-5, and alternating 100-frame attract checkpoints.
Short attract scenes exposed four valid palette-line assignments on successive
cycles. Training the first four made the fifth cycle at frame 14,700 an exact
held-out hit, proving that observed sequence closed rather than growing without
bound.

| measurement | result |
| --- | ---: |
| selected-page nonblank references | 559,461 |
| exact live lookup entries | 8,224 |
| distinct packed pen maps | 26 |
| populated 64-code blocks | 151 |
| exact generated VDP patterns | 7,708 |
| generated pixel pool | 246,656 bytes |
| TGM2 direct lookup | 46,084 bytes |
| pattern + lookup bundle | 292,740 bytes |
| optional 32x32 descriptor dictionary | 65,376 bytes |
| source aliases that fail exact replay | 0 |

The 107 held-out checkpoints contain 608,706 references across 8,160 identities.
All 608,706 references hit exact generated bytes: zero misses and zero wrong
patterns. The pattern-plus-lookup bundle fits within one 512K page; even the
optional macro dictionary would leave it below that boundary. This is exact
coverage of the observed corpus, not an exhaustive proof of every later boss,
death, continue, regional or DIP-switch path.

### Dirty-heavy transformation extension

The ordinary 500-frame route sampling missed transient flame maps in the
mid-level beast transformation. A forced level-one cut at game tick 4,096 made
the gap measurable: at stable wall frame 5,102 the original runtime table had
4,998 generated hits, 154 identity misses and 1,001 packed-map misses. Capturing
that one stable cut state added 159 lookup entries, three populated blocks and
156 patterns:

| measurement | original corpus | cut-extended corpus |
| --- | ---: | ---: |
| generation checkpoints | 105 | 106 |
| exact live lookup entries | 8,224 | 8,383 |
| populated 64-code blocks | 151 | 154 |
| exact generated VDP patterns | 7,708 | 7,864 |
| pattern + lookup bundle | 292,740 bytes | 300,172 bytes |
| old 608,706 held-out references wrong or missing | 0 | 0 |

Rebuilding the same forced cut with the extended table moved exactly those 159
states onto the prepared path: hits rose to 5,157 and packed-map misses fell to
842; identity misses stayed 154 and malformed-table guards stayed zero. At the
same stable frame, an independent reconstruction of all 1,012 clean tagged
resident tiles from compact source art and the live pen rows found zero wrong
32-byte VRAM patterns and no dirty tiles pending.

The entry and exit were also captured frame-by-frame against the accepted
pre-TGM forced cut. After cadence alignment, 484 of 510 active frames were
byte-exact to an accepted baseline frame; every exit frame was represented.
The two new entry states were the staged face reveal, not mixed-colour or
misplaced tiles. The probe had to remove `sprite_build_depth_banded` from the
measurement-only hot set to fit forced-cut instrumentation, so this result is a
visual and pixel-correctness proof, not a cadence or speed comparison.

The measured build carries 698,432 bytes of deduplicated source tiles and a
32,768-byte logical index (731,200 bytes total). The runtime experiment enables
the existing exact 4bpp source form, reducing the source pixels to 349,216
bytes, and places TGM2's 292,740-byte lookup and patterns beside it. This is a
net reduction of 56,476 bytes before code and alignment. It needs no additional
mapper page and leaves the full source index and compact pixels available for
every miss. Only exhaustive route coverage could justify pruning that fallback.

## 32x32 placement map

The generator also interns aligned 32x32 world macros as sixteen references to
canonical 8x8 patterns. It never copies a 1,024-byte square for every block.
This preserves the VDP's native pattern/name-table model while exposing larger
units to source placement and preparation.

The placement pass weights horizontal and vertical neighbours within each
observed macro. Its original one-ended greedy walks retained 48.30% of the
cut-extended corpus's weighted neighbour edges as consecutive cart patterns.
The current pass instead constructs a maximum-weight forest of paths: each
pattern gets at most two cart neighbours and cycle-forming edges are rejected.
It retains 50.64% with the same 251,648-byte pattern pool and 48,524-byte
lookup. Exact replay and all 608,706 held-out references remain clean.

This is only a cart-layout improvement. At the stable forced-transformation
sample, the existing destination batching sent 6,163 nonzero patterns in 4,497
data DMAs (1.37 patterns per DMA), including 1,474 multi-pattern runs with a
largest run of five. The generated pool order can make source reads within
those runs more sequential, but the runtime still allocates VRAM slots
independently. Reducing the DMA count further requires a block-aware slot claim
that preserves deduplication and eviction correctness; cart adjacency by itself
is not claimed as that reduction.

### Conservative destination-slot experiment

`tools/tile_slot_census.py` replays the shipping two-set allocator, recent-key
cache, reserved slots and 16-pattern DMA batching against live captures.  It
rejects layouts before they enter the renderer.  Replacing a candidate set with
generated-pattern groups looked attractive but was unsafe: grouping eight
codes modeled 40.86% fewer DMAs while raising last-resort claims from 8 to
3,454 over the 106-state corpus.  Four-code grouping still raised them to 413.
Neither layout was put in a ROM.

`R60TILEBLOCK=1` is the bounded alternative.  It leaves both shipping candidate
sets and every eviction rule unchanged.  On a recent-key miss it checks one
stable preferred slot derived from `(physical_code / 4, canonical map id,
plane)`; only an empty preferred slot can be claimed.  A later lookup checks
that exact key before the normal sets, preserving deduplication.  A generated
pattern id is deliberately not used because palette recolouring can change the
pattern while the resident slot key remains valid and dirty.

The capture replay predicts 12,328 versus 12,920 DMAs (4.58% fewer), identical
52,411 claims, and one versus eight last-resort claims.  The live no-launcher
7,200-frame A/B is stronger:

| measurement | `tgmrun03` control | `tgmblockrun01` |
| --- | ---: | ---: |
| submitted patterns | 20,834 | 20,207 |
| data DMAs | 11,702 | 9,039 |
| patterns per DMA | 1.78 | 2.24 |
| multi-pattern runs | 3,559 | 3,174 |
| largest run | 5 | 7 |

That is 22.76% fewer data DMA commands at this wall-frame endpoint, plus 3.01%
fewer submitted patterns.  At frame 1,200 an independent reconstruction checked
2,280 visible name-table cells and 411 resident patterns (26,304 pixels): zero
wrong cells, zero wrong pixels and no invalid descriptors.  Temporal windows
presented 50/59 and 56/59 changed frames.  The strict attract gate then matched
every live arcade object record at all 20 ticks with a clock ratio of x1.003.
The embedded game-tick level-one route retained the accepted boss
transformation at tick `742F`, round clear at `81FF`, full scroll `0x18C0`, and
entered level two.  All 27 gameplay milestones were reached, no hang occurred,
and all 24 event snapshots completed; the final health record has zero missed
dispatches and zero missed targets.  (The frame-five snapshot precedes health
initialisation and is not a health sample.)  The route recorded 52 stalled game
frames versus the arcade corpus's 56.  The parity
wrapper's four failures are its known host-frame input grading applied to a ROM
whose tape is embedded and game-tick keyed; no gameplay milestone failed.
These are headless results, not a hardware-speed claim.

The player candidate is `build/port/rom/tgmblock01.32x` (5.5 MiB, SHA-256
`6e0086f8073951a5043afacb20eb337c880ba2363943a0605a6a4f2308885a4a`).
Its `.cmd` records the complete recipe and hashes every untracked input.  It is
not promoted until a hardware play pass confirms the headless result.

## Historical static comparison

`--map-source static` retains the TGM1 audit mode explicitly. Across the old
five-level MAME event corpus it measured 3,949 table lookups, 3,624 canonical
patterns, a 115,968-byte pool and a 13,114-byte lookup. Those figures compare
well with the former 486,144-byte `tiles_md.bin` bake, but they must not be used
as current-runtime coverage: the live palette packer can choose different pen
rows.

## Commands

Capture one route without rebooting at every sample:

```sh
python3 tools/capture_tile_generation.py build/port/rom/g7flameg.32x \
  --route-frames 35000 --every 500 \
  --out build/tile-generation-live/g7flameg-route500
```

Generate the exact live pool and lookup from selected capture prefixes:

```sh
python3 tools/tile_generation_map.py \
  build/tile-generation-live/g7flameg-route500/f500 \
  build/tile-generation-live/g7flameg-route500/f1000 \
  --coverage selected-pages \
  --out build/tile-generation-live/route-map.json \
  --emit-bin build/tile-generation-live/route-patterns.bin \
  --emit-lookup build/tile-generation-live/route-map.tgm
```

`tests/diagnostics/check_tile_generation_map.py` covers physical bank
selection, quadrant/page selection, foreground/background pixel-zero
semantics, canonical live-map ownership, exact pattern deduplication, both
lookup formats, 32x32 macro collection and weighted placement.

## Runtime gate

Before a ROM candidate:

1. place TGM2 in a test-only cart page without weakening an existing linker
   owner or adding same-frame mapper contention;
2. resolve active packed maps only when the palette plan changes, then use the
   two direct indexes in `r60_art_pixels` with the current converter as fallback;
3. require exact generated pattern bytes, the 20-tick demo gate, unchanged
   gameplay milestones and no new mixed transition frames.

Direct cart-to-VDP DMA remains excluded by the ares and FPGA probes. The proven
transport is cart to 68K WRAM to VDP DMA; TGM2 changes where the 32-byte payload
is generated, not that transport contract.

## Runtime experiment: `tgmrun01`

`R60TILEGEN=1` adds one lookup at the existing `r60_art_pixels` boundary. A hit
copies sixteen prepared words. An unknown packed map, code block or identity
immediately calls the existing converter over the compact 4bpp source. The
64-entry direct live-map cache stores the renderer map id and both aligned 32-bit
halves of its raw pen row, so reusing an id after palette replanning cannot
return an old generated map. The ordinary tile hit compares those two words;
packing eight nibbles and searching the 26 generated maps happens only when the
live row changes or two active ids collide in the cache. A collision loses time,
not correctness. The 64-entry form is eight bytes smaller than the original
128-entry packed-row cache; a 128-entry raw-row form correctly failed the
renderer RAM fence and was not retained.

The first candidate was built with:

```sh
tools/build_line.sh tgmrun01 NOLAUNCHER=1 R60TILES4=1 R60TILEGEN=1 \
  R60TILEGENLOOKUP=$PWD/build/tile-generation-live/all-observed-final.tgm \
  R60TILEGENPATTERNS=$PWD/build/tile-generation-live/all-observed-final-patterns.bin
```

Both external inputs and their SHA-256 values are recorded beside the ROM in
`build/port/rom/tgmrun01.cmd`. The ROM remains 5 MiB. The lookup begins at cart
`0x120CD0`, its pattern pool at `0x12C0E0`, the compact source pixels at
`0x168460`, and the logical source index at `0x1BD880`; all are in the fixed
low-cart image.

Measured results:

| check | result |
| --- | ---: |
| 20-tick arcade logic gate | every live record exact |
| 7,200-frame live generated hits | 14,237 |
| 7,200-frame safe identity fallbacks | 710 |
| 7,200-frame safe packed-map fallbacks | 731 |
| 7,200-frame malformed-table guards | 0 |
| live generated hit rate | 90.8% |
| frame-1,200 clean resident VRAM tiles checked | 410 |
| frame-1,200 wrong 32-byte patterns | 0 |

The VRAM check independently decoded the original arcade tile bytes through
the live `r60_smap` row named by each clean `md_tag`, then compared all 32 bytes
with the tile resident in Genesis VRAM. It therefore checks the runtime parser,
cache, copy and fallback together, not merely the generator's self-replay.

The compact-source-only control and TGM2 candidate both presented 49/59 changed
frames at wall frames 600-660 and 55/59 at 1700-1760. TGM2 therefore has not yet
shown an additional cadence gain in these two mostly ordinary attract windows;
its demonstrated result is that 90.8% of live dirty art avoided conversion with
exact pixels. The forced transformation above closes the first dirty-heavy
correctness and coverage check, but its instrumentation layout cannot support a
speed claim. Hardware profiling, full level-one milestones and the mixed-frame
transformation gate remain required before promotion to the shipping line.

## Launcher integration: `tgmplayer01` and `tgmplayer02`

The launcher originally pushed `.portcode` 28 bytes through baked-art window 1.
That window is not expendable: the earlier FPGA pass showed missing enemy
sprites when it was excluded. The entire growth was the launcher's 32-byte
`port_launch_region` wrapper. The launcher already runs before the first game
tick, and `port_region` is public, so `r60_launcher_run` now validates and writes
that byte directly. The wrapper is gone; `.portcode` is again `0x74ffc` bytes,
leaving its original four-byte margin without moving or disabling any art.

`tgmplayer01.32x` is 5.5 MiB: the 5 MiB compact game plus one 512 KiB launcher
page. Headless ares proved both launch choices:

| check | US | JP |
| --- | ---: | ---: |
| launcher page | 10 | 10 |
| payload checksum | `0x27eae096` | `0x27eae096` |
| page restored result | `0x600d` | `0x600d` |
| borrowed nonzero words before use | 0 | 0 |
| game `port_region` after launch | 0 | 1 |

The US run also reached live attract graphics after the launcher. This proves
the loader and the small region-path change; it is not a full gameplay or
hardware acceptance pass.

`tgmplayer02.32x` replaces only the generated lookup and pattern payload with
the cut-extended corpus. It uses the normal hot set and all protected baked-art
windows. The ROM is 5,767,168 bytes (5.5 MiB), `.portcode` remains `0x74ffc`,
and its saved recipe names and hashes both generated inputs. A fresh headless US
launch reproduced page 10, payload checksum `0x27eae096`, page-restore result
`0x600d`, zero borrowed nonzero words, region 0, and live attract graphics.
Because the launcher code and payload are unchanged from `tgmplayer01`, the JP
choice was not repeated for this data-only revision. This remains a local
playtest candidate, not a promoted or hardware-accepted line.

The matching no-launcher `tgmrun03.32x` passed the arcade logic gate at clock
x1.003: all 20 target ticks were reached and every live record matched, with
zero differing bytes. The gate's picture side refused comparison because this
run landed on different game frames than its port-picture baseline. That is a
correct refusal, not picture-parity evidence.

`tgmplayer03.32x` uses the path-forest `cut02` ordering described above. It is
also 5,767,168 bytes with `.portcode` at `0x74ffc`; SHA-256 is
`a1deeaa998d1c24d1cc9961359dddb4d109b713dad2603eb011c22ed7bbd89fc`.
Its fresh US launch reproduced the same page, checksum, clean-borrow, restore
and region results as `tgmplayer02` and reached live attract graphics. A
wall-frame screenshot is not compared for equality because changing cart read
locality can change presentation cadence. This is the current local playtest
candidate; it is not promoted or hardware-accepted.
