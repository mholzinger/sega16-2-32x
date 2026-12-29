# Packed Bare idle polling on the master SH-2

The manual reference is the [Packed Recovery player](PACKED-LOGIC-MISTER-2026-12-19.md)
from fb921345. The experiment uses that player on 9e3a6055 with the same
packed art, audio and 4 MiB layout. It changes the wait between game ticks.
It leaves sprite drawing, the 68000 program and game logic alone.

## What the switch does

Pass `R60IDLESPINS=32` or `R60IDLESPINS=96` in the existing Packed Bare
`PORT_EXTRA`. Omitting it or selecting zero keeps the original loop.
The master continues to service holds, staged packets and map requests.
When neither plane path ran and both mapper flags are clear, it counts down
in a register with DT/BF. The VInt handler can interrupt it at any point.
After return the master can finish the remaining iterations before
checking the next tick. GO, DONE and FM edge logging samples less often
and can miss a short pulse. Use the VDP trace for presentation.

The two trial players differ only in the immediate operand at ROM offset
0x1dcfc7. The same offset was separately verified in the diagnostic pair.
The 96 trial was made by changing that byte in a copy after verifying
the RAM section against the ELF. A fresh 96 player build reproduced it
except for the build timestamp. All player images are 4,194,304 bytes.
The normal player has no forced form, tape or survival override.

## How to repeat the measurements

Use modified ares 53d5ad2dd under the repository emulator lock. Pass
`--bus-model bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78` and
`--trace-flip` to both tests. The model pools SDRAM and framebuffer traffic.
Count distinct video frames with a VDP flip, excluding FS requests.
A flip can show repeated content. These counts cannot establish image
quality or physical 32X timing.

1. Replay the same normal controller input with `--profile` through
   1,800 and 4,800 frames. Verify matching prefixes within each build.
   Subtract cumulative profiles and bus totals. Count one master mapper
   latch read per idle pass at PC 0x060370f4 on the reference and
   0x060370f0 on both trials. The trial also rechecks that latch before
   delaying. Retired instructions include the register loop.
2. Use separate 9,000-frame diagnostic ROMs with the recovery replay
   (forced form 3 at tick 120, survival and the scripted scroll override).
   Record `--gameframe sdram:0x2fc2a` and `--gameframe-watch` for
   `sdram:0x2e000:0x8`, `sdram:0x28400:0x400`, the 16 bytes at
   `_r60_census` from each symbol map, and `sdram:0x28eac:0x4`.
   Select an active boss by bit 7 of byte 0 and read the handler at bytes
   2 through 5. Attribute flips to the handler sampled on that video frame.
   This differs from assigning the flip to the source snapshot or counting
   acknowledgments on the hardware probe.
3. Separately replay 2,250 attract frames with stock timing and use
   `tests/diagnostics/check_logic_ticks.py` on full work RAM write traces
   and final dumps. This checks completed game ticks against US demo A
   and B. It excludes ambiguous ticks and frozen scenes.

Local inputs and outputs live under `build/packed-tune-20261219/`.
The normal input is `build/neff-bare-20261215/normal-input.csv`
(SHA-256 491b2cd409b5ce4c9bf85767c3f17fe38fa4a9c54af1b4314063e39b35423220).
The MC1 hash is d7674899238e2555d42df0bdca7e49698ac665c913f4da0359a0eef6c3a1d801.

## Normal player, modeled frames 1800 through 4799

| Measure | Recovery | 32 | 96 |
| --- | ---: | ---: | ---: |
| Master first latch reads | 6,517,086 | 2,306,551 | 1,187,164 |
| Pooled bus accesses | 272,749,076 | 252,975,783 | 242,709,061 |
| Collisions | 196,326,341 | 191,949,665 | 170,087,257 |
| Modeled stall cycles | 301,809,987 | 273,832,103 | 246,005,317 |
| Slave instructions | 668,775,961 | 677,350,483 | 687,437,101 |
| Frames with a flip | 2,187 | 2,180 | 2,269 |
| Flip rate | 72.90% | 72.67% | 75.63% |
| Intervals of at least three frames between flips | 60 | 61 | 52 |
| Four-frame gaps | 1 | 1 | 3 |
| Longest gap, frames | 4 | 4 | 4 |
| Ending game tick | 3,927 | 3,924 | 3,926 |

