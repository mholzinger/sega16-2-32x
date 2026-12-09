# Parity gaps against the arcade, measured 2026-11-20

What separates the shipping line from `mame altbeast`, as numbers, each with the command that
reproduces it. Measured on ares (headless) at `release-pipeline` f256651b. The game code of that
commit is byte-identical to the public rom `hwheader02.32x` (build 2897) below the build stamp.

## Codex closure pass later on 2026-11-20

- **G1 closed** at 075fe6ce: the boss transformation and round clear now land at arcade ticks
  `742F` and `81FF`, and the tape reaches level 2.
- **G2 reduced to the arcade floor** at d92f17a7/334ebb85: level-one in-play stalls fell from
  285 to 60, against the arcade's 56, without moving the boss route or seven framebuffer
  checkpoints.
- **G3 timing closed** by preserving the frame latch during the two long attract loads. The
  20-tick demo gate reports clock rate x1.003 and zero differing live-record bytes; demo A is
  one wall frame early and demo B one wall frame late at their sampled ticks. The luma ladder
  below advances both machines by `k`, so its old “lag” interpretation was invalid; the tool now
  says that explicitly.
- **G4 was an instrument false positive** at e30486bd: handler 0x8358 is byte-exact at its game
  tick. The census counted two simultaneous slots as two time samples and then missed the port's
  one-frame host sampling phase.

Roms used (all in `build/port/rom/`, none handed to anyone):

| rom | what it is |
|---|---|
| `checkdemo.32x` | the line without the launcher (the attract starts by itself) |
| `pack3g.32x` | the line + `PORTGODMODE` + the level 1 tape baked in, measurement only |
| `baseg.32x` | the same tape rom built from 51102f95, before the compact cart layout |

Arcade corpora are game data and are not in this worktree. The two used here:

    ARC_TAPE=<advisor-bisect worktree>/tests/gameplay/arcade_level1_full
    ARC_ATTRACT=<main checkout>/build/attract/arc6k

## What is at parity

- **Attract, game logic.** `PICTURE=all make check-demo`: every live object record matches the
  arcade's work RAM at all 20 ticks (both attract demos).
- **Level 1 up to the boss transformation.** The tape rom follows the arcade tick for tick from
  the moment the player is live to tick 0x742F: first move, first score change, 11 life-loss
  events and the boss transformation all land on the arcade's own game tick (`build/parity/pack3g/REPORT.md` section 2).

## The gaps

### G1. The boss fight leaves the arcade's route (logic or timing, cause unknown)

    make parity-candidate NAME=<name>g TAPEPAD=1 NOLAUNCHER=1 EXTRA="NOLAUNCHER=1" ARCADE=$ARC_TAPE
    -> build/parity/<name>g/REPORT.md, sections 2 and 3(b)

| event | arcade tick | port tick |
|---|---|---|
| boss transformation | 742F | 742F |
| hero x first differs by more than 8 px | 74D3 (x 1993) | 74D3 (x 199E) |
| life lost #12 | 7824 | 7732 |
| score first differs | 81C0 (33800) | 81C0 (13800) |
| round clear | 81FF | 86A3 |
| level 2 | reached, frame 34910 | not reached in 36000 frames |

The first difference is 164 ticks after the transformation. `baseg.32x` gives the same ticks to
the digit, so the compact layout did not cause it. Number to beat: round clear at tick 81FF and
level 2 reached.

### G2. Play speed: the port stalls five times as often as the arcade

Same report, section 0: in play, frames where the game tick did not advance: **arcade 56, port
285** over about 33,000 frames (`baseg.32x`: 360). Section 6, from `tools/accept_ares.sh`:

- soak: 0.879 picture flips per vblank over 65,000 vblanks (60 Hz is 1.0).
- cadence, frames 600-660: 37 of 59 presented; frames 1700-1760: 45 of 59. The gate wants 40 in both.

ares charges instruction cycles only, so these rank builds and do not predict the rig.

### G3. Attract picture: every scene arrives late, and two never match

    python3 tools/attract_parity.py build/port/rom/checkdemo.32x --port --arc $ARC_ATTRACT

Mean luma difference against the arcade at the same game-timeline frame plus k frames; the
column where a row collapses is the port's lag at that scene. 0 to 3 is parity. Offset -5.

| scene | lag (frames) | lowest diff reached |
|---|---|---|
| logo rewrite | 12 | 8 |
| logo red | 20 | 6 |
| cut to black | 5 | 0 |
| demo scene | 12 | 29, never under 20 |
| face | 8 | 3 |
| eye | 8 | 7 |
| eye pan | 5 | 7 |
| demo 2 | 12 | 25, never under 20 |
| boot card | none | 55, never collapses |

