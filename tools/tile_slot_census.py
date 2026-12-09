#!/usr/bin/env python3
"""Compare legal Genesis VRAM tile-slot layouts on live R60 captures.

This is deliberately a cache-allocation census, not an emulator.  Each capture
contributes the visible foreground/background identities in renderer order.  We
replay the two candidate sets, recent-key cache and last-resort free-slot claim,
then price the dirty slots with the shipping 16-pattern DMA batching rule.

The report includes aggressive primary-set replacements for rejection and
conservative empty-slot hints for implementation.  Every layout retains the
exact resident key and correctness fallback.  That makes the model suitable
for rejecting a layout before adding it behind a C feature flag.
"""
import argparse
import json
import struct
from collections import Counter
from pathlib import Path

from tile_generation_map import physical_code, tile_at


SLOTS = 1024
SOLID0 = SLOTS - 8
WAYS = 8
SETS = 128
BLANK = 0
EMPTY = 0xFFFFFFFF
RUN_MAX = 16


def md_set(code, map_id, background):
    return (code ^ (code >> 7) ^ (map_id << 1) ^
            (0x2B if background else 0)) & (SETS - 1)


def md_set2(code, map_id, background):
    return ((((code * 2654435761) & 0xFFFFFFFF) >> 16) ^
            (map_id * 7) ^ (0x55 if background else 0)) & (SETS - 1)


def block_set(code, map_id, background, shift):
    """Stable code group; unlike a TGM pattern id it survives recolour."""
    return ((code >> shift) ^ (map_id << 1) ^
            (0x2B if background else 0)) & (SETS - 1)


