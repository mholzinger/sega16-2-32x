# Altered Beast transformation return

The round-one replay forces the werewolf transformation at native tick 4096. It uses the same level-one input tape, lives refill, and DIP settings in MAME and on the port. The capture starts before the cut and follows the playfield return.

## What failed

The 68000 reads plane packets A and B through the 32X write-bank window. The slave could copy both, request a flip, and give the 68000 the window while the request was still pending. If VBlank applied that request before the consumer finished, the same addresses pointed at the other bank. The port had already updated its name-table shadow when it built the packet.

The new trace records the staging generation, the header IDs and hold bits at publication, the flip request, and the 68000's completion post. That post includes separate A and B completion bits in diagnostic builds. A span can acknowledge with both bits clear. On ares, generation 3361 was present in the window at the flip request and neither packet was applied. The office MiSTer repeated the failure on new generations 2369 and 2372. In both runs the renderer subsequently published a release packet.

The control with telemetry had a clean sampled post-cut picture on the office MiSTer despite those two lost updates. The older, uninstrumented 4 MiB control had persistent wrong tiles in the November 30 capture. The two controls establish the handshake failure and its potential to strand updates. Other causes of persistent return corruption remain open.

## Candidate

`R60CUTFLIP=1` keeps the bank stable for the return updates and the first packet that releases the MD display. It issues the presentation flip when the 68000 hands back the span. The ordinary span timeout still bounds an unresponsive consumer. The option also keeps the existing cut back-pressure active for the release packet.

The trace and candidate each fit the existing SDRAM limits. Publication moves into the secondary SDRAM code region for either option. The candidate also moves the row-clear helper into that region. The memory guards caught diagnostic builds that tried to keep both in the primary region.

The sampled 128-byte player record matched fresh MAME at ticks 4079, 4158, 4248, and 4322–4327 in the uninstrumented control, the traced control, and the candidate. The frame dump can straddle a native tick, so the comparison uses the matching completed record. The paired captures still show the port holding the MD planes dark at the beginning of the cut and delaying the first gameplay picture as it returns. The packet fix leaves those presentation differences as separate parity targets.

Both ares traced builds passed a settled VRAM audit at frame 5700 with 2,296 correct visible cells, 38,336 matching pattern pixels, and zero invalid descriptors. The candidate still lost one fresh packet immediately after the protected release interval when the ordinary flip schedule resumed. The settled ares audit found no residual error at that checkpoint.

| Capture | Fresh return and release generations applied on both planes | VInts from first return span to release acknowledgment |
| --- | ---: | ---: |
| ares control | 4 / 5 | 10 |
| ares candidate | 5 / 5 | 11 |
| Office MiSTer control | 3 / 5 | 21 |

## Playable builds and hardware status

Both uninstrumented builds linked with the candidate enabled. The 4 MiB Bare build passed all 11 frontend cases, including all five round starts. Its attract gate matched the live object records at all 20 MAME checkpoints. The picture gate skipped the same three phase-dependent baselines as the earlier flat build. The 5.5 MiB Launcher build passed the ares launcher checksum and restored the game bank after Start. The 40-byte launcher status record matched the previous bundle probe exactly.

The office MiSTer produced black captures during both candidate launch attempts. After that it produced the same black captures with the previously verified `build-2897`, including after a reboot and direct load. The accepted ROM's checksum on the device matches its original release image and the launcher points to it. A direct slot-0 launch recovered the picture on December 7.

## Office MiSTer retest on December 7

The direct MGL launch used file slot 0 and the installed `S32X_20260603.rbf` core. The known-good release showed its launcher. The same slot-0 launch successfully ran the exact `parity-flat-trace03` and `parity-flat-held02` diagnostic ROMs with the forced cut. Five post-cut captures per ROM decoded to the same trace for that ROM.

| December 7 capture | Fresh return and first release generations applied on both planes | VInts to the first applied display release |
| --- | ---: | ---: |
| Control | 0 / 4 | 23 |
| Candidate | 5 / 5 | 21 |

The control copied generations 2374–2377 and acknowledged all four spans without applying either plane. Generation 2377 was the first fresh phase-zero packet carrying the display release. The next release packet completed on both planes. Captures then showed red and black cut tiles persisting over the gameplay background for more than 30 seconds. The candidate applied every fresh protected packet, and the sampled return stayed clear of those persistent blocks. Its first ordinary update after the release, generation 2383, still acknowledged without applying either plane. Keep the flag opt-in while that subsequent update and the visible timing differences remain open.

The capture script restored `build-2897` and photographed its launcher after both runs. Captures and decoded spans are in `build/transform-parity/dec07/`.