The two demo rows never drop under 20 at any tested lag (0 to 90 frames): either the picture
differs or the ladder cannot align a moving scene. Not diagnosed. The boot card row is expected
to differ (the port does not show the arcade's power-on tests).

### G4. One object handler the arcade runs and the port does not

Tape report, section 4: level 1, object slots 1-15, handler 0x8358 is held on the arcade for 2
census samples and never on the port; the port holds 0x54FC for 1 sample the arcade does not.
Census rows are every 60 frames, so this may be the same divergence as G1 seen from another side.

### G5. Game Over music, level 2 paths

Reported by Codex; no reproducer in this tree. Not measured here.

### G6. Visual defects on record from 2026-10-15, not re-tested

`STATE.md`, "OPEN DEFECTS": high-score palettes shifted one word, wrong text held at the
high-score table, logo text white where the arcade's is red. Each was oracle-verified then. None
was re-checked for this list; the "logo red" row of G3 may be the third one.

### G7. CLOSED: transformation cut mixed frames and yellow flame pen

Closed after 7c9ecf42 by the local G7 closure pass on 2026-11-21.

- The generated colour-cycle streamer was scaling the arcade's byte palette offset by
  `sizeof(ushort)`: Ghidra typed `DAT_00840000` as a `ushort`, and the emitted
  `&DAT_00840000 + iVar2` therefore sent the first long for flame set 20 to set 40. All four
  stores now use explicit byte-addressed palette-shadow destinations and the four potentially
  unaligned table longs use `LD32U`.
- The MD tile plane has only three green bits. The transformation flame's arcade ramp is
  adapted only for sets 20/21 to the nearest lower representable MD levels. Across all 160
  clean mid-level cut frames in `build/g7flame-mid09/full/port`, the port now cycles through
  green levels 87, 116, 144, 172 and 206 with **zero** pure-yellow flame pixels. The saved
  MAME oracle cycles through 91, 123, 156, 189 and 222; at aligned phases its pixel populations
  equal the port's after dividing ares's horizontal 4x output scale.
- The plane publisher now reconciles provisional pens every renderer window only while the
  bounded cut transaction is active. Entry remains hidden for five renderer windows so its
  pen re-key and tile uploads become visible atomically. Ordinary play retains the measured
  one-in-four recolour cadence.
- Mid-level reproducer `g7flame-mid09`: the first complete cut frame 5071 is clean; the last
  cut frame 5230 is clean; the staged black/sprite-only return is complete at frame 5241 with
  no red, black or blue blocks left in the level picture.
- Strict attract logic gate: all live records match the arcade at all 20 ticks, clock x1.003.
- Full level-one route report `build/parity/g7flameg/REPORT.md`: boss transform `742F`, round
  clear `81FF`, tick skew zero, all 27 shared milestones reached, no hang, and level 2 reached.
  The wrapper's nonzero verdict is from the already-recorded input, stale `artaudit`, and
  cadence checks; none moved either G7 milestone.

The focused roms are measurement builds only: `g7flame-mid09.32x` carries
`PORTFORMTICK=4096`, `g7flame-final.32x` carries `PORTFORMTICK=768`, and `g7flameg.32x` carries
the baked level-one tape and god mode. None is a release candidate.

Reported from a play pass on `parityline03` (a8d6f49b). Reproduced without wolves:

    make candidate NAME=form03g NOLAUNCHER=1 EXTRA="NOLAUNCHER=1 PORTGODMODE=1 PORTFORM=3 \
        PORTFORMTICK=768 PORTTAPEPAD=<abs>/tools/inputs/level1_form.csv \
        PORTTAPEARCADE=<advisor-bisect worktree>/tests/gameplay/arcade_l1_form3t"
    GD_FORM=3 GD_FORM_TICK=300 python3 tools/play_pairs.py --out build/pairs_form03 capture \
        build/port/rom/form03g.32x --tape tools/inputs/level1_form.csv --start 1740 --frames 2060 --step 1

| | a8d6f49b | fe67e259 (before the closure pass) |
|---|---|---|
| clean cut frames | 1800-1974 (175) | 1783-1957 (175) |
| mixed frames entering | 3 (1797-1799) | 3 (1780-1782) |
| mixed frames leaving | 4 (1975-1978) | 4 (1958-1961) |

Entering: cut art in the top rows, level tiles across the middle, a black block bottom right.
Leaving: level tiles on the left, cut art and a black block on the right. The arcade switches in
one frame. Same counts before and after the closure pass, so it is not a regression of that pass.

Flames, port and arcade aligned on the first clean cut frame, 13 frames sampled: the arcade's
flame pens run an orange ramp (255,91,0 to 255,222,0) and at some phases read as the red field
(21 flame pixels left); the port holds about 2,160 pixels of pure yellow (255,255,0) at every
sampled frame, a colour the arcade never shows there. One pen (or one set) is not following the
arcade's cycle. Not diagnosed.

**The reported form of both faults needs the cut MID-LEVEL** (the play pass: third orb, enemies
on screen). Forced at the level start (above) the red field is right from the first clean frame.
Forced at game tick 0x1000 on the level 1 tape it is not:

    make candidate NAME=formmidg NOLAUNCHER=1 EXTRA="NOLAUNCHER=1 PORTGODMODE=1 PORTFORM=3 \
        PORTFORMTICK=4096 PORTTAPEPAD=<abs>/tools/inputs/level1_full.csv \
        PORTTAPEARCADE=<advisor-bisect worktree>/tests/gameplay/arcade_level1_full"
    ares-headless-ssf build/port/rom/formmidg.32x --frames 5500 --screenshot N:f.png   (N = 4990..5499)

- frame 5060: one frame of the level picture with the top third in purple and scrambled cells.
- frames 5062-5065: the cut is up with blue blocks inside the red field beside the face
  (the play pass: "the red inside the yellow border was blue and other colors, briefly").
- frames 5238-5499 (the end of the capture, 262 frames): back in the level, a red block and
  black blocks sit left and right of the lower third and are not repaired in that time. The
  play pass saw them cleaned up quickly; the probe's route differs after the cut (the tape no
  longer fits), so the duration here is the probe's, the fault is the same place.

