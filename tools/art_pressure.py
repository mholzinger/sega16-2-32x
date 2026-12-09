#!/usr/bin/env python3
"""Correlate renderer art work with presented frames in one ares route.

This is a measurement tool, not a candidate feature.  It samples existing
cumulative counters through ares' game-frame watcher, so the ROM is unchanged
and boot/simulation is paid once::

    python3 tools/art_pressure.py build/port/rom/tgmblockg01.32x \
        --frames 36000 --start 900 --out build/art-pressure/tgmblockg01

The report separates tile preparation, baked/raw sprite work and presentation.
"Held" means the 32X displayed no newly applied framebuffer during that host
frame; it does not by itself mean the game tick stalled.
"""
from __future__ import annotations

import argparse
import csv
import json
import os
import statistics
import subprocess
from pathlib import Path

import romsyms


ROOT = Path(__file__).resolve().parents[1]
ARES = Path(os.environ.get("ARES", os.path.expanduser("~/src/bin/ares-headless-sdram")))


COUNTERS = {
    "diag": (0x06028E40, 16),
    "diag2": (0x06028E80, 16),
}

SYMBOL_COUNTERS = {
    "tile_batch": ("r60_tb_stats", 8),
    "tile_generated": ("r60_tg_stats", 4),
    "tile_block": ("r60_block_stats", 3),
    "sprite_baked": ("r60_bk_stat", 8),
    "sprite_macro": ("r60_mc_live_stat", 8),
}

NAMES = {
    "tile_batch": ("tails", "tiles", "dmas", "multi", "largest_run",
                   "words_saved", "bad_slots", "zero_commands"),
    "tile_generated": ("hits", "identity_misses", "pen_map_misses", "bad_table"),
    "tile_block": ("preferred_hits", "preferred_claims", "occupied_hints"),
    "sprite_baked": ("records", "not_baked", "baked_declined", "rows",
                     "index_searches", "copy_ticks", "plot_ticks", "plot_pixels"),
    "sprite_macro": ("attempts", "admissions", "plans", "patterns", "records",
                     "post_plan_failures", "packet_stores", "keep_barriers"),
}

# struct r60_sp_cache is 72 bytes on SH-2.  Its six cumulative diagnostics begin
# at byte 48; bank_mask is a gauge, not a counter, so only the first five are
# differenced in the report.
SP_CACHE_BYTES = 72
SP_COUNTER_OFFSET = 48
SP_COUNTER_NAMES = ("lookups", "hits", "prepares", "declined", "words")


def u32_words(raw: str) -> list[int]:
    data = bytes.fromhex(raw)
    if len(data) % 4:
        raise ValueError("watch value is not a whole number of u32 words")
    return [int.from_bytes(data[i:i + 4], "big") for i in range(0, len(data), 4)]


def delta(now: int, before: int) -> int:
    return (now - before) & 0xFFFFFFFF


