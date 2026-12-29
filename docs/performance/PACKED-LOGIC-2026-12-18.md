# Packed Bare game logic experiments · 18 December 2026

The baseline is the 4 MiB Packed Bare player from b495f131. The three
changes are cumulative on perf/packed-logic-20261218. The diagnostic replay
is a different ROM. Do not use it for manual play.

| Build | Change | Safety condition |
| --- | --- | --- |
| 36ef3ff4 | Inspect the high-score start and edit bits before translating pointers | Poll both players and preserve A6, startup priority and completion |
| 73ddb9d0 | Remember one 16-bit index per object slot, 128 bytes total | Validate bounds and the live full address before dispatch, including after slot replacement |
| 40875bcb | Skip groups of four negative priority tags, then copy three aligned longwords for each live record | Keep mixed groups ordered, leave the fourth word untouched and write both terminators |

## Player measurements

Modified ares 53d5ad2dd, master SH-2, cumulative PC profiles at 1,800
and 4,800 frames. Subtract the first from the second. Use the same normal
controller tape and bus settings as the logic atlas
(`bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78`). The logic sum includes
generated wrappers. Costs are exclusive modeled cycles.

| Measure | Packed | + Guard | + Dispatch | + IRQ |
| --- | ---: | ---: | ---: | ---: |
| Name entry and text helper | 16,101,159 | 3,858,863 | 3,860,896 | 3,853,883 |
| Object dispatch | 55,401,995 | 55,875,552 | 41,560,322 | 42,671,886 |
| IRQ4 | 22,497,740 | 22,525,644 | 22,497,785 | 19,801,216 |
| Total indexed logic | 515,879,053 | 498,852,170 | 487,814,137 | 498,160,478 |
| Logic instructions | 83,584,677 | 81,442,587 | 75,481,741 | 74,984,867 |
| Video frames with a flip | 2,148 | 2,224 | 2,250 | 2,147 |

The guard removed 6,000 idle text calls in this interval. Dispatch entered
3,000 times in all four builds. IRQ4 entered 3,001 times in the first three
and 3,000 in the last. The same host-frame input can reach different
game states. Final ticks were 3926, 3926, 3927 and 3927. The workload
was not identical. These results identify costs and do not establish
an overall frame-rate gain. In particular the last change cuts IRQ work
but loses the apparent presentation gain on this tape.

## Correctness checks

- All player variants fit 4,194,304 bytes with 29 hot functions and 802
  dispatch entries. The combined build leaves 64 bytes before the first
  baked-art boundary and 308 bytes below the second hot-region ceiling.
  The 68000 ELF matches the Packed baseline byte for byte.
- In a separate 2,200-frame stock ares player test the final tick was 1325
  in both builds. Frames 899, 1199, 1499, 1799 and 2199 matched pixel for
  pixel. PWM, PSG and YM2612 were active. Only PWM was byte-identical.
- A full SDRAM write replay of 2,250 attract frames reconstructed both
  final RAM dumps exactly. The completed-tick snapshots matched every
  live object and its owned sprite entry at 237 unambiguous MAME demo A
  samples and 175 demo B samples. Across 1,631 shared tick and game-frame
  keys the two ROMs also matched ordered sprite data and high-score RAM.
  The baseline had one additional key. This excludes frozen and ambiguous
  arcade ticks. Video-frame samples can land in the middle of a game tick.
- The host tests exercise both players, simultaneous name entry, timeout,
  rejection, edits and commits. The scan checks cover all 64 slots and
  every generated key, replacement and unknown addresses, plus 5,122
  ordered sprite tables. The sprite macro decoder test passed.
- The 512-byte address/pointer cache would exceed the available fast RAM.
  The first grouped scan exceeded the art boundary by 16 bytes. A 12-byte
  builtin copy required an unavailable libc symbol. The final three
  aligned loads fit. The generic unaligned loads are unchanged elsewhere.
- The packed diagnostic needed room for its extra 440-byte tick mirror.
  Only that configuration moves the write-only marker ring to linker-
  bounded scratch at 0x06030e80. Its count stays in zeroed memory. The
  normal ROM has no forced form, invulnerability or diagnostic pad tape.

