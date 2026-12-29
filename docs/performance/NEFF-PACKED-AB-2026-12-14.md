# Packed compositor A/B during Neff's materialization

The experiment used the existing packed SH-2 decoder with a fresh MC1 from
the fixed Neff tape. The 194,408-byte pack contains 43 patterns, including 31
first seen during materialization. It fits the 195,088-byte art gap in the
4 MiB Bare working set. The shared test layout moved five functions out of
the SDRAM hot-code region to fit the live compositor's scratch space.
The build verified all 802 dispatch rows and the remaining 24 hot functions.

Both ROMs use source `b58eab28`, the same pack and layout, and the same
diagnostic tape, forced form, god mode, and scroll-lock release. Their one
differing byte at ROM offset `0x1d6c1f` initializes the live compositor enable.
The control retains scalar drawing. These probes are for replay testing.

## Bus-model result

ares `53d5ad2dd` ran 8,800 frames per arm with
`bus=3.5,fb=3.85,queue=1,epoch=4000,cost=0.78`.

| Neff phase | Native ticks paired | VBlank intervals with a flip, scalar → packed | Longest run without a flip |
| --- | ---: | ---: | ---: |
| Entrance | 243 | 184 → 189 | 3 → 3 |
| Materialization | 126 | 34 → 48 | 4 → 3 |
| Death smoke | 124 | 37 → 36 | 4 → 4 |
| Death follow-up | 120 | 84 → 81 | 3 → 3 |

The packed compositor completed 42 plans during materialization, with zero
post-plan failures. The median interval from sprite snapshot acceptance to
render-ready fell from 780 to 536 scanlines across passes that completed in
the phase. The old host-frame grouping also sees the win, from 34 to 47.
The two methods group flip events at different boundaries.

Both arms presented 11 of the same materialization snapshots in the image
capture window. Each pair matched every RGB pixel when aligned by the
snapshot's native tick. The exact captured-pattern fixture validated
admission and store counts for all 43 selected patterns under AddressSanitizer
and UndefinedBehaviorSanitizer.

Local assets, reproducer scripts, and logs are in
`build/neff-packed-ab-20261214/`. `METHOD.txt` records inputs and layout
decisions. The priced deadline census is in `priced/summary.txt` and the
paired images are indexed in `priced/matched-render-pixels.csv`.

## Stock-timing replay

The stock SH-2 timing run paired every native tick and sprite list across
the four windows. Materialization rose from 43 to 57 VBlank intervals with
a flip, and the longest run without a flip fell from three to two.
Entrance rose from 193 to 204. Death smoke held at 45. Death follow-up
fell from 90 to 82 in the VBlank grouping, while the old host-frame
grouping counted 90 in both arms.

All 25 jointly presented materialization snapshots in the stock capture
matched pixel for pixel at their rendered native ticks. One stock entrance
image at the same rendered tick differed on the single composite scanline
at y=237. The set of capture frames and matches is retained with the logs.
Both stock runs also logged the same startup illegal-slot warning.

The materialization improvement reproduced across both timing modes. The
bus-modeled death window and follow-up lost presentations, and the stock
follow-up differed under one grouping. The experiment stays off the
release line. No hardware cadence or whole-game parity was tested.
