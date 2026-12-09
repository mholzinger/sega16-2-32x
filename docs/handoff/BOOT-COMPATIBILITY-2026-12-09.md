# 32X boot compatibility, 2026-12-09

The 4 MiB Bare ROM uses a linear cartridge image. It still programs the 32X adapter's own ROM window at `$A15104`, as unbanked 32X software can. Its boot trace contains zero SSF mapper requests. The 5.5 MiB Launcher programs the separate SSF mapper at `$A130F1`–`$A130FF`. The cabinet payload lives on page 10.

## Boot failures

- Stock BlastEm 1.0.0 aborts with `Unimplemented instruction: 0, pc=0` on the published `build-2929` Bare and the December 7 parity Bare. The headless fork shows the crash after the startup mailbox handshake with zero writes of `5Bxx` to COMM10. Its debugger shows the master SH-2 vector base becoming zero when the emulator restores an empty master snapshot. The slave had saved its own snapshot during a denied framebuffer access, and both CPUs shared the same pending flag. A private BlastEm build with per-CPU snapshot ownership avoids the crash on the old Bare ROMs. The old ROMs still stop presenting after the four startup flips.
- The ROM gave the 68000 permission to initialize its VDP by posting `600D`, then immediately asserted framebuffer ownership. The 68000 could clear FM afterward and leave the SH-2s with no framebuffer access. The master now waits for the 68000's `B007` ready post before reclaiming FM. The slave startup and the master both accept the VInt acknowledgment `B008` if it arrives first. The slave also waits for FM before entering the game renderer.
- The fixed Launcher reaches its two SSF requests on BlastEm, `5BEA` to load page 10 and `5BE8` to restore page 8. The headless fork acknowledges both requests. The ROM still reads the fixed page 7 signature `07070706` and records `BAD0`, its skip-to-game path. This matches the fork's 32X cartridge setup in `romdb.c`, whose mapper heuristic omits SSF. The December 7 BlastEm source tree has the same omission. In ares the same cartridge finds `LNCH`, matches the payload checksum `27EAE096`, and records `600D` after restoring the game page.

## Local checks

Both ROMs reach the 1,100-frame limit on unmodified BlastEm 1.0.0. The exact files in the preview ZIP pass the same command. Use a working directory with BlastEm's three 32X BIOS files.

```sh
blastem -b 1100 -m 32x "/path/to/Altered Beast - Bare.32x"
```

With the unmodified tracing fork, the fixed Bare applies 742 flips including the four startup flips and the Launcher fallback applies 747. The same totals are observed with the private emulator patch. In ares the two ROMs show the Mega Drive backgrounds and credit-started gameplay. YM2612, PSG and PWM are active in both. The Launcher audio during the cabinet scene matches the existing reference to within 0.03% on each stream.

The instrumented BlastEm fork captured the public Bare still black at frames 350, 720 and 900. With the ROM fix, the same emulator shows the Bare title and then the attract demo with backgrounds and sprites. The new Launcher also shows the attract demo after its mapper fallback. The composited frames are in `build/compat-dec09/blast/`.

Bare passed all 11 frontend cases and matched MAME live records at all 20 attract checkpoints. The picture check skipped the checkpoints whose reference and sampled game frames differed. Both images pass the build placement checks. The Launcher leaves 92 bytes below the primary SDRAM code limit at `06038000`. Both packaged ROMs also rendered in 1,050-frame ares smoke tests under NTSC-J and PAL with zero 68000 span timeouts. The Launcher recorded `600D` after restoring the game page in both regions.

Bare completed a 65,001-frame ares soak with 64,991 game ticks. All 56,647 requested flips applied. There were zero 68000 span timeouts and zero malformed tile records. One of the 42,132 work-RAM packets was ready for the next VBlank at the end of the run. The soak script labels a shared counter as `flip_timeouts`. That counter also counts text palette changes, so use the confirmed flip totals for this comparison.

The local `build/compat-dec09/player-bundle/Altered Beast - Compatibility Preview.zip` contains `Altered Beast - Bare.32x`, `Altered Beast - Launcher.32x` and their SHA-256 sums. Both ROMs were rebuilt from `b48ec1a6` and compared byte for byte to the tested payloads, excluding the final 48-byte build stamp.