## First ordinary update and the MAME picture timing

The follow-up extends the existing `R60CUTFLIP=1` protection through the first newly built phase-zero packet after the release. The extension counts staged generations, so a retry of the release cannot use it. The publication guard now reads the return flag from 16-bit header word 1. Its previous 32-bit pointer indexed the scroll field.

On the office MiSTer, `parity-flat-tail01` applied both planes of the first ordinary update, generation 2392, at VInt 5240. The earlier candidate acknowledged that corresponding span without either plane. The extended candidate's first release still completed 21 VInts after the start of the return, and all five checksum-valid post-cut captures agreed. The red and black corruption from the unfixed control was absent in those captures. The following generation, 2393, was the first unprotected update and still went unapplied. ares reproduced the same shift. The timed extension therefore protects the intended packet while leaving the general handoff issue open. Retain the fix as opt-in.

| First visible complete playfield | Capture frame | Native tick or counter range |
| --- | ---: | ---: |
| MAME | 5247 | 4324 |
| Bare, earlier protection | 5241 | 4333–4334 |
| Bare, extended protection | 5241 | 4333–4334 |
| Launcher, extended protection | 5752 | 4333–4334 |

The ares captures bracket each screenshot with the native counter before and after its host frame. They show both protected builds returning the full playfield 9–10 native ticks after MAME. The Launcher build displays the grass band on frame 5751 while the upper playfield is still black. The 68K bank-restoration and launcher checksum records passed after Start. Both variants passed the settled VRAM audit with all 2,296 sampled cells and 38,336 pattern pixels matching.

The 5.5 MiB taped Launcher replay uses the extended renderer without the debug footer. The footer configuration hit the existing `.ramtext` guard at the launcher boundary. The 4 MiB hardware replay used the footer to verify the packet result. The slot-0 launch then restored `build-2897`, verified with a launcher capture.

The next renderer target is the switch back to the ordinary framebuffer schedule. Extending the protected window again would leave the same ownership problem at its new boundary. The Neff cadence comparison follows that gate. Artifacts are in `build/transform-parity/tail/`. The paired ares and MAME frames are in `first-playfield.png`.

## Steady handoff experiments

The first unprotected loss involved two clocks. The SH-2 published in the current 32X write bank. A requested flip selected another bank at VBlank, and the 68000 then acknowledged a span in which it saw neither fresh plane. Extending the return tag simply moved the boundary where the two clocks could race.

The `parity/altbeast-plane-handoff` branch probes holding the bank until the 68000 acknowledges ordinary updates. This protocol can retire the span while the slave waits for a new sprite snapshot. Three variants wait for every valid pair, let ordinary empty pairs follow the original flip timing, or also let the 68000 take a packet on the first line of VBlank after a missed interrupt.

| 5,700-frame ares replay | Before cut, ticks 1200–4049 | After cut, ticks 4380–4699 | Longest gap before cut |
| --- | ---: | ---: | ---: |
| First-ordinary-packet control | 2435/2850 | 255/320 | 3 VInts |
| Hold through all ordinary updates | 2041/2850 | 221/320 | 4 VInts |
| Hold only for packets with work | 2100/2850 | 223/320 | 4 VInts |
| Hold with first-line VBlank consume | 2115/2850 | 217/320 | 4 VInts |
| Replay missed packets | 2142/2850 | 172/320 | 4 VInts |

The counts mark intervals with an applied framebuffer flip. All three experiments showed the full playfield one ares frame sooner than the control, with native counters 4332–4333 around that frame. The two tested on the office MiSTer delivered all five fresh return and release packets, plus all four ordinary packets in each completed trace. Both completed the display release after 20 VInts, down from 21 in the control. The presentation regression in ares kept these variants on the experiment branch. The office MiSTer was restored to `build-2897` and showed the launcher after both runs.

The `parity/altbeast-plane-replay` branch tests another option. Ordinary updates keep the fast flip schedule. After an acknowledgment with a required plane missing, the slave uses the retained staging generation to resend only that plane and holds the bank for the retry. The saved viewport travels with the retry. The next staged generation waits for its turn. A second failure uses the existing shadow rebuild.

In the ares replay, generation 2973 first acknowledged with neither plane applied at VInt 5234. Plane B carried the update and applied on the retry at VInt 5235. The settled VRAM audit passed with 2,296 visible cells, 38,336 pattern pixels and zero invalid descriptors. The playfield first returned on frame 5243, two frames later than the control. The larger slowdown after the cut puts this variant below the cadence gate too. Hardware work on the replay variant remains pending. Captures, flip traces, packet receipts and linker logs for these experiments are in `build/transform-parity/handoff/`.

