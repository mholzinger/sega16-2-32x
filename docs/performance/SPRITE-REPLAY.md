# Catching sprite damage in the flat Launcher

Run `make check-sprite-unit` before changing the renderer. It exercises
retained sprite overlap on both buffers, delayed plane uploads, pixel
decoding, packed macros and the replay checker. It needs Python 3, NumPy,
Pillow with Image.Resampling and a host C compiler with sanitizers.
It runs without an emulator or game data.

## Replay the same fights

Use the [prepared 4 MiB Launcher inputs](FLAT-LAUNCHER-2026-12-29.md),
the cross toolchains and a headless ares build supporting multiple
`--screenshot` requests, `--input`, `--gameframe-watch` and `--trace-flip`.
Keep the default NTSC-U timing and video settings. The checkout needs
the compact player banks and tables in sh_src and md_src, the art corpus,
the atlas from `make line-atlas`, and the arcade timeline for
`tools/inputs/level1_full.csv`. The inputs below can live outside the tree.

```sh
make -j8 check-sprite-replay \
  ARES=/path/to/ares-headless \
  LINE_LAUNCHER=/path/to/launcher_payload.bin \
  SPRITE_REPLAY_PACK=/path/to/neff-packed.mc1 \
  SPRITE_REPLAY_ARCADE=/path/to/arcade_level1_full
```

The two binaries default to `build/line-inputs/`. The timeline defaults
to `build/decomp/parity/arcade_level1_full/timeline.csv`. The target runs
the unit checks, builds an isolated probe, tests the 45-pose ZB1 lookup
and replays 10,510 video frames under the shared emulator lock. Allow
about 2 GiB of temporary space for screenshots. Each completed capture
uses about 58 MiB including the full sprite records.

`make sprite-replay-rom` builds just the probe under `build/sprite-replay-port/`.
It uses the packed renderer and automated cabinet input, holds lives,
requests form 3 at tick 120 and clears enemy slots when the tape stalls
at a scroll lock. These assists change gameplay. Never distribute the
probe as a player ROM.

## Reading a result

Each run prints a fresh directory under `build/sprite-replay/`. Open
`report.md` for symptoms, game ticks and links to adjacent images.
`report.json` contains the verdict and ROM digest. A new audit replaces
the reports in that capture. The Python command returns 0 for PASS,
1 for visual differences and 2 for INVALID. Make treats either nonzero
code as failure. For INVALID, first check `ares.log`, the input tape,
timing, memory layout and missing files.

```sh
python3 tools/sprite_replay.py --audit /path/to/capture
python3 tools/sprite_replay.py --audit /path/to/capture --reference /path/to/approved/capture
```

For changes intended to preserve the entire picture, add
`SPRITE_REPLAY_REFERENCE=/path/to/approved/capture` to the make command.
This checks every RGB pixel on the 352 × 243 nearest-neighbour grid
against a separate passing run. It catches single-pixel errors outside
the sampled bodies. Intentional changes to art, timing, scrolling or
palette can also trip it. Inspect the reported frames before adopting a
new reference. Keep an approved capture separate from experimental runs.

## What this covers

The test verifies every sampled combat tick and the digest of each
window's complete 1 KiB sprite tables before judging pixels. It also
checks the portrait countdown, tile bank and arrival in level 2. A
different route invalidates the run. If a change deliberately alters
the route, verify the poses by eye and recalibrate both windows and
their digests together. Never regenerate expected values on a failed run.

| Scene | Video frames inclusive | Check | Old failures | Fixed failures |
|---|---|---|---:|---:|
| Zombie | 6034–6309 | Missing or fragmented purple torso | 27 / 276 | 0 / 276 |
| Aggar | 8000–9089 | Gray gaps, wrong colors or scrambled rows, allowing hit flashes | 15 / 1090 | 0 / 1090 |
| Crystal | 10390, 10405, 10410 | Backdrop, holes and repeated patterns | 0 / 3 | 0 / 3 |

The controls were assisted builds based on `03a0edcd` and `7860f574`.
Frames 6163 and 8233 are useful examples. Consecutive screenshots cover
both buffers even if a frame repeats. Distinct flip counts are diagnostic.
Two independent fixed runs matched exactly on all 1,369 images.

The old combat replay also showed a clean portrait. The specific
[striped crystal failure](CRYSTAL-SPRITES-2026-12-29.md) depended on
stage-clear timing. The checker rejected the archived tick-1464 failure
and accepted the corresponding repair. The host packet test covers the
underlying race on each run. Retain the timing sweep for plane changes.
This route checks selected scenes in ares. It cannot certify arcade
parity, later stages, the Bare ROM or hardware behavior.

Both controls logged the [existing SH-2 illegal-slot warning](PACKED-LOGIC-MISTER-2026-12-19.md)
at `0xaffe` and a 68000 framebuffer read with FEN set. Neither warning
distinguished the failed run from the passing one. Keep the emulator log
for investigation. The replay verdict only describes the checks above.