The 96 variant cut modeled stalls by 18.49%. Its 82 additional flip
frames split +7, +24 and +51 over consecutive 1,000-frame windows.
Four-frame gaps increased. The 32 variant spent fewer cycles stalled
but delivered seven fewer flip frames. Both prefix runs reproduced their
own longer run's state and flip schedule. Neither trial dropped a game
tick at the queue cap or recorded a torn build or slave build timeout.

The host input tape does not force the same gameplay. At 2,997 uniquely
shared game ticks, the active sprite counts across the window totaled
33,545, 33,960 and 33,281 respectively. Filter the sprite list at word 2
bit 15, skip hidden and zero or inverted height entries, and compare
the first 12 bytes of each remaining record in order. Recovery and 96
had exactly matching active records at only 280 of these ticks, with
193 and 196 flip frames. This much smaller subset is also selection
biased. A bandwidth reduction is supported. A general frame-rate
improvement of 3.75% is unproven.

## Correctness checks

Both candidates matched 237/237 unambiguous MAME demo A samples and
175/175 demo B samples. Each matched Recovery on all 1,631 common
completed tick and game-frame keys for live objects and sprites,
priority order, and score and entry RAM. The captures at 1020, 1360,
1700 and 2040 matched exactly. The 600 capture differed.
The cut recovery, logic scans, sprite macro, plane rows, COMM arbiter,
display hold and blank hold host checks passed. With the delay disabled,
the rebuilt player matched Recovery outside the revision and timestamp
in the S16B footer. The 68000 ELF matched byte for byte.

At frame 600 the reference logo was white and both trials were red.
A second stock-timing capture of frames 576 through 623 found both
colors on all three builds. Counting frames with over 5,000 red pixels
in the logo crop (x 517–889, y 43–86, R > 180 and G,B < 75) gave
15, 25 and 29 red frames respectively. The flash cadence changed.
These samples cannot establish which cadence matches the arcade.

## Neff replay, frames with a flip by active handler

| Handler | Matched ticks | Recovery | 32 | 96 |
| --- | ---: | ---: | ---: | ---: |
| Entrance 0x16d7e | 243 | 182 | 183 | 186 |
| Materialization 0x1794c | 126 | 48 | 47 | 48 |
| Death smoke 0x17b54 | 124 | 37 | 38 | 38 |
| Follow-up 0x17b88 | 120 | 83 | 84 | 85 |
| Total | 613 | 350 | 352 | 357 |

Both trials reached the handlers one video frame later than Recovery.
All 613 game ticks matched by handler across the three runs. On the 555
ticks with identical full sprite tables the counts were 332, 334 and 338.
Death smoke still had five-frame gaps, four instances on Recovery, two
on 32 and five on 96. The three runs had zero recorded torn builds,
slave timeouts and dropped ticks. A sampled live table can be mid-update.

## Decision and next test

Keep 96 as an opt-in A/B player. The modeled bus pressure reduction is
larger than the presentation change. Leave 32 out of the manual trial.
Use Recovery as the control and check the logo flash, first transformation,
sprite popout and smoke cadence before considering a default change.
One emulator run per setting does not establish an FPGA speedup.
There was no physical 32X run.

The normal 96 player rebuilt at 0950ae45 matches the tested payload
outside the S16B build stamp. Staged with the repository helper in
no-launch mode under the SSD's S32X/_LLM_TESTING directory. The remote
SHA-256 matched. The Intellivision core stayed active. No MGL was written.

- Altered-Beast-Packed-Idle96-0950ae45.32x
- SHA-256 850ef142df600ece2e038305f4f15381794f2d5f195061500c0de018b0d72927

The next measurable target is the two per-cell diagnostic increments in
`r60_walk_plane`. In the Recovery player window, the reads and writes at
0x060378a8, 0x060378b4, 0x06037946 and 0x06037952 ran 805,932 times each,
totaling 3,223,728 uncached operations and 15,895,844 modeled cycles.
This is gross cost, not a predicted saving. Test batching only those
counters, accounting for palette readback's use of the same words.
Preserve the dirty-art and rejection counters used by the governor.

## Hands-on MiSTer result

Mike reported that the staged Idle96 player passed his playtest on
19 December 2026. Use the 4 MiB player from 0950ae45 with
`R60IDLESPINS=96` as the control for the next Packed experiment.
This is an overall playtest pass. There are no separate measurements
of FPGA frame delivery, logo cadence or individual boss phases.