The scoped transformation fix remains the current candidate. The broader results put a cost on keeping the 68000 packet in the 32X write bank. Decoupling the packet storage from presentation would let the next experiment test transfer cost separately from the bank flip.

## Reproduction

- Use the recipe in `build/port/rom/parity-flat-trace03.cmd` for the control and `build/port/rom/parity-flat-held02.cmd` for the candidate. Both are 4 MiB raw-tile ROMs with the same tape and forced-form settings.
- Decode a finished trace with `python3 tools/cut_trace.py capture.png`. Phase 4 is the return. The first fresh phase-zero packet with `display_hold=0` carries the display release. `new_stage` selects fresh generations. `md_applied=3` means both A and B completed on the 68000.
- Captures, watched state, and VRAM checks are in `build/transform-parity/`. The paired screenshots are in `mame-return-comparison.png` there.

## 68000 work-RAM queue

The `R60WRAMPLANES=1` experiment copies ordinary plane packets to 68000 work RAM while the framebuffer bank is stable. The 68000 sends a receipt as soon as the copy completes. It applies the queued tiles, scroll and palette on the next VBlank. The flip can go ahead after the receipt. Display-held, return-tagged and oversized packets still use the direct path. The queue drains before the options screen takes ownership of VRAM.

The first replay exposed 1,045 wrong pattern pixels with correct name-table descriptors. The grouped tile decoder had a framebuffer-only address limit. It now uses the staged packet's copied length for WRAM sources. The 68000 copies only the populated prefix of packet B and its palette when present. The initial launcher build reached the 68000 boot-stack fence, so the banked build reserves a smaller queue for plane A and uses the direct path for packets that exceed it.

| 5,700-frame ares replay | Before cut, ticks 1200–4049 | After cut, ticks 4380–4699 | Longest gap after cut |
| --- | ---: | ---: | ---: |
| Scoped return fix | 2,435 / 2,850 | 255 / 320 | 3 VInts |
| Work-RAM queue | 2,475 / 2,850 | 286 / 320 | 2 VInts |

The queued build took and uploaded 3,414 packets each, with no queue entry pending at the end. The settled VRAM audit matched 2,296 visible cells and 38,336 pattern pixels. The 68000 recorded zero malformed tile batches. The raw ares trace counted 4,973 applied flips in the queued build, up from 4,848 in the scoped control. Both had zero 68000 span timeouts. The full playfield still returned 9–10 native ticks after MAME. A trace's `md_staged=1` field records a work-RAM receipt. `md_applied` records planes completed by a direct acknowledgment.

The office MiSTer agreed across five checksum-valid post-cut captures. All four fresh return and release packets applied to both planes, followed by one direct ordinary apply and three WRAM receipts. Display release finished 15 VInts after phase 4 began, compared with 21 for the scoped control on the same replay. The following 32 seconds of sampled gameplay showed the level background without the persistent red and black cut tiles. The rig returned to the `build-2897` launcher after capture.

A second cold boot of the same diagnostic ROM applied all five fresh return and release packets. This run released the display in 20 VInts and also showed three WRAM receipts after the first direct ordinary apply. Its five completed traces agreed and the sampled playfield stayed clear. The office MiSTer was restored after the run. Captures are in `build/transform-parity/wram/repeat01/`.

The 128-byte player record matched MAME at nine native ticks before, during and after the cut. The comparison selects the matching completed record around each reported ares counter, as a capture can straddle a game tick.

The build recipes and measurements are in `build/transform-parity/wram/`. The diagnostic ROM is `parity-flat-wram03`.

### Player builds

Both player ROMs use the queue. The 4 MiB Bare build keeps all 239,027 bytes of the compact music blob in the fixed slot and contains no launcher or SSF2 mapper routine. It passed all 11 frontend cases, both menu-entry controller profiles and all 20 MAME attract live-record checkpoints. Three picture comparisons had different phases and were skipped. Both controller profiles restored tile zero after returning from the second options visit and reported zero malformed records. The round-one ares recording contains active YM2612, PSG and PWM.

The 5.5 MiB Launcher build keeps an 832-word plane A queue. Moving the bank-check and row-clear helpers into the primary SDRAM code area let both SH-2 areas fit their existing limits. The earlier playable Launcher test used a 1,024-word queue. Its 68000 BSS reached 0xFF4ABC, so the cabinet's smoke and sound service declined to run. The smaller queue ends at 0xFF493C, below the cabinet program's 0xFF4980 start. The link now rejects that overlap for a Launcher with the queue enabled. A 256-byte padding test verified the rejection.