def visible_identities(prefix):
    prefix = Path(prefix)
    tilemap_raw = Path(f"{prefix}_tilemap.bin").read_bytes()
    text_raw = Path(f"{prefix}_text.bin").read_bytes()
    wram = Path(f"{prefix}_wram.bin").read_bytes()
    mapid = Path(f"{prefix}_mapid.bin").read_bytes()
    sline = Path(f"{prefix}_sline.bin").read_bytes()
    pages = len(tilemap_raw) // 4096
    if not pages or len(tilemap_raw) % 4096 or len(text_raw) != 4096:
        raise ValueError(f"{prefix}: malformed tile/text capture")
    if len(wram) != 16384 or len(mapid) != 128 or len(sline) != 128:
        raise ValueError(f"{prefix}: malformed live renderer capture")
    tilemap = struct.unpack(f">{pages * 2048}H", tilemap_raw)
    text = struct.unpack(">2048H", text_raw)
    bank = wram[0x3095] & 7
    refs = []
    for plane in range(2):
        page_word = text[0x740 + plane]
        xs = (192 - text[0x74C + plane]) & 1023
        ys = text[0x748 + plane] & 511
        background = int(bool(plane))
        for row in range(ys // 8, (ys + 223) // 8 + 1):
            for col in range(xs // 8, (xs + 319) // 8 + 1):
                word = tile_at(tilemap, page_word, col, row, pages)
                if not word:
                    continue
                code = physical_code(word, bank)
                color_set = (word >> 6) & 127
                if not sline[color_set]:
                    continue
                canonical = mapid[color_set] & 127
                key = (canonical << 16) | (background << 15) | code
                refs.append((key, code, color_set, canonical, background))
    return refs


def dma_runs(slots):
    slots = sorted(set(slots))
    runs = []
    at = 0
    while at < len(slots):
        count = 1
        while (count < RUN_MAX and at + count < len(slots) and
               slots[at + count] == slots[at] + count):
            count += 1
        runs.append(count)
        at += count
    return runs


def replay(refs, layout):
    tags = [EMPTY] * SLOTS
    tags[BLANK] = 0xFFFFFFFE
    for slot in range(SOLID0, SLOTS):
        tags[slot] = 0xFFFFFFFE
    recent_key = [None] * 256
    recent_slot = [0] * 256
    claimed = []
    stats = Counter()
    for key, code, color_set, map_id, background in refs:
        # The tag and set hashes use the canonical map id.  The small recent
        # cache deliberately uses the live color-set number, matching
        # r60_claim rather than conflating two color-set aliases here.
        ci = (code ^ (color_set << 3) ^ (background << 7)) & 255
        if recent_key[ci] == key and tags[recent_slot[ci]] == key:
            stats["recent_hits"] += 1
            continue
        hint_layout = layout.startswith("hint")
        base_layout = (("block" + layout.removeprefix("hint"))
                       if hint_layout else layout.removesuffix("p"))
        shift = {"block2": 1, "block4": 2, "block8": 3}.get(base_layout, 0)
        primary = (md_set(code, map_id, background) if not shift or hint_layout
                   else block_set(code, map_id, background, shift))
        secondary = (md_set(code, map_id, background)
                     if layout.endswith("p") else md_set2(code, map_id, background))
        bases = (primary * WAYS, secondary * WAYS)
        preferred = code & ((1 << shift) - 1) if shift else 0
        hint = (block_set(code, map_id, background, shift) * WAYS + preferred
                if hint_layout else None)
        if hint is not None and hint and hint < SOLID0 and tags[hint] == key:
            stats["hint_hits"] += 1
            recent_key[ci], recent_slot[ci] = key, hint
            continue
        hit = free = None
        for which, base in enumerate(bases):
            for step in range(WAYS):
                way = ((preferred + step) & 7) if which == 0 else step
                slot = base + way
                if slot == BLANK or slot >= SOLID0:
                    continue
                if tags[slot] == key:
                    hit = slot
                    break
                if tags[slot] == EMPTY and free is None:
                    free = slot
            if hit is not None:
                break
        if hit is not None:
            stats["set_hits"] += 1
            recent_key[ci], recent_slot[ci] = key, hit
            continue
        if hint is not None and hint and hint < SOLID0 and tags[hint] == EMPTY:
            free = hint
            stats["preferred_claims"] += 1
        elif free is None:
            # This models r60_claim_any's correctness escape.  Prefer an empty
            # slot; a visible-only census never has a legal unpinned victim.
            free = next((slot for slot in range(1, SOLID0)
                         if tags[slot] == EMPTY), None)
            if free is None:
                stats["refusals"] += 1
                continue
            stats["claim_any"] += 1
        elif shift and not hint_layout and free == primary * WAYS + preferred:
            stats["preferred_claims"] += 1
        tags[free] = key
        recent_key[ci], recent_slot[ci] = key, free
        claimed.append(free)
        stats["claims"] += 1
    runs = dma_runs(claimed)
    stats.update(dmas=len(runs), multi_runs=sum(run > 1 for run in runs),
                 largest_run=max(runs, default=0), tiles=sum(runs))
    return dict(stats, run_histogram=dict(sorted(Counter(runs).items())))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefixes", nargs="*", type=Path)
    parser.add_argument("--manifest", type=Path,
                        help="use the sample prefixes recorded by a tile-generation manifest")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    prefixes = list(args.prefixes)
    if args.manifest:
        manifest = json.loads(args.manifest.read_text())
        prefixes.extend(Path(sample["prefix"]) for sample in manifest["samples"])
    if not prefixes:
        parser.error("give capture prefixes or --manifest")
    # A manifest and an explicit extension may overlap.  Preserve capture order
    # while counting each state once.
    prefixes = list(dict.fromkeys(prefixes))
    samples = []
    totals = {name: Counter() for name in
              ("shipping", "hint2", "hint4", "block2", "block2p",
               "block4", "block4p", "block8")}
    for prefix in prefixes:
        refs = visible_identities(prefix)
        row = {"prefix": str(prefix), "references": len(refs)}
        for name in totals:
            result = replay(refs, name)
            row[name] = result
            for key, value in result.items():
                if not isinstance(value, int):
                    continue
                if key == "largest_run":
                    totals[name][key] = max(totals[name][key], value)
                else:
                    totals[name][key] += value
        samples.append(row)
    report = {"scope": "visible live captures; cold slot allocation model",
              "samples": samples,
              "totals": {name: dict(value) for name, value in totals.items()}}
    old = totals["shipping"]["dmas"]
    report["dma_reduction_percent"] = {
        name: round(100 * (old - value["dmas"]) / old, 2) if old else 0
        for name, value in totals.items() if name != "shipping"
    }
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({"samples": len(samples), "totals": report["totals"],
                      "dma_reduction_percent": report["dma_reduction_percent"]}, indent=2))


if __name__ == "__main__":
    main()