No arcade pair for this probe (the arcade corpus does not transform at that tick). Not diagnosed.

## Instruments that cannot be trusted as they stand

- **The picture half of `check-demo` compares the port with its own baseline**, not with the
  arcade. It catches a change; it cannot show a parity gap.
- **`artaudit` reads 2240 cells on both sampled frames**, on both tape roms. That is every
  visible cell, so the instrument is stale, not the picture. Its FAIL in section 6 means nothing.
- **The attract ladder is skipped silently** when the corpus is missing: `accept_ares.sh` writes
  "no arcade corpus" into `parity_<rom>.txt` and the report prints an empty ladder.
- **Section 1 of the tape report (input proof)** grades pad latency from host-frame tape edges,
  but a `TAPEPAD` rom applies the tape inside the rom by game tick. Its FAIL lines (right on bit
  1, 734 late events) have not been separated into instrument and defect.
- **A plain `--input tools/inputs/level1_full.csv` run never starts the game** on this line. Use
  the baked tape.

## Order suggested

G1 first: it is the only gap that changes what the player can do, it has an exact first tick
(74D3), and it reproduces in one command. G2 and G3 are the speed work. Fix the `artaudit` and
ladder instruments before trusting section 6 as a gate.

## Where the frame goes (ares profile, level 1 tape)

    ares-headless --frames N --profile pN.csv build/port/rom/pack3g.32x     (N = 3000, 13000, 30600, 33600)
    python3 tools/sh2_profile_window.py --before pA.csv --after pB.csv --lst build/port/rom/pack3g.lst --frames (B-A) --out x.json

Two windows: play (frames 3000-13000) and the boss fight (30600-33600). Instructions per vblank,
by function, wait loops separated by hand (a program address run more than ~1000 times a vblank
inside `m_main`, `s_main` or `speech_pump_chunk` is a wait). `--profile` forces the interpreter
and ares charges instruction time only: this ranks what EXECUTES, it is not rig time.

| | master, play | master, boss | slave, play | slave, boss |
|---|---|---|---|---|
| instructions per vblank | 259,116 | 257,973 | 291,612 | 296,265 |
| of which waiting | 59% | 56% | 25% | 25% |
| work | 105,818 | 114,058 | 220,111 | 223,463 |
| work executed from cart | 44% | 47% | 21% | 22% |

Master work, play window: `r60_walk_plane` 38% (SDRAM); then `r60_recolour_pens` 4.8%,
`r60_quant` 3.3%, `r60_text_plan` 3.1%, `r60_line_plan` 3.0%, `r60_pix_track` 2.8%,
`r60_tx_scan` 2.8%, `__lshrsi3_r0` 2.6%, `mainloop_one_frame` 2.6%, `r60_pens_needed` 2.3%, all
from cart. `port_object_dispatch` 4.5% (SDRAM). In the boss window `r60_recolour_pens` rises to 7.9%.

Slave work, play window: `s_main` 33%, `r60_bk_rows` 25%, `r60_punch2` 11% (SDRAM);
`r60_clr_pre` 9.0%, `sp_step` 4.0%, `sp_fill_range` 1.9%, `cx_inner` 1.4% from cart. `r60_clr_pre`
and the speech pump run where the slave would otherwise wait, so part of that is idle time put to use.

Three readings:

1. **Neither SH-2 is out of instructions on average.** The master waits for more than half of
   every vblank and the slave for a quarter, in both windows. The 285 stalled frames of G2 are
   therefore bursts, or time spent waiting on the other side (the 68K's span, the flip latch),
   and an average-cost optimisation will not remove them. Find the stalled frames and profile those.
2. **Nearly half of the master's work is fetched from the cart**, 46,000 instructions a vblank,
   and a fifth of the slave's. ares charges those like SDRAM code; the rig does not
   (`LESSONS.md`, the cart fetch cost). The hot SDRAM slot `.ramtext` has 8 bytes free, so moving
   any of it in means moving something else out.
3. **The boss fight is not heavier than ordinary play** by this measure (work +8% master, +2%
   slave). G1's divergence at tick 74D3 is not explained by load.
