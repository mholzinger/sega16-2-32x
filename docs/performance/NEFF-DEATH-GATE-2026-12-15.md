# Phase-gated packed sprites for Neff

The master stores the boss phase beside the sprite snapshot before publishing
its sequence. The slave samples that slot after claiming the sequence and
allows the packed compositor for entrance and materialization. The same
snapshot lease protects both the phase and the records.

The test uses the 43-pattern, 194,408-byte pack and the 24-function diagnostic
hot set from the [earlier A/B](NEFF-PACKED-AB-2026-12-14.md). The control,
always-on, and phase-gated ROMs are all 4,194,304 bytes. Their only difference
is the initial compositor mode byte at offset `0x1d6b7f` (0, 1, or 3).
All three preserve the fixed native tape and the existing diagnostic route
adjustments. The build verified 802 dispatch entries and 24 hot functions.

## 8,800-frame ares replay per arm

Counts are complete VBlank intervals with a flip, paired by native game
tick. The bus model uses `bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78`
on ares `53d5ad2dd`. The stock run uses the same emulator with the model
disabled and the standard SH-2 recompiler.

| Timing | Phase | Scalar | Always on | Phase gated |
|---|---|---:|---:|---:|
| Bus model | Entrance | 182 | 187 | 184 |
| Bus model | Materialization | 34 | 48 | 47 |
| Bus model | Death smoke | 37 | 36 | 37 |
| Bus model | Death follow-up | 82 | 82 | 82 |
| Stock | Entrance | 190 | 200 | 198 |
| Stock | Materialization | 44 | 55 | 56 |
| Stock | Death smoke | 45 | 44 | 45 |
| Stock | Death follow-up | 91 | 83 | 91 |

The phase gate removed all admission attempts during death smoke and
follow-up. Both phases matched scalar flip totals and longest holds in both
timing modes. In bus-modeled materialization the median from snapshot
acceptance to render-ready among completed passes dropped from 772 to 473
scanlines. The longest hold stayed at four. In stock timing the longest
hold dropped from three to two. No post-plan failures occurred.

The paired materialization screenshot comparison matched 21/21 rendered
ticks at stock timing. With the bus model, 15/16 complete images matched
and the remaining difference was confined to a blinking text prompt on
rows 27–34. The pixels outside the prompt matched exactly. A narrower
SDRAM capture reconstructed all 1,024 bytes of the rendered sprite
snapshot at native tick 6339 and found them identical between arms. The
narrow capture also reproduced the original flip logs through frame 7259.

The emulator captures, third-arm comparison, test ROMs and scripts are in
`build/neff-death-gate-20261215/`. The sanitized host phase test covered
14 handler/status pairs, and the existing working-set runtime and lease
checks passed. The flag remains diagnostic-only. The test keeps the shared
reduced hot set and uses a test route. Physical hardware and a standard
Bare player build still need their own verification.
