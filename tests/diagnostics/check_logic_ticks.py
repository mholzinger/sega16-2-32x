#!/usr/bin/env python3
"""Check completed attract ticks against the US demo A and B object dumps.

Run ares-headless with --frames 2250 --watch-sdram 0x0602cc00:0x06030bff:0:2250
--watch-sdram-out writes.csv --dump sdram:0x2cc00:0x4000:final.bin
on each ROM, then pass both CSV/dump pairs to this script. The comparison
supplements check_demo.py. It does not gate pictures, frozen scenes or JP.
"""
import argparse
import csv
from pathlib import Path
import runpy

GATE = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'demo-b/check_demo.py'))
WRAM = 0x06000000 + GATE['WRAM_SDRAM_OFF']


def completed(writes, dump):
    """Replay both byte lanes. Frame-end dumps can contain half a game tick."""
    ram = bytearray(0x4000)
    ticks = []
    with writes.open(newline='') as stream:
        for row in csv.DictReader(stream):
            offset = int(row['address'], 16) - WRAM
            value = int(row['data'], 16)
            mask = int(row['mask'])
            if not 0 <= offset < len(ram) - 1:
                raise ValueError(f'Unexpected address {row["address"]}')
            if mask & 2:
                ram[offset] = value >> 8
            if mask & 1:
                ram[offset + 1] = value & 255
            if offset == GATE['TE_LATCH'] and mask & 2 and value >> 8 == 0:
                ticks.append((int(row['frame']), GATE['tick_of'](ram),
                              GATE['game_frame'](ram), bytes(ram)))
    if ram != dump.read_bytes() or not ticks:
        raise ValueError(f'Incomplete write capture for {writes}')
    return ticks


def objects(ram):
    result = []
    for slot in GATE['live'](ram):
        start = slot * 128
        sprite = GATE['SPR'] + ram[start + 8] * 16
        result.append((slot, ram[start:start+128], ram[sprite:sprite+16]))
    return result


def ordered(ram):
    """The IRQ consumes the first 12 bytes of each selected 16-byte record."""
    base = GATE['SPR']
    return [ram[base+16*i:base+16*i+12] for i in ram[0x2c80:0x2d80] if i < 128]


def arcade_check(ticks, name):
    results = {}
    for (scene, tick), samples in GATE['arcade_frames']().items():
        if scene not in ('A', 'B') or len(samples) != 1:
            continue
        frame, _, expected = samples[0]
        if not GATE['live'](expected):
            continue
        # Repeated tick numbers occur in the other demo. Restrict the
        # match to this scene's neighborhood and reject ambiguous samples.
        matches = [ram for f, t, _, ram in ticks if t == tick and abs(frame-f) < 36]
        results[scene, tick] = len(matches) == 1 and objects(matches[0]) == objects(expected)
    for scene in ('A', 'B'):
        checks = [v for (s, _), v in results.items() if s == scene]
        print(f'{name} demo {scene}: {sum(checks)}/{len(checks)} MAME object and sprite matches')
        if not checks:
            raise ValueError(f'No arcade samples for {scene}')
    return {k for k, passed in results.items() if not passed}


def timeline(ticks):
    return {(t, g): ram for frame, t, g, ram in ticks if 450 <= frame < 2111}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('baseline_csv', 'baseline_dump', 'candidate_csv', 'candidate_dump'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    base = completed(args.baseline_csv, args.baseline_dump)
    candidate = completed(args.candidate_csv, args.candidate_dump)
    old = arcade_check(base, 'Baseline')
    new = arcade_check(candidate, 'Candidate')
    a, b = timeline(base), timeline(candidate)
    common = a.keys() & b.keys()
    print(f'{len(common)} shared tick/frame keys ({len(a)} baseline, {len(b)} candidate)')
    for label, extract in [('objects', objects), ('priority order', ordered),
                           ('score and entry RAM', lambda ram: ram[0x3c00:0x3c90])]:
        bad = sorted(k for k in common if extract(a[k]) != extract(b[k]))
        print(f'{label}: {len(bad)} differences')
        if bad:
            raise SystemExit(f'First difference at {bad[0]}')
    if not common or new:
        raise SystemExit(f'No overlap or MAME mismatch. New failures: {sorted(new-old)}')


if __name__ == '__main__':
    main()
