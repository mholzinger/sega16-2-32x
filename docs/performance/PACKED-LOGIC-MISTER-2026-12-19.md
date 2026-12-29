# Packed Bare on MiSTer, 19 December 2026

The [logic experiment](PACKED-LOGIC-2026-12-18.md) needed a hardware check.
On the office MiSTer, the older Packed player (b495f131) and the combined
logic player (40875bcb) both booted. The 12 s title and 27 s eye captures
matched pixel for pixel. Both 19 s and 34 s captures contained the cemetery,
sprites and HUD. Animation poses differed. A 5 s sample caught the video
transition on the reference and a mostly black screen on the candidate.
These are elapsed times after load, not aligned game frames.

## Reproduction and scope

The early scripted replay has a real problem. With the target form forced
to 3 at game tick 120, the effect can finish without the renderer seeing
the face pages it waits for. Sprites and text keep moving on a black field.
The older Packed diagnostic has the same symptom. The ordinary input tape
without forced form, invulnerability or enemy removal shows the cemetery
at 28, 34, 38, 43, 50, 65 and 77 seconds on the FPGA.

In ares, watch the 32-bit symbol _r60_pf_cut_phase from each build's
symbol map, the effect owner at SDRAM offset 0x2fd48 and the tick at
0x2fc2a. On the original replay the hold arms at frame 1042 and enters
phase 2 at 1043. The owner rises at 1127 and falls at 1302. Phase 2
persists through frame 4499. This reproduction requires no cartridge
page change. It does not explain other reports of black backgrounds.

## Recovery

fb921345 only changes a transaction already armed by a player transforming.
Record whether that transaction saw the effect owner. Once the owner is
gone, the face pages are absent and no page switch is active, clear the
partial prefill count and take the existing phase 4 exit. That keeps the
return packet and first gameplay packet protected. An idle interval before
the effect starts cannot release the hold. A normal transformation still
waits for five settled windows.

The host regression exercises both player slots, both face page selectors,
interrupted prefill, a busy switch, the quiet lead-in, consecutive cuts and
unrelated power-ups. Run `python3 tests/diagnostics/check_cut_recovery.py`
with Clang and address and undefined-behavior sanitizers. Also checked
294,913 plane-row cases, the macro decoder and the dispatch/IRQ scan tests.

## Measurement method

The rig ran S32X_20260603. USB storage was mounted at /media/usb0.
Each launch used an explicit MGL path and SHA-256 verification. A fresh
ROM-named screenshot was required for each observation. The board was
reachable as mister.office.local. The player ROMs are 4,194,304 bytes.

A separate probe sampled completed ticks on the master. On entry into
each handler, subtract ticks, VInts and slave-confirmed framebuffer
changes from three 16-bit accumulators. On exit add back the current
values. The four handlers are 0x16d7e, 0x1794c, 0x17b54 and 0x17b88.
The counters are R60_DIAG[11], R60_DIAG[0] and R60_DIAG2[11].
Only after leaving the final handler does the slave paint the 12 words
at x=32, y=190, with two rows per word and four pixels per bit, MSB first.
All eight pixels of a bit must agree. Repeated captures of a latched
result check decoding, not run-to-run variance.

Counts use the handler at the acknowledgment boundary. Source-snapshot
attribution and video capture measure different events. The probe
also changes code layout, reserves palette pens and reads SDRAM. Compare
within a matched pair. Never use a timed replay as a player ROM.

## Rig evidence

A separate unmetered replay built from the recovery source (including
the same form tick, enemy-clear override and tape as the failing replay)
showed the temple and sky at 28, 34, 39, 50 and 65 s. The field remained
visible through entrance, materialization and the fight. At 151 s the
background was in color behind the death effect, at 160 s the round-clear
bonus appeared and at 184 s the cave and dragon were visible. The images
do not establish sound, correct animation on every frame or original 32X
hardware behavior.

| MiSTer run | Entrance | Materialization | Death smoke | Follow-up | Total |
| --- | ---: | ---: | ---: | ---: | ---: |
| VInts | 243 | 126 | 124 | 120 | 613 |
| Original Packed, black field | 162 | 40 | 34 | 79 | 315 |
| Combined logic, black field | 160 | 43 | 34 | 78 | 315 |
| Packed with recovery | 160 | 41 | 33 | 78 | 312 |
| Combined logic with recovery | 159 | 43 | 34 | 79 | 315 |

With the field visible, the difference is three confirmations over
613 interrupts, from 50.90% to 51.39%. This is a single run per build.
The small difference does not establish a repeatable speedup. The
reason to take the recovery is the visible background fix.

