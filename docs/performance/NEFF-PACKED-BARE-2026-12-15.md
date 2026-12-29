# Packed Neff compositor in the 4 MiB Bare build

The opt-in `R60BAREPACK=1` build enables the phase gate for entrance and
materialization. It uses the finished packed asset pool from the earlier
[compositor comparison](NEFF-PACKED-AB-2026-12-14.md) and the
[snapshot-phase gate](NEFF-DEATH-GATE-2026-12-15.md).

The two live arrays take 640 bytes in an explicitly bounded, NOLOAD
section at `0x06030c00..0x06030e80`. The slave fills them before publishing
a live plan. This preserves all 29 shipping hot functions in SDRAM.
The linker checks the work-RAM mirror and resident code boundaries.
The make option excludes the profiling build that also owns this range.

Both scalar and packed modes read the same snapshot mask before the
sprite loop. The ROM mode byte is zero for scalar and two for the
phase-gated build. The inactive path has the same gate instructions in
both arms.

The 194,408-byte local MC1 fits the fixed slot-7 art budget. Neither the
cartridge mapper nor the launcher is required. The 68000 executable is
byte-identical to build-2959 Bare. A no-pack build from this worktree
matches the released 4 MiB ROM everywhere outside the build stamp.

## Player image

`build/port/rom/neff-packed-bare-mask.32x` is 4,194,304 bytes and has normal
controller input, lives, transformation rules, and scrolling. Its SHA-256
is `30077b8fcd2e84b0d9ae9c3426329eb0d520c2bc585449615222aab3e30083b8`.
The build passed the 802-entry dispatch check and the 29-function hot
layout check. The experimental asset remains a local build input.

With the release sound and art inputs prepared, use the existing
candidate target with the normal Bare flags and the pack option.

```sh
make candidate NAME=neff-packed-bare \\
  EXTRA="CARTFLAT=1 R60CUTFLIP=1 R60WRAMPLANES=1 R60TEXTBLANK=1 R60BAREPACK=1 R60MACROPACKETS=/absolute/path/to/neff-packed.mc1"
```

A 2,200-frame ordinary-input ares smoke test reached the same final native
tick as the released Bare. Four of five sampled pictures matched byte
for byte. One sample differed in a 164 × 8-pixel text region. Both builds
produced active YM2612, PSG, and PWM streams. The longer ordinary controller
tape on the first full-hot-set player build reached Round 1 in both arms,
then played out differently before Neff's materialization. The fixed boss replay is a separate ROM for
the controlled comparison.

The local reproducible outputs are in `build/neff-bare-20261215/`.

## Full hot-set boss replay

The diagnostic pair uses the same scratch placement and all 29 hot
functions. It varies only the compositor mask byte at ROM offset
`0x1d6b9f` (0 or 2). Both arms include the same diagnostic route and
replay. These figures use ares `53d5ad2dd` and the previously frozen
bus model of `bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78`.

| Bus-modeled phase | Presented by source snapshot, scalar → packed | VBlank intervals with a flip, scalar → packed |
| --- | ---: | ---: |
| Entrance | 183 → 187 | 183 → 187 |
| Materialization | 34 → 48 | 34 → 48 |
| Death smoke | 37 → 37 | 38 → 36 |
| Death follow-up | 83 → 83 | 83 → 84 |

The source-snapshot grouping associates the applied flip with the game
tick that produced the rendered sprites. The VBlank grouping assigns it
to the native phase sampled when the display interval closed. The host
trace groups by ares frame and showed 38 → 37 for death smoke and 83 → 81
for follow-up. The differing death counts reflect where presentations
landed, including phase transitions and carryover in the display schedule.
The longest holds were unchanged. Both death windows had zero packed
admission attempts.

The median completed materialization pass fell from 783 to 434 scanlines.
All 12 jointly presented materialization snapshots matched pixel for pixel.
The first difference in the off/on replay appeared during Neff's entrance.

The full legacy attract gate was started on the preceding gate variant and
stopped when that image was superseded. It produced no verdict. The player
image has no MiSTer or physical 32X result. The ordinary controller tape
and the fixed boss replay cover different things, so the packed gain is
established on the controlled route.

| Stock ares phase | Presented by source snapshot, scalar → packed | VBlank intervals with a flip, scalar → packed |
| --- | ---: | ---: |
| Entrance | 191 → 197 | 191 → 197 |
| Materialization | 44 → 55 | 44 → 55 |
| Death smoke | 44 → 44 | 45 → 44 |
| Death follow-up | 83 → 82 | 84 → 84 |

All 23 jointly presented materialization snapshots matched in stock ares.
Its longest materialization hold fell from three intervals to two.
Death holds matched scalar in both timing modes. The one stock source
snapshot loss in follow-up and the small VBlank-count differences in the
death windows keep this a player test build.
