# demo-b: the port's game-logic gate

`make check-demo` builds the port out of tree and compares every live object record, and
each live record's hardware sprite-list entry, against the arcade's work RAM at 20 targets
over five scenes. `PICTURE=all` adds the screen-band compare at every target;
`SWEEP=1` adds the full sweep.

## A standing difference gets a pad control before it gets a card

If the gate reports the same difference on two runs, **do not open a card on it until a
no-op layout change reproduces it or fails to.** Build a pad — dead bytes in the section the
suspect change touches, nothing hot moved, no function altered — and gate it identically.
A change that cannot alter behaviour must not alter the gate; if it does, the gate is what
needs fixing, and whatever the card was about is not yet measured.

This is not a hypothetical. A 0074 (39 bytes) and A 00c4 (59 bytes) were reported as the
port's own defect for two days, stable across runs, and were neither: a 688-byte `.ramtext`
pad shifted the port four wall frames, moved the failures to entirely different targets
(A 0140, B 0246) and took the picture from 0 of 20 to 7 of 20. Diffing the two builds at the
same tick *and* the same game frame left 35 bytes, among them `0xFFF01C` — the game's own
frame latch, the cell the arcade's IRQ4 handler self-gates on. The gate had been comparing
dumps taken on opposite sides of the game's frame boundary. With the latch in the key the
gate reads 20 of 20, and reads the same under the pad.

The alignment key is therefore three things, and all three are in the baseline sidecars:
**tick, game frame, and the frame latch.** A comparison that lands on a different value of
any of them is refused, not counted.

## Picture baseline (2026-11-19)

Re-stamped from the gate build of commit d5bd9c7c (the two-page compact cart layout), after
the author's play pass in ares. The rom is stamped `BUILD: d5bd9c7c 2026-11-19 09:51:24 R60`;
sha1 d034c8fb9852. Against the 2026-11-18 baseline 6 of the 20 targets were not compared:
the new layout moved the sample by 1 to 3 ticks. All 20 compare against this one.

### History: the 2026-11-18 baseline

Taken from the gate build of commit 4ec9e1e9 (the 68K cart tile reader removed); rom stamped
`BUILD: 30ee4829 2026-11-18 17:08:58 R60`, sha1 e5bbc96744dd.

### History: the 2026-11-17 baseline

Re-stamped from the gate build of commit 1c06ef42 (`BUILD: 1c06ef42 2026-11-17 22:08:07 R60`),
the build that passed the author's play pass. The 2026-10-11 baseline below predates the
current renderer: against it 3 of the 5 sampled scenes were not compared (different game
frame) and 2 differed. All 20 targets compare at 0 beyond their control against this one.

### History: the 2026-10-11 baseline


Re-stamped from `rom/port/clean1.32x`, sha1 79fddaa97d7dae58509335080a115f2eb483021f,
commit 86bef0f7 -- the first rom in this project built from a deleted `build/port`. Every
baseline before it was taken against a rom built from a generated unit that had not been
regenerated since d696b228 (eleven hand-file signatures disagreed with `protos.h`;
`cport_prep` only checks on a clean build).
