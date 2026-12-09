#!/usr/bin/env python3
"""Capture the live port state needed by ``tile_generation_map.py``.

Every address that can move comes from the ROM's verified symbol map.  The two
fixed plane-shadow addresses come from ``sh_src/sdram_map.h`` and are checked
before use.  Each frame is a cold ares run; outputs use the event-prefix names
accepted by the mapper plus live pen-map ownership files.
"""
import argparse
import csv
import hashlib
import json
import os
import re
import subprocess
from pathlib import Path

import romsyms


ROOT = Path(__file__).resolve().parents[1]
ARES = Path(os.environ.get(
    "ARES", os.path.expanduser("~/src/ares-debug/build_macos/headless-ui/Release/ares-headless")))


def fixed_sdram(name):
    source = (ROOT / "sh_src/sdram_map.h").read_text()
    match = re.search(rf"^#define\s+{name}\s+(0x[0-9A-Fa-f]+)u?\b", source, re.M)
    if not match:
        raise ValueError(f"{name} missing from sh_src/sdram_map.h")
    address = int(match.group(1), 16)
    if not 0x26000000 <= address < 0x26040000:
        raise ValueError(f"{name} is not an SDRAM alias")
    return (address & 0x0fffffff) - 0x06000000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--frames",
                        help="comma-separated ares host frames")
    modes.add_argument("--route-frames", type=int,
                       help="single ares run length, sampled with --every")
    parser.add_argument("--every", type=int, default=500,
                        help="host-frame interval for --route-frames (default 500)")
    parser.add_argument("--select-frames",
                        help="comma-separated periodic route samples to retain")
    parser.add_argument("--keep-watch-log", action="store_true",
                        help="retain the large intermediate route CSV")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--input", type=Path)
    args = parser.parse_args()
    frames = ([int(value, 0) for value in args.frames.split(",")]
              if args.frames else None)
    if frames is not None and (not frames or any(frame <= 0 for frame in frames)):
        parser.error("--frames must contain positive integers")
    if args.route_frames is not None and (args.route_frames <= 0 or args.every <= 0):
        parser.error("--route-frames and --every must be positive")
    selected = ({int(value, 0) for value in args.select_frames.split(",")}
                if args.select_frames else None)
    if selected is not None:
        if args.route_frames is None:
            parser.error("--select-frames requires --route-frames")
        if any(frame <= 0 or frame > args.route_frames or frame % args.every
               for frame in selected):
            parser.error("selected frames must be positive --every multiples within the route")
    if not ARES.exists():
        parser.error(f"ares headless not found: {ARES}")

    rom = args.rom.resolve()
    rom_sha256 = hashlib.sha256(rom.read_bytes()).hexdigest()
    symbols = {name: romsyms.sym(rom, name) for name in
               ("r60_smap", "r60_mapid", "r60_set_line", "WRAM_BASE")}
    regions = (
        ("tilemap", fixed_sdram("SDRAM_TILEMAP_U"), 13 * 4096),
        ("text", fixed_sdram("SDRAM_TEXT_U"), 4096),
        ("wram", symbols["WRAM_BASE"] - 0x06000000, 16384),
        ("smap", symbols["r60_smap"] - 0x06000000, 1024),
        ("mapid", symbols["r60_mapid"] - 0x06000000, 128),
        ("sline", symbols["r60_set_line"] - 0x06000000, 128),
    )
    args.out.mkdir(parents=True, exist_ok=True)

    def write_capture(frame, values, mode):
        prefix = args.out / f"f{frame}"
        outputs = {}
        for (suffix, _offset, size), data in zip(regions, values):
            if len(data) != size:
                raise ValueError(f"{prefix}_{suffix}.bin: expected {size} bytes, got {len(data)}")
            path = Path(f"{prefix}_{suffix}.bin")
            path.write_bytes(data)
            outputs[suffix] = dict(path=str(path), bytes=size,
                                   sha256=hashlib.sha256(data).hexdigest())
        Path(f"{prefix}_capture.json").write_text(json.dumps(dict(
            rom=str(rom), rom_sha256=rom_sha256,
            frame=frame, capture_mode=mode,
            input=str(args.input.resolve()) if args.input else None,
            symbols={name: f"0x{address:08x}" for name, address in symbols.items()},
            outputs=outputs), indent=2) + "\n")
        print(prefix)

    if frames is not None:
        for frame in frames:
            prefix = args.out / f"f{frame}"
            command = [str(ARES), "--frames", str(frame)]
            if args.input:
                command += ["--input", str(args.input.resolve())]
            for suffix, offset, size in regions:
                command += ["--dump", f"sdram:0x{offset:X}:0x{size:X}:{prefix}_{suffix}.bin"]
            subprocess.run(command + [str(rom)], stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, check=True)
            values = [Path(f"{prefix}_{suffix}.bin").read_bytes()
                      for suffix, _offset, _size in regions]
            write_capture(frame, values, "cold-final")
        return

    # A route capture pays boot and simulation once. ares emits watched bytes
    # at the start of sampled frames, so run one extra frame to include the
    # requested endpoint. Regions larger than the watcher's 16K limit are
    # split and reassembled before writing the same files as cold mode.
    watches = []
    for region_id, (_suffix, offset, size) in enumerate(regions):
        at = 0
        while at < size:
            count = min(0x4000, size - at)
            watches.append((region_id, at, count,
                            f"sdram:0x{offset + at:X}:{count}"))
            at += count
    log = args.out / "route-watch.csv"
    command = [str(ARES), "--frames", str(args.route_frames + 1),
               "--gameframe", "wram:0xFFF02A", "--gameframe-log", str(log),
               "--gameframe-watch-every", str(args.every)]
    if args.input:
        command += ["--input", str(args.input.resolve())]
    for _region_id, _at, _count, spec in watches:
        command += ["--gameframe-watch", spec]
    subprocess.run(command + [str(rom)], stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, check=True)
    with log.open(newline="") as handle:
        rows = csv.reader(handle)
        header = next(rows)
        if len(header) != 2 + len(watches):
            raise ValueError(f"{log}: watcher column count changed")
        for row in rows:
            frame = int(row[0])
            if frame == 0 or frame > args.route_frames or frame % args.every:
                continue
            if selected is not None and frame not in selected:
                continue
            chunks = [bytearray(size) for _suffix, _offset, size in regions]
            for column, (region_id, at, count, _spec) in enumerate(watches, 2):
                data = bytes.fromhex(row[column])
                if len(data) != count:
                    raise ValueError(f"{log}: frame {frame} watch {column} is short")
                chunks[region_id][at:at + count] = data
            write_capture(frame, chunks, f"single-route-every-{args.every}")
    if not args.keep_watch_log:
        log.unlink()


if __name__ == "__main__":
    main()