def mean(rows: list[dict], key: str) -> float:
    return statistics.fmean(row[key] for row in rows) if rows else 0.0


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("--frames", type=int, required=True)
    parser.add_argument("--start", type=int, default=0,
                        help="exclude earlier host frames from the summary")
    parser.add_argument("--every", type=int, default=1)
    parser.add_argument("--input", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--top", type=int, default=12)
    args = parser.parse_args()
    if args.frames <= 1 or args.every <= 0 or args.start < 0 or args.start >= args.frames:
        parser.error("need frames > 1, every > 0, and 0 <= start < frames")
    if not ARES.exists():
        parser.error(f"ares headless not found: {ARES}")
    rom = args.rom.resolve()
    if not rom.exists():
        parser.error(f"ROM not found: {rom}")
    args.out.mkdir(parents=True, exist_ok=True)

    watches: list[tuple[str, int, int]] = []
    for name, (address, words) in COUNTERS.items():
        watches.append((name, address, words * 4))
    available = {}
    for name, (symbol, words) in SYMBOL_COUNTERS.items():
        try:
            address = romsyms.sym(rom, symbol)
        except (KeyError, SystemExit):
            continue
        available[name] = address
        watches.append((name, address, words * 4))
    for name, symbol in (("sprite_prepare_large", "r60_sp_cache"),
                         ("sprite_prepare_small", "r60_sp_cache2")):
        try:
            address = romsyms.sym(rom, symbol)
        except (KeyError, SystemExit):
            continue
        available[name] = address
        watches.append((name, address, SP_CACHE_BYTES))

    raw_csv = args.out / "watch.csv"
    command = [str(ARES), "--frames", str(args.frames),
               "--gameframe", "sdram:0x2FC2A",
               "--gameframe-log", str(raw_csv),
               "--gameframe-watch-every", str(args.every)]
    if args.input:
        command += ["--input", str(args.input.resolve())]
    for _name, address, size in watches:
        command += ["--gameframe-watch",
                    f"sdram:0x{address - 0x06000000:X}:0x{size:X}"]
    log = args.out / "ares.log"
    with log.open("w") as handle:
        subprocess.run(command + [str(rom)], cwd=ROOT, stdout=handle,
                       stderr=subprocess.STDOUT, check=True)

    samples = []
    with raw_csv.open(newline="") as handle:
        rows = csv.reader(handle)
        header = next(rows)
        if len(header) != 2 + len(watches):
            raise ValueError(f"watch column count changed: {len(header)}")
        for values in rows:
            if not values[2]:
                continue
            groups = {name: u32_words(values[column])
                      for column, (name, _address, _size) in enumerate(watches, 2)}
            samples.append((int(values[0]), int(values[1]), groups))
    if len(samples) < 2:
        raise ValueError("route produced fewer than two counter samples")

    intervals: list[dict] = []
    for (pf, pg, prev), (frame, game, now) in zip(samples, samples[1:]):
        row = {"frame": frame, "gameframe": game, "host_span": frame - pf,
               "game_span": (game - pg) & 0xFFFF}
        for group in ("diag", "diag2"):
            for index, (a, b) in enumerate(zip(now[group], prev[group])):
                row[f"{group}_{index}"] = delta(a, b)
        for group, names in NAMES.items():
            if group not in now:
                continue
            for index, name in enumerate(names):
                if group == "tile_batch" and name == "largest_run":
                    row[f"{group}_{name}"] = now[group][index]
                else:
                    row[f"{group}_{name}"] = delta(now[group][index], prev[group][index])
        for group in ("sprite_prepare_large", "sprite_prepare_small"):
            if group not in now:
                continue
            current = now[group][SP_COUNTER_OFFSET // 4:SP_COUNTER_OFFSET // 4 + 5]
            earlier = prev[group][SP_COUNTER_OFFSET // 4:SP_COUNTER_OFFSET // 4 + 5]
            for name, a, b in zip(SP_COUNTER_NAMES, current, earlier):
                row[f"{group}_{name}"] = delta(a, b)
        # DIAG[1] counts requests; DIAG2[11] counts requests the slave observed
        # applied (r60_main.c's R60_FPEND closure).  A zero applied delta means
        # the prior picture was held for this sampled host interval.
        row["presented"] = int(row["diag2_11"] > 0)
        intervals.append(row)

    columns = list(intervals[0])
    with (args.out / "timeline.csv").open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=columns)
        writer.writeheader(); writer.writerows(intervals)

    scored = [row for row in intervals if row["frame"] >= args.start]
    shown = [row for row in scored if row["presented"]]
    held = [row for row in scored if not row["presented"]]
    metric_keys = [key for key in columns if key.startswith((
        "tile_batch_", "tile_generated_", "tile_block_", "sprite_baked_",
        "sprite_macro_", "sprite_prepare_")) and key != "tile_batch_largest_run"]

    lines = [
        f"# Art pressure: {rom.name}", "",
        f"Host frames scored: {args.start}..{args.frames - 1} every {args.every}",
        f"Intervals: {len(scored)}; presented: {len(shown)}; held: {len(held)}; "
        f"presentation share: {100.0 * len(shown) / len(scored):.2f}%", "",
        "## Work per sampled interval", "",
        "| counter | presented mean | held mean | held/presented | total |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for key in metric_keys:
        sm, hm = mean(shown, key), mean(held, key)
        ratio = hm / sm if sm else (float("inf") if hm else 0.0)
        ratio_text = "inf" if ratio == float("inf") else f"{ratio:.2f}"
        lines.append(f"| `{key}` | {sm:.3f} | {hm:.3f} | {ratio_text} | "
                     f"{sum(row[key] for row in scored)} |")

    rank_keys = [key for key in (
        "sprite_baked_copy_ticks", "sprite_baked_plot_ticks", "sprite_baked_rows",
        "sprite_baked_plot_pixels", "tile_batch_tiles", "tile_batch_dmas",
        "tile_generated_identity_misses", "tile_generated_pen_map_misses",
        "sprite_macro_packet_stores") if key in columns]
    lines += ["", "## Highest-pressure intervals", ""]
    for key in rank_keys:
        top = sorted(scored, key=lambda row: row[key], reverse=True)[:args.top]
        lines.append(f"### {key}")
        lines.append("")
        lines.append("`frame:gameframe value presented`  " + "  ".join(
            f"{row['frame']}:{row['gameframe']:04x} {row[key]} {row['presented']}"
            for row in top if row[key]))
        lines.append("")

    report = args.out / "REPORT.md"
    report.write_text("\n".join(lines) + "\n")
    manifest = dict(rom=str(rom), frames=args.frames, start=args.start, every=args.every,
                    input=str(args.input.resolve()) if args.input else None,
                    ares=str(ARES), watches=[dict(name=n, address=f"0x{a:08x}", bytes=s)
                                           for n, a, s in watches],
                    samples=len(samples), intervals=len(intervals))
    (args.out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(report)


if __name__ == "__main__":
    main()