The comparative traces, debugger logs and emulator proof patch are kept locally in `build/compat-dec09/`. The BlastEm patch is separate from the ROM code. The public control is [build-2929](https://github.com/mholzinger/sega16-2-32x/releases/tag/build-2929).

Mike confirmed that the 4 MiB Bare preview boots and plays on his Analogue Pocket. The tested SD card entries `altbeast.32x` and `Altered Beast - Bare.32x` contain the same ROM built from `b48ec1a6`.

Fusion 3.64's default Wine video backend aborted inside MoltenVK. Using OpenGL let the process run, but the Wine window was unavailable for capture, so the sprites-only report remains unverified. The office MiSTer refused SSH. On the physical 32X, the first comparison is the 4 MiB Bare against the public Bare on the same flashcart and firmware. Capture whether the first round shows both the Mega Drive background and the 32X sprites, and whether music plays. Then try the Launcher if the flashcart supports SSF paging in 32X mode.

## Emulator coverage while the 32X is in repair

- Use ares for deterministic input replays on both ROMs. Check the composited Mega Drive backgrounds and 32X sprites, cabinet load and bank restore, and the YM2612, PSG and PWM streams. Retain the five-round frontend checks, first transformation return, NTSC-U/NTSC-J/PAL smoke runs and the long Bare soak. Use MAME for matching arcade checkpoints and transitions.
- Use stock BlastEm 1.0.0 and the instrumented fork for cold boots and the unsupported mapper path. The exact packaged Bare reaches the game. The Launcher detects the missing page and skips the cabinet. Keep Fusion 3.64 as a separate check for the reported sprites-only behavior once it can be run with video capture.
- Use PicoDrive as an additional engine for the released-size images and warm resets. The exact preview Bare and Launcher cold-booted in the official arm64 libretro build `2.05-1890c29`. Bare showed Round 1 with backgrounds, sprites and active stereo audio. Launcher displayed the cabinet, accepted Launch and reached Round 1 with active audio. The locally installed `2.04-26ecb2b` also passed the cold-boot checks.
- A soft reset at frame 1600 in PicoDrive 2.05 left the preview Bare and the public `build-2929` Bare black and silent through frame 2999. The preview Launcher returned to its cabinet and later went black after Launch was pressed again. Virtua Racing Deluxe and Knuckles’ Chaotix both recovered under the same reset test. The Bare failure predates the framebuffer handoff fix. Its behavior on a physical 32X is still open.
- Mike confirmed that both packaged ROMs work on the Analogue Pocket’s 32X FPGA core. The Pocket result is separate from the BlastEm runs. The original add-on’s reset behavior, flashcart firmware and mapper support, cartridge bus timing, and the video and audio output chain still need a physical check.

The PicoDrive runner, captured frames and WAVs are in `build/compat-dec09/picodrive/`. The official core came from the [Libretro arm64 buildbot](https://buildbot.libretro.com/nightly/apple/osx/arm64/latest/). The cold and warm cases loaded the same packaged ROM hashes using the same input tapes.

## BlastEm with working SSF paging

The local BlastEm branch `compat/32x-ssf2` at `fb4285d` maps the `SEGA SSF` header to a shared cartridge window. A 68000 mapper write changes the bytes visible to both SH-2s and to the 68000's 32X ROM window. The normal 4 MiB Bare path still reaches the 1,100-frame limit.

The exact 5.5 MiB preview Launcher passed with both captures and read-back. Page 10 showed the cabinet and matched the expected `27EAE096` payload checksum. Pressing Launch restored page 8 and recorded `600D`. The first replay showed Round 1 with the Mega Drive background and 32X sprites. A second replay selected Starting Round 5 through the cabinet DIP sheet, then mapped page 9 and showed the Round 5 playfield with sprites through frame 2800. The 68000/SH-2 trace recorded requests `5BEA`, `5BE8` and `5BE9` in that order. YM2612, PSG and PWM each produced nonzero samples in the cabinet scene and during Round 5 after page 9 was mapped.

The macOS arm64 build, working source patch and screenshots are under `build/compat-dec09/`. To run the build locally from the port worktree:

```sh
cd build/compat-dec09/blast
../blastem-ssf/blastem-ssf -m 32x "../player-bundle/Altered Beast - Launcher.32x"
```

The production binary is `blastem-ssf/blastem-ssf` and the source patch is `blastem-32x-ssf.patch`. The separate instrumented build drives the scripted controller inputs and records chip activity. Its composite capture is `blast/ssf-launcher-rounds.png`.

Stock BlastEm 1.0.0 still cannot expose this cabinet page to the ROM. The newer upstream snapshot `b9db24172309` implements a 32X mapper path but does not select it for this ROM. Forcing that path with a scratch SRAM-header change failed with an SH-2 fetch of `FFFF` during startup. A local source patch that recognizes the header and preserves the existing SH-2 mapping across the RV transition reached page 10 and returned to page 8. That upstream snapshot showed background corruption on both the Launcher and the linear Bare control. Use the tested local branch above for the complete video and paging pass. [Upstream mapper changeset](https://www.retrodev.com/repos/blastem/rev/dc06a56fddeb)