## Repeating the checks

From the worktree with the Packed Bare inputs prepared, build with the
[existing player recipe](NEFF-PACKED-BARE-2026-12-15.md). The local
`build/logic-tune-20261218` directory in the parent checkout also contains
the build scripts, disassemblies, PC profiles, normalized results and ROMs.
The replay probe temporarily adds the existing scroll-lock override to
the isolated build. It is absent from the player.

```sh
cc -std=c99 -O2 -Wno-pointer-to-int-cast -fsanitize=address,undefined \
  tests/diagnostics/check_name_entry.c -o build/check-name-entry
build/check-name-entry
python3 tests/diagnostics/check_logic_scans.py
python3 tests/diagnostics/check_sprite_macro.py
python3 tests/diagnostics/check_logic_ticks.py --help
```

For the last check, record a 2,250-frame US attract write log and final
dump for each ROM using the arguments in the help text. Run the emulator
under the repository lock. Compare both pairs with check_logic_ticks.py.

## Dispatch and IRQ evidence

In the combined player, 38,694 executions of the hint load at 0x06017bce
led to 36 fallback writes at 0x06017c10. The binary search probe at
0x06017c00 ran 351 times. The measured hit rate was 99.91%. This counts
actual instruction visits and replaces the estimate from frame-end slots.

IRQ4 ran 192,000 aligned tag tests at 0x02304162. The empty path at
0x0230416e executed 176,092 times. The remaining groups needed 63,632
individual tag checks. The two terminator stores remain in the binary at
0x0230417a and 0x0230417c.

## Fixed Neff replay

The diagnostic used the existing forced route, including its scroll-lock
override, through frame 8,800. Flips below are attributed to the phase
of the **source snapshot**. A deadline falling in a phase may instead be
presenting an earlier snapshot.

| Phase | Packed | Combined | Longest hold in VBlank intervals |
| --- | ---: | ---: | --- |
| Entrance | 187 | 188 | 3 → 3 |
| Materialization | 48 | 49 | 4 → 3 |
| Death smoke | 37 | 37 | 4 → 4 |
| Follow-up | 83 | 83 | 3 → 3 |

Across the whole trace the number of deadlines with flips moved from
1,160 to 1,161 out of 1,999. This is a small change. The candidate had
zero packed draw failures. Of 33 jointly presented materialization
snapshots, 32 matched pixel for pixel. At source tick 6339 the only
difference was the blinking PUSH 2P START prompt, absent on the candidate
at frames 7252–7253. The bounds were x=869–1280, y=27–34 in the headless
capture. The prompt returns two frames later than the baseline. There was
no difference outside that rectangle in either frame.

The normal player is Altered-Beast-Packed-Logic-40875bcb.32x. It was
rebuilt after committing. Only the trailing build stamp differs from the
tested grouped.32x. SHA-256 is
`b699b3c6661b29541fa3eeb5f280738a6aa25dba123dfd0b025c7e87f057b506`.
The MiSTer resolved but refused SSH and the remote launch
service. No hardware deployment or release was made.

## Game-frame keyed controller check

The second controller replay used stock ares and keyed the input file to
port_gf_count at SDRAM offset 0x714. All four builds reached game frame
4753 and tick 0x0F39. Among game frame keys [1800, 4700), the baseline,
guard, cached and combined builds had flips at 2,563, 2,578, 2,578 and
2,580 sampled frames respectively. The combined build agreed with the
baseline tick at 2,899 of 2,900 keys, but agreed on both tick and sampled
sprite list at only 436. Just 410 keys had identical lists and ticks
in all four runs. On that subset the counts were 351, 349, 349 and 347.
These are frame-start observations and may be mid-update. They do not
establish identical gameplay or a general improvement in presentation.

Use the combined player for the next hands-on comparison. Check input
response, game-over name entry, sprite pop-out and the flashing second
player prompt. Keep the previous Packed ROM as the reference until hardware
and controlled interactive gameplay checks are complete.