The two original probe images were built from b495f131 and 40875bcb.
For the visible pair both got the same change to r60_planes.c from
fb921345. The same packed macro data, diagnostic overrides, meter code
and controller tape were used throughout. All four runs recorded the
same number of completed ticks and interrupts per interval. Checksums
and raw frames are retained in timing.log, paired.log and rig-*.

## Counter cross-check

On the two original diagnostic ROMs, ares 53d5ad2dd ran 9,400 frames
with `bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78`. All 12 strip words
matched the SDRAM record at offset 0x12198 on each ROM. That offset is
build-specific. Look up _meter_words in the matching symbol file.

| Build | Source | Entrance | Materialization | Death smoke | Follow-up |
| --- | --- | ---: | ---: | ---: | ---: |
| Packed | Confirmations | 185 | 49 | 36 | 83 |
| Packed | VDP flips in frames with this handler | 186 | 48 | 37 | 83 |
| Logic | Confirmations | 186 | 47 | 37 | 82 |
| Logic | VDP flips in frames with this handler | 187 | 47 | 37 | 83 |

A phase differs by at most one flip between these two attribution methods.
The ares totals of 353 and 352 confirmations exceed the FPGA's 315 in
both original runs. Do not promote a one-flip change from the model
alone. The model pools framebuffer and SDRAM traffic under the bus option.
Both runs report 68% modeled collisions for the entire trace. That figure
is not an FPGA measurement or specific to smoke.

## Local reproduction

The parent checkout's ignored `build/logic-rig-20261219` directory holds
the launch logs, ROM digests, raw captures, an offline index.html,
replay scripts, counter decoding and checks. Use the opt-in timing probe
on branch perf/neff-rig-meter-20261219 (59835711). The measured logic
ROM with recovery was built with a temporary probe in a disposable copy.
The opt-in build matched it through the last byte before the build stamp.
Use digests and the recorded sources to identify the scratch builds,
whose stamps can inherit the parent checkout's revision.

The normal player is `Altered-Beast-Packed-Recovery-fb921345.32x`,
SHA-256 `e3663fdcf5ce7bdb36c204857dee4b99d1671195f41e06aa47e8be5417b4126b`.
This player keeps the 29 hot functions and 802 dispatch entries. No
controller tape, forced form, survival override, enemy-clear override
or probe is included. Keep the older player as a manual control.

## Ares controls and acceptance limits

With the original renderer, changing just the forced-form threshold from
120 to 900 allowed phase 3 at frame 1922 and an ordinary exit to phase 0
at 2097. With recovery enabled at the original threshold the owner
cleared at frame 1304, phase 4 appeared at 1305 and phase 0 at 1306.
The temple was visible at frame 1600. The pad-only control never entered
a cut during the 4,500-frame window after boot.

The normal player and the pre-recovery logic version both passed the
completed-tick test in tests/diagnostics/check_logic_ticks.py. Demo A
matched 237/237 MAME samples, demo B 175/175. Both 2,250-frame write
logs reproduced final work RAM. Across 1,631 shared completed tick and
game-frame keys there were no object, priority order or score/entry RAM
differences. These comparisons exclude ambiguous MAME ticks.

Attract frames 600, 1360 and 2040 matched pixel for pixel. At 1020 the
flashing title was white instead of red. From 1019 through 1023 the
difference was confined to that logo and the pictures agreed again at
1024. At 1700 the dragon and attack differed. The earlier player's frame
1700 matched the recovery player's frame 1701 exactly. The reverse match
was absent within five frames. This is not a pixel-perfect result. The
ares recompiler also logged the pre-existing SH-2 illegal-slot warning
0xaffe on both builds. These runs did not establish its cause.

For manual acceptance, check natural wolf pickups and the transformation
itself, a two-player join, score entry, sprite pop-out and sound. The fix
recovers from a missed page selection. It does not recreate a skipped
transformation scene. No physical 32X test or release was performed.

## Player selected on the rig

The normal recovery ROM was verified on /media/usb0/Games/S32X and
launched last. Fresh native captures at 12, 19, 27 and 34 seconds showed
the title, cemetery demo, eye and second demo with both layers present.
The existing NeffBare-AB-20261215-Packed.32x control retained its original
SHA-256. No release files were changed.

## Hands-on MiSTer playtest

Mike confirmed that he played the recovery build and rated it highly.
His `whats_on_mister.sh` output identified the S32X core and the MGL
launch `LogicAB19-Altered-Beast-Packed-Recovery-fb921345`. Use the
matching normal player ROM as the reference for future comparisons.
The report covers the overall play experience. Individual checks in
the manual acceptance list remain open.
