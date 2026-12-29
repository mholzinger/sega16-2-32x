# Validate each immutable scaled pose once per page generation

**Decision · Keep Packed Bare Idle96 as the control. Leave R60ZBPROOFS=1 opt-in.**

The cache removed the repeated row scan during two dense scenes. In the
modified ares death replay, flip frames increased from 38 to 40 and
five-frame gaps fell from five to one. The entrance and follow-up together
lost four flips. The four phases went from 357 to 355 in 613 video frames.
Normal play tied on flip count with different gameplay. There is no
demonstrated overall presentation improvement or hardware result.
A recurring one-line difference in the entrance also blocks promotion.
The [scanline investigation](#two-recurring-scanlines-to-investigate)
gives the positions and the next trace to run.

## Implementation and ownership

The parent is the playtested [Idle96](PACKED-IDLE-2026-12-19.md) line at
e82a1efe. The separate Rows and plane-counter trials are excluded.
100f1c22 repairs the host dispatch and palette fixtures. 31d1ec53 adds the
cache. 2de60c89 covers remaps, cold and warm lookup and larger directories.
8ec2e8d4 compiles the cache branch out when disabled. In the first off
build, passing a constant null pointer still changed 17 instruction bytes
in the lookup's binary search, so the off case was rebuilt explicitly.

* In sh_src/r60/r60_workingset.h, r60_ws_zb_lookup always checks the page,
  header, extent, complete key and zoom, directory offset and dimensions.
  On first use it walks every row, including those below a short draw.
  Only a successful complete check sets the pose bit. An absent cache or
  index 64 and above always takes the full scan. A miss cannot set a bit.
* sh_src/r60/r60_baked_sprite.inc owns two slave-private 32-bit words. A bit
  refers to an immutable directory index, independent of sprite slot, x,
  palette, visible height or clipping. No pointers survive a lookup. The
  separate OR1 bounds checks, admission and both row copiers stay in place.
* sh_src/r60/r60_main.c clears both words at boot, before the frontend
  takes over and on every observed generation transition after the page
  barrier and before binding the pass. The comparison handles 65535 → 0.
  If a future backend changes bytes within a lease it must invalidate the
  set first or use the uncached path. Do not reuse this state across atlases.

The older optional slot-token design at da412421 supplied prior art.
This implementation leaves AB1, the 4 KiB prepared arena and the sprite
slots alone. Generated graphics are unchanged. No extra mapper request,
asset page or change to the 68000 executable is needed.

## Measurements

The test was the existing Packed Bare configuration with 96 idle spins,
the same MC1 input and one additional build option, R60ZBPROOFS=1.
Use the build flags in the [Bare compositor report](NEFF-PACKED-BARE-2026-12-15.md)
plus R60IDLESPINS=96. Use the same input paths for both arms. Only the
candidate has -DR60_ZB_PROOFS. Both player images are 4,194,304 bytes.
The 68000 ELF and the entire working-set region from file offset 0x380000
through the start of the 64-byte guard match. The hot placement check
kept all 29 hot functions and 802 dispatch entries. Main resident code
grew 20 bytes, ending at 0x06037f28. The player second code region still
ends at 0x06018ecc. The lookup text range grew 92 bytes. Symbol positions
outside it changed, so measured scheduling changes can include layout effects.

### Reproduction and build identity

The build used sh-elf-gcc 15.2.0. The final experimental player is
`build/port/rom/Altered-Beast-Packed-ZBProofs-8ec2e8d4.32x` in the
trial worktree. It takes normal controller input. A byte comparison
excluding only the final 48-byte S16B revision and time record matched
the tested 31d1ec53 player. With the option off, the 8ec2e8d4 rebuild
matched the playtested 0950ae45 Idle96 player by the same test.

| File | SHA-256 |
|---|---|
| Idle96 player | `850ef142df600ece2e038305f4f15381794f2d5f195061500c0de018b0d72927` |
| Tested cache player | `3ada7fd3895925accf0eef7148b1be4cb7f335b5c5b63f51260ac8c2011f8dc9` |
| Final cache player | `764b673287d28950038e2f00caa91a1d1d5ce3e6ac1fd086ead58af01fc7b19f` |
| Packed MC1 | `d7674899238e2555d42df0bdca7e49698ac665c913f4da0359a0eef6c3a1d801` |
| Normal input tape | `491b2cd409b5ce4c9bf85767c3f17fe38fa4a9c54af1b4314063e39b35423220` |
| Idle96 boss diagnostic | `d9cf55a52f8d3b0d1a8d3be694be6141cd90bbe7b56337a098fede7dba6f9f1f` |
| Cache boss diagnostic | `7c5e08d7eeace6c135a4163bdab3a0de9fc6974bb8cca610d6ea734429e576d7` |

Local evidence is under `build/zb-validation-20261228` in the original
checkout. See `suite.log`, `testlogs/`, `validate.log`, `gate-cached.log`,
`normal-report.txt`, `boss-report.txt`, `final.log` and `delivery/`.
The saved Idle96 profiles are in `build/packed-tune-20261219`.

### Fixed boss diagnostic

The control is the saved Idle96 slow-boss replay. The candidate uses the
same level-one input, form 3 at tick 120, survival and scroll override.
This is separate from the playable ROM. The modified ares fork 53d5ad2dd
used the SH-2 interpreter and the project settings
`--bus-model bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78`.
The four profile prefixes reproduced the corresponding portions of the
9,000-frame state and flip logs. The controls and trial hit all four
handler windows on the same frames, ending on tick 8,088.

| Active phase | Frame interval, end excluded | Idle96 → cached flip frames | Identical tables | Flips on identical tables |
|---|---|---|---:|---|
| Entrance | 6899–7142 | 186 → 183 | 229 | 182 → 179 |
| Materialization | 7142–7268 | 48 → 48 | 110 | 44 → 44 |
| Death smoke | 8527–8651 | 38 → 40 | 109 | 36 → 37 |
| Follow-up | 8651–8771 | 85 → 84 | 114 | 82 → 82 |
| Total | 613 video frames | 357 → 355 | 562 | 344 → 342 |

The table counts distinct frames with a VDP flip by current active handler.
A flip can repeat an image. Matched tables compare all 1,024 sprite bytes
at the same unambiguous tick. The live sample can be taken mid-update.
The whole 9,000-frame run, including long periods outside these handlers,
went from 6,833 to 6,842 flip frames. The scope matters.

| Profile metric | Materialization, control → cache | Death, control → cache |
|---|---:|---:|
| Lookup entries | 124 → 125 | 383 → 407 |
| Row headers examined by validation | 6,408 → 0 | 20,311 → 0 |
| Lookup modeled cycles | 1,008,899 → 417,805 | 3,177,912 → 1,373,658 |
| Share of slave cycles | 2.09% → 0.86% | 6.67% → 2.88% |
| Ordinary baked copier entries | 234 → 224 | 402 → 425 |
| Right-clipped scaled entries | 34 → 35 | 160 → 174 |
| Pooled stall cycles | 6,192,729 → 6,287,390 | 6,378,435 → 6,564,455 |

Zero in the two windows reflects warm poses. Through frame 7,141,
15 first-use scans had already checked 810 rows. Over 9,000 frames, 915
cacheable checks included 15 scans and 900 reuses. The cost reduction in
the lookup was 58.6% and 56.8% with different call counts. The measured
death reduction was about 3.79% of that slave window. Other work used
the time. No reduction in pooled stalls in those two intervals was observed.

Subtract the cumulative PC profiles with tools/sh2_profile_window.py and
the diagnostic's own symbol map. For this build only, count slave entries
at 0x022a34ac, cache tests at 0x022a35de, first scans at 0x022a35e0 and
row-header loads at 0x022a3606 (control 0x022a35d0). The next symbol is
0x022a3764 on the candidate and 0x022a3708 on the control. Sum modeled
cycles, not instruction shares. Pooled counters include framebuffer traffic.

### How long must a check stay valid?

A separate diagnostic moved the reset out of the generation-change
condition and into every accepted pass, immediately after R60_PAGE_SLAVE.
The 9,000-frame profile ended at tick 8,088 with the same handler windows.
The lookup bytes and PC addresses matched the generation build. Other
code moved. Neither run took the out-of-capacity path at 0x022a35c6.
The flat, 45-entry test atlas does not exercise live page replacement.
The host fixtures cover invalidation and oversized indices.

| Scope | Eligible | Full scans | Reuses | Row headers read | Flip frames in phase order |
|---|---:|---:|---:|---:|---|
| One pass | 892 | 892 | 0 | 48,571 | 186 / 47 / 38 / 85 |
| One generation | 915 | 15 | 900 | 810 | 183 / 48 / 40 / 84 |

The per-pass counterexample finished at 356 flip frames and provided
no reuse at all. The useful repetition crosses pass boundaries. Keep
that diagnostic separate from the player. Its local script is
`perpass.py` and the diagnostic SHA-256 is
`2c863aa9b9dc2355828226f01049726cc211b160fbad986f69904fdd7c678098`.

### Same placement and source tick comparisons

The additional five 9,000-frame runs used the fork's deadline trace in
frames 6,800–8,999. The two bus-modeled runs reproduced the prior
profile's flip events exactly over that interval. Both took screenshots
on every frame in 6,894–7,273 and 8,495–8,779. The stock-cost runs used
the same captures with the bus model disabled. Their handler windows
started one frame earlier. The extra bus-modeled arm replaced only the
conditional branch at 0x022a35de in a local copy of the cache diagnostic
with a NOP. It keeps placement and bookkeeping but forces a full check.
This control still includes the cost of bit tests and updates.

| Active-handler flip frames | Idle96 | Forced rescan | Cached |
|---|---:|---:|---:|
| Entrance | 186 | 184 | 183 |
| Materialization | 48 | 48 | 48 |
| Death smoke | 38 | 38 | 40 |
| Follow-up | 85 | 84 | 84 |
| Bus model total | 357 | 354 | 355 |
| Stock cost total | 398 | — | 398 |

Two of the three entrance flips lost against Idle96 were already absent
in the forced rescan. Reuse gained just one net flip over that arm. Counting
vblank intervals with a flip by the tick that supplied the snapshot gives
358, 355 and 359 in the same column order. The latter counts use a different
phase boundary and unit. Even the sign of the small change against Idle96
depends on how the presentation is attributed.

The replay analysis associates the most recent game tick write at
0x0602fc2a with snapshot publication at 0x06028e36 and the subsequent
display flip. Each cell below counts common presented source ticks with
an exact RGB match in **any** pair of captures from the flip frame or
the next frame. That allowance handles scanout timing and can also
match an adjacent held frame. This is a partial comparison of shared
ticks, with no credit for extra presentations in either arm. The active
area is the 1,280 × 224 image at canvas offset (65, 11).

| Scene | Stock active area | Bus model active area | Bus model entire canvas |
|---|---:|---:|---:|
| Entrance | 185/185 | 159/184 | 157/184 |
| Materialization | 47/48 | 21/40 | 21/40 |
| Death smoke | 19/23 | 12/19 | 12/19 |
| Follow-up | 75/75 | 52/71 | 52/71 |
| Total | 326/331 | 244/314 | 242/314 |

For the 70 bus-modeled active-area mismatches, the closest pair by changed
pixel count differed on a single scanline 68 times. The other two were
a widespread change at tick 6,152 and a small strip in the follow-up.
The stock-cost comparison also had five mismatches, including large
differences in the death flash. A shared source tick alone does not
guarantee identical composited frames.

### Two recurring scanlines to investigate

At native 320 × 224 coordinates the first difference occupied x=22–40
on y=113. The second occupied part of x=5–15 on y=142. For each strip,
take the set of RGB sequences seen at that position over the two
stock-cost runs in the same capture window. Count frames outside this set
in each bus-modeled run. A second forced-rescan capture reproduced its
earlier flip, deadline and game-state logs byte for byte.

| Strip and capture range | Idle96 | Forced rescan | Cached |
|---|---:|---:|---:|
| y=113, frames 6,894–7,273 | 0/380 | 0/380 | 191/380 |
| y=142, frames 8,495–8,779 | 142/285 | 0/285 | 0/285 |

For the first strip, 186 of the 191 unusual frames followed a flip
selection of 0. For the second, 134 of 142 followed selection 1.
Here selection means the last VDP flip logged through frame F−1 for a
capture at F. This is a correlation. The stock-cost set is a diagnostic
reference, with no claim that every reference pixel is correct on hardware.
The two strips occurred in different builds. The evidence does not
identify a bad pose or establish whether the defect is in the game or
the emulator's timing model.

Reproduce with the window and watch list in the local `delivery.py`.
The original checkout also holds `priced-delivery.json`, `stock-delivery.json`,
`verify-delivery.log`, `priced-nearby.log`, `banks.log` and `recheck-img/`.
The next trace should start **before** frame 6,894 or 8,495. Both strips
are already suspect by the time the corresponding phase begins. Follow
the last writer of those framebuffer words on each bank, record the
saved spans, the selected clear path in `sh_src/r60/r60_main.c:918–939`,
the fill completion and FEN wait in `sh_src/r60/r60_clear.inc:11–37`,
and the actual flip. Preserve the existing waits during diagnosis.

### Normal player

| Modified ares, frames 1800–4799 | Idle96 | Cached |
|---|---:|---:|
| Flip frames per 1,000 | 593 / 702 / 974 | 596 / 699 / 974 |
| Total flip frames | 2,269 | 2,269 |
| Three-frame gaps / four-frame gaps | 49 / 3 | 47 / 0 |
| Pooled stalls | 246,005,317 | 250,927,723 |
| Ending tick | 3,926 | 3,924 |

The same controller tape produced just 62 identical full sprite tables on
2,998 shared tick keys, with 39 versus 35 flips on those keys. None of the
455 scaled lookups in this candidate interval reached a cacheable pose.
Do not attribute the changed gaps or the 2.00% increase in modeled stalls
to a direct saving from warm hits. Neither measured interval recorded a
torn build, slave timeout or dropped tick. The existing emulator messages
about FEN and overlapping fill operations still appeared. No timing fence
was removed and their cause remains unverified.

## Correctness and limitations

The 48 diagnostic scripts passed when supplied the actual inputs. The
stock run_all.py passes no arguments and reports 47 passes and one failure
because check_logic_ticks.py requires four files. The explicit test batch
supplied the baseline and candidate write CSVs and final RAM dumps to it
and the actual 45-entry neff45.zb1 to check_workingset_runtime.py.
The sanitizer tests cover all 64 bits, the first uncached index, rejected
final rows, changed headers, both page predicates, rollback, frontend and
generation transitions. The palette test exercises the current shim with
WRAM staging both enabled and disabled, including its negative control.

The fresh stock-timing 2,250-frame write trace matched 237/237 US MAME
demo A and 175/175 demo B object and sprite samples. All 1,631 common
completed tick/frame keys matched for objects, sprite priority order and
score/entry RAM. Full screenshots at 1,020, 1,360, 1,700 and 2,040 matched.
At 600 the difference was confined to canvas row 241. This comparison
does not cover all timing or frozen scenes.

The unmodified `tests/demo-b/check_demo.py` run with DEMO_PROBE=1
matched all 20 live-record targets against the arcade. The H #7 check
used its documented one-game-frame fallback. H #13 reconstructed the
end of game frame 1,307. T and E cleared their stored picture checks.
A, H and B had different game-frame keys from the stored reference.
Those three comparisons were skipped. No baseline was rewritten.

A separate direct Idle96 comparison used exactly the same port frame,
tick, game frame and latch for each of the five picture targets. Full
72,192-byte 32X DRAM dumps matched at frames 46, 236, 579 and 1,168.
At 1,661, 42 bytes differed on rows 35–47. The five-frame motion control
differed by 8,420 bytes in the gate region. The small delta falls within
the gate tolerance but still precludes byte equality. See `direct.log`.

In the bus-modeled diagnostic, screenshots at 6,900, 7,150 and 7,240 matched.
At 7,190 and 8,840 the differences were confined to one scanline each.
At 8,500, 8,610 and 8,999 the last flip fell on different frames and larger
image differences remain. In particular at 8,610 the control last flipped
at 8,606 and the cache build flipped at 8,610. All six normal controller
screenshots differed in the modeled replay. Equal image sequences have
not been established by the state comparisons.

The office MiSTer resolved, but two SSH attempts timed out.
No files were staged remotely. No FPGA or physical 32X result is claimed.
Keep the prior player for everyday use. Clear the scanline issue before
testing the next independent speed experiment. The ordinary baked copier
(r60_bk_rows) consumed 16,222,011 modeled cycles, 34.07% of the cached
death window, compared with 2.88% in the lookup. Re-evaluate the Rows
trial at 61ee7051 against Idle96 with these same image checks before
combining optimizations.
