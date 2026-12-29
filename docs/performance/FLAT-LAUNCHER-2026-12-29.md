# A fixed 4 MiB cartridge with the cabinet

Local player candidate `Altered-Beast-Flat-Launcher-03a0edcd.32x` from
`03a0edcd`. The public release remains build 2981. A physical console,
an FPGA playtest and a full game clear are still outstanding.

SHA-256 of the 4,194,304-byte image

`59a3186e09221bfe44104620d411dc4e72776ed8a5fd521468d94dca27b10103`

## Build

Start with build 2981 Bare's prepared game inputs, the same packed Neff
MC1 and the original cabinet payload. Keep the 29-function hot set. Use
absolute paths for the two local assets when passing the following flags.

```sh
make candidate NAME=flat-launcher \
  EXTRA="CARTFLAT=1 LAUNCHER=1 LAUNCHER_PAYLOAD=$PWD/build/line-inputs/launcher_payload.bin R60CUTFLIP=1 R60WRAMPLANES=1 R60WRAMDMA=1 R60TEXTBLANK=1 R60BAREPACK=1 R60MACROPACKETS=$PWD/build/line-inputs/neff-packed.mc1 R60IDLESPINS=96 R60ZBPROOFS=1"
```

The measured build used `make port` with the expanded flags in the local
build log. The cabinet, sound and graphics are existing project inputs.
The header is SEGA 32X and declares the last byte at 0x3fffff. No extra
mapper pages are linked. The 68000 has no cart bank service in this build
and neither launcher entry requests a bank switch.

## Placement

| ROM offsets, end excluded | Contents |
|---|---|
| 0x1e1000–0x1ea000 | Additional decoded sprites in windows 6 and 4 |
| 0x1ea000–0x234000 | Fixed sprite index, local poses, scaled atlas, runs and packed Neff data |
| 0x380000–0x3ba620 | Bare's 239,027-byte music blob and 109 bytes of padding |
| 0x3ba620–0x3fa564 | Cabinet header and unchanged 261,940-byte program and assets |
| 0x3fa600–0x3fefc0 | Additional decoded sprites in window 5 |
| 0x3fefc0–0x400000 | Compositor reservation and 64-byte guard including stamp |

The fixed layout retains the 68000 smoke entry at its original address.
The sprite data is baked without a music prefix. The compositor still
executes in its original slot. An earlier link exceeded the main SDRAM
code allocation by 168 bytes. Using Bare's placement for the clear and
bank-busy helpers resolved this. The main and secondary code regions end
at 0x06037f3c and 0x06018efc. All 802 dispatch entries passed the link test.

A binary comparison confirmed the cabinet matches the paged release,
and the sprite ROM range, tiles, tile index, MD sprite art, music, speech,
effects, 45-pose atlas and packed macros match Bare. The space comes from
fewer predecoded sprite frames. Across the art corpus those frames cover
75.6% of plotter words, down from Bare's 89.6%. The renderer decodes
remaining frames from source art during play.

## Checks

* 49/49 host diagnostics passed, including synthetic assembly and link
  checks for the fixed cabinet, data, compositor, guard and overflow.
* Stock BlastEm 1.0.0 ran to 1,100 frames. Instrumented BlastEm ran to
  2,800 frames with no observed page change, zero framebuffer DMA source
  words and 79,283 work RAM words. A separate Round 5 input run showed
  active YM2612, PSG and PWM in both cabinet and game.
* ares recorded slot 7, matching cabinet checksums 0x27eae096 and status
  0x600d. It returned 0 for US, 1 for JP and 0x54660480 for the Round 5
  DIP selection. PicoDrive 2.05 showed the JP cabinet, credited gameplay
  and Round 5. US captures at 420, 680, 1380, 2149 and 2399 were pixel
  identical to build 2981 Launcher.
* PicoDrive soft reset at 1600 followed by launch at 2550 ended black
  and silent at 3899 on both builds. Use a cold boot.
* After a single launch at frame 600, compare both 2,850-frame ares
  traces with the cabinet's 600-frame input delay removed from the frame
  numbers. The 1,624 shared game-state keys had zero object, sprite
  priority, score or entry differences. Both builds passed 236/237 A and
  175/175 B arcade samples. The strict gate rejects the ambiguous demo A
  sample at MAME frame 472. Tick 8 occurs at offsets −32 and +10, with
  the latter matching. No test threshold was changed.

## Delivery

Modified ares, `bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78`. Count
frames with at least one flip. The two cabinet runs add 600 frames to
the Bare controller tape and sample frames 2400–5399. Bare samples
1800–4799. The prototype and final player match outside the build stamp.

| Build | Flip frames / 3000 | Per thousand | Four-frame gaps |
|---|---:|---|---:|
| 2981 Bare | 2205 | 609 / 702 / 894 | 0 |
| 2981 paged Launcher | 2242 | 603 / 717 / 922 | 1 |
| Flat Launcher | 2231 | 605 / 699 / 927 | 2 |

These totals describe individual runs. The two cabinet runs had identical
sprite tables at only 177 of 3000 shared tick keys. They show no reliable
speed ranking. Existing FEN and fill warnings remain. Next, check a cold
boot, scrolling, the first transformation and dense smoke on the same
console and flashcart that previously showed garbled scenery.

Local evidence is under `build/universal-20261229/`, including the named
build and smoke logs, `suite.log`, `extras.log`, `aligned.log`,
`diagnose.log`, `verify.py`, `perf.py` and `stats.py`.