The final Launcher matched the reference payload checksum and restored the game bank after a normal Start. All three recorded ares audio streams matched the reference cabinet levels within one percent over seconds 6–9, and all three were active in credited gameplay. The office MiSTer showed the restored cabinet smoke layer. The Bare ROM also booted on MiSTer and showed both attract-stage backgrounds. The rig returned to the `build-2897` launcher.

The local preview bundle contains `Altered Beast - Launcher.32x` and `Altered Beast - Bare.32x`. It is in `build/transform-parity/wram/player-bundle/` with the exact SHA-256 sums. The initial tests used `parity-launcher-wram-play02` and `parity-bare-wram-play`. The revised bundle names appear below.

### Empty return handoff

The `parity/altbeast-cut-empty-span` branch skips the 68000 handoff if phase 4 has an eligible flip and neither framebuffer packet has a marker. The extra code did not fit with the timing footer, so both arms of the matched ares comparison ran without it. The experiment displayed the field one native tick sooner, 8–9 ticks after MAME. Both arms presented 317 of 320 post-cut intervals, with no wrong cells or pattern pixels at the settled audit. Each arm applied 5,020 flips over the full replay. The shared SH-2 diagnostic also counts text palette changes, so its increase from six to eight does not measure flip timeouts. The preview uses the queue alone. The one-tick change remains on that branch pending a matched MiSTer timing capture.

### Stability and reproducibility

The initial queued Bare ROM ran 65,001 ares frames. It ended at 64,989 VInts and 64,991 game ticks, with zero 68000 span timeouts and zero malformed tile records. The renderer acknowledged 56,645 flips out of 56,646 requests at the sample boundary. The 68000 took 42,264 work-RAM packets and uploaded 42,263, with one packet ready for the next VBlank.

Both source rebuilds matched the initial queued ROM payloads byte-for-byte. Each differed in 12 build-stamp bytes. The recomputed SHA-256 sums and ZIP integrity check matched the staged files.

### Attract logo and revised bundle

In the 60-frame samples from the initial queued Bare ROM, two frames of the first demo and five of the second mixed red and white logo pixels. The scoped control had two split frames in the first demo and none in the second. MAME showed no split logo across 171 frames of the second demo. The port was recolouring the front bank's logo pen during active scanout.

Waiting for VBlank on every text palette change removed the split frames. It also reduced the second demo to 47 visible changes in 59 intervals and caused two high-score attract checkpoint differences. That trial is on `parity/altbeast-attract-palette-blank` at `d6ecbc2a`.

The accepted implementation queues only the logo's red-to-white or white-to-red pen change during either demo. The slave applies it during VBlank when it owns the VDP. The 32X can continue rendering while the color is pending. The revised Bare showed zero split frames across both 60-frame samples. It presented 50 of 59 and 56 of 59 intervals, compared with 48 of 59 and 56 of 59 in the scoped control. All 11 frontend cases and all 20 MAME attract live-record checks passed again.

The revised forced transformation replay, `parity-flat-logo05`, matched 2,296 visible name-table cells and 38,336 pattern pixels at the settled checkpoint. Both the revised ROM and the queue-only control showed the full playfield 9–10 native ticks after MAME. The revised ROM applied flips in 311 of the 320 post-cut intervals in ares with the timing footer disabled.

The revised bundle contains the exact `parity-bare-atomic02` and `parity-launcher-atomic02` ROMs. The Launcher payload checksum, game-bank restore, cabinet audio reference and credited gameplay audio passed again. Both rebuilt from committed source with identical payloads outside their build stamps. The local files and SHA-256 sums are in `build/transform-parity/wram/player-bundle/`.

The final uninstrumented pair used identical level-one inputs and forced form settings. `parity-flat-logo05` presented 2,474 of 2,850 pre-cut intervals, compared with 2,434 for `parity-flat-scoped05`. Both presented 311 of 320 post-cut intervals and had zero 68000 span timeouts. The full playfield appeared at the same native counter range in both.

The exact revised Bare ROM ran 65,001 ares frames and reached 64,989 VInts and 64,991 game ticks. All 42,078 work-RAM receipts completed their uploads. The final queue was empty, with zero malformed tile records and zero 68000 span timeouts. The YM2612, PSG and PWM playback streams were active in its round-one recording. The two revised ROMs each matched their committed-source rebuild outside 11 build-stamp bytes.

Both revised images booted on the office MiSTer. The Bare image showed the game backgrounds and the Launcher image showed the cabinet smoke. The rig was restored to `build-2897` after the last run. The earlier six-minute Bare attract sample produced nine distinct captures, and both forced-cut diagnostic runs kept the returned playfield clear in all follow-up captures.
