#!/usr/bin/env python3
"""Generate a measured cart layout for preconverted Mega Drive tile patterns.

The preferred inputs are live port captures made by
``capture_tile_generation.py``.  For each System16 plane cell the tool resolves
the physical source tile, applies the renderer's current eight-pen map and
foreground/background zero rule, and interns the resulting 32-byte VDP pattern.
It also interns aligned 32x32 world macros as sixteen references to those
canonical patterns; macro pixels are never copied.

This is a build-time placement model, not a runtime-speed claim.  Event dumps are
samples, not a proof of whole-game coverage.  The emitted pool and manifest are
safe inputs for a later descriptor experiment because every mapping is replayed
and checked before it is written.
"""
import argparse
import hashlib
import json
import re
import struct
from collections import Counter, defaultdict
from pathlib import Path


def c_array(path, name, row_words):
    source = path.read_text()
    match = re.search(rf"\b{name}\s*\[[^;=]*=\s*\{{(.*?)\n\}};", source, re.S)
    if not match:
        raise ValueError(f"{name} not found in {path}")
    rows = []
    for body in re.findall(r"\{([^{}]*)\}", match.group(1)):
        values = [int(value, 0) for value in
                  re.findall(r"0x[0-9a-fA-F]+|\d+", body)]
        if len(values) == row_words:
            rows.append(values)
    if not rows:
        raise ValueError(f"{name} has no {row_words}-entry rows in {path}")
    return rows


def tile_at(tilemap, pages, col, row, valid_pages):
    col &= 127
    row &= 63
    quadrant = (col >> 6) | ((row >> 5) << 1)
    page = (pages >> (quadrant * 4)) & 15
    if page >= valid_pages:
        return 0
    return tilemap[page * 2048 + (row & 31) * 64 + (col & 63)]


def physical_code(word, bank):
    code = word & 8191
    if code & 4096:
        code = (code & 4095) + bank * 4096
    return code & 16383


def vdp_pattern(source, pen_map, background):
    pixels = []
    for pixel in source:
        pixel &= 7
        pixels.append(pen_map[pixel] if pixel or background else 0)
    return bytes((pixels[i] << 4) | pixels[i + 1]
                 for i in range(0, 64, 2))


def pack_pen_map(pen_map):
    """Pack the renderer's eight byte-valued pens into one stable 32-bit key."""
    if len(pen_map) != 8 or any(pen > 15 for pen in pen_map):
        raise ValueError(f"invalid eight-pen map: {pen_map!r}")
    word = 0
    for pen in pen_map:
        word = (word << 4) | pen
    return word


def snapshot(prefix, art, maps, args, patterns, aliases, frequency,
             lookups, macro_frequency, adjacency):
    paths = {name: Path(f"{prefix}_{name}.bin")
             for name in ("tilemap", "text", "wram")}
    if args.map_source == "live":
        paths.update({name: Path(f"{prefix}_{name}.bin")
                      for name in ("smap", "mapid", "sline")})
    raw = {name: path.read_bytes() for name, path in paths.items()}
    if len(raw["tilemap"]) < args.valid_pages * 4096 or len(raw["tilemap"]) % 4096:
        raise ValueError(f"{paths['tilemap']}: expected at least {args.valid_pages} whole tile pages")
    if len(raw["text"]) != 4096 or len(raw["wram"]) != 16384:
        raise ValueError(f"{prefix}: expected 4K text and 16K WRAM snapshots")
    tilemap = struct.unpack(f">{args.valid_pages * 2048}H",
                            raw["tilemap"][:args.valid_pages * 4096])
    text = struct.unpack(">2048H", raw["text"])
    wram = raw["wram"]
    bank = wram[args.bank_offset] & 7
    round_id = wram[args.round_offset]
    if args.map_source == "static" and round_id >= len(maps):
        raise ValueError(f"{prefix}: round/table {round_id} outside {len(maps)} maps")
    if args.map_source == "live":
        if (len(raw["smap"]) != 1024 or len(raw["mapid"]) != 128 or
                len(raw["sline"]) != 128):
            raise ValueError(f"{prefix}: expected 1K smap and 128-byte mapid/sline captures")
        smap, mapid, sline = raw["smap"], raw["mapid"], raw["sline"]

    sample_ids = set()
    nonblank = 0
    plane_reports = []
    for plane in range(2):
        pages = text[0x740 + plane]
        xs = (192 - text[0x74c + plane]) & 1023
        ys = text[0x748 + plane] & 511
        c0, c1 = xs // 8, (xs + 319) // 8
        r0, r1 = ys // 8, (ys + 223) // 8
        background = bool(plane)

        def intern(word):
            nonlocal nonblank
            if not word:
                return -1
            code = physical_code(word, bank)
            color_set = (word >> 6) & 127
            if args.map_source == "live":
                if not sline[color_set]:
                    return -1
                map_id = mapid[color_set]
                pen_map = smap[map_id * 8:map_id * 8 + 8]
            else:
                pen_map = bytes(maps[round_id][color_set * 8:color_set * 8 + 8])
            if not any(pen_map):
                return -1
            map_word = pack_pen_map(pen_map)
            pattern = vdp_pattern(art[code * 64:(code + 1) * 64],
                                  pen_map, background)
            pattern_id = patterns.setdefault(pattern, len(patterns))
            aliases[pattern_id].add((code, pen_map.hex(), int(background)))
            frequency[pattern_id] += 1
            if args.map_source == "live":
                lookups[(map_word, code, int(background), pattern_id)] += 1
            else:
                lookups[(round_id, color_set, code, int(background), pattern_id)] += 1
            sample_ids.add(pattern_id)
            nonblank += 1
            return pattern_id

        grids = []
        if args.coverage == "visible":
            grid = {(col, row): intern(tile_at(tilemap, pages, col, row,
                                               args.valid_pages))
                    for row in range(r0, r1 + 1) for col in range(c0, c1 + 1)}
            grids.append((grid, c0, c1, r0, r1))
        else:
            selected = ({(pages >> (quadrant * 4)) & 15 for quadrant in range(4)}
                        if args.coverage == "selected-pages"
                        else set(range(args.valid_pages)))
            for page in sorted(page for page in selected if page < args.valid_pages):
                grid = {(col, row): intern(tilemap[page * 2048 + row * 64 + col])
                        for row in range(32) for col in range(64)}
                grids.append((grid, 0, 63, 0, 31))

        macros = 0
        unique_macros = set()
        for grid, gc0, gc1, gr0, gr1 in grids:
            for block_row in range(gr0 // 4, gr1 // 4 + 1):
                for block_col in range(gc0 // 4, gc1 // 4 + 1):
                    macro = tuple(grid.get((block_col * 4 + x, block_row * 4 + y), -1)
                                  for y in range(4) for x in range(4))
                    if all(pattern_id < 0 for pattern_id in macro):
                        continue
                    macro_frequency[macro] += 1
                    unique_macros.add(macro)
                    macros += 1
                    for y in range(4):
                        for x in range(3):
                            left, right = macro[y * 4 + x:y * 4 + x + 2]
                            if left >= 0 and right >= 0 and left != right:
                                adjacency[tuple(sorted((left, right)))] += 1
                    for y in range(3):
                        for x in range(4):
                            top, bottom = macro[y * 4 + x], macro[(y + 1) * 4 + x]
                            if top >= 0 and bottom >= 0 and top != bottom:
                                adjacency[tuple(sorted((top, bottom)))] += 1
        plane_reports.append(dict(plane="AB"[plane], pages=f"{pages:04x}",
                                  scroll_x=xs, scroll_y=ys,
                                  visible_cells=(c1 - c0 + 1) * (r1 - r0 + 1),
                                  coverage=args.coverage,
                                  covered_cells=sum(len(grid) for grid, *_ in grids),
                                  nonblank_cells=sum(value >= 0 for grid, *_ in grids
                                                     for value in grid.values()),
                                  macros_32=macros, unique_macros_32=len(unique_macros)))

    return dict(prefix=str(prefix), map_source=args.map_source,
                round_table=round_id, tile_bank=bank,
                nonblank_references=nonblank, unique_patterns=len(sample_ids),
                planes=plane_reports,
                inputs={name: dict(path=str(paths[name]),
                                   sha256=hashlib.sha256(data).hexdigest())
                        for name, data in raw.items()})


def placement_order(pattern_count, frequency, adjacency):
    """Lay out a maximum-weight forest of paths through observed neighbours.

    A pattern has only two neighbours in a linear cart stream.  Taking edges by
    descending observed weight while rejecting degree-three vertices and cycles
    spends those two positions on the strongest whole-corpus relationships.  The
    former one-ended walk could consume a useful endpoint early and strand a
    heavier edge.  Disconnected paths are harmless: joining them cannot retain an
    additional observed edge after this maximal pass.
    """
    parent = list(range(pattern_count))
    degree = [0] * pattern_count
    links = [[] for _ in range(pattern_count)]

    def root(item):
        while parent[item] != item:
            parent[item] = parent[parent[item]]
            item = parent[item]
        return item

    edges = sorted(adjacency.items(),
                   key=lambda item: (-item[1],
                                     -frequency[item[0][0]] - frequency[item[0][1]],
                                     item[0]))
    for (left, right), _weight in edges:
        left_root, right_root = root(left), root(right)
        if left == right or degree[left] == 2 or degree[right] == 2 \
                or left_root == right_root:
            continue
        parent[left_root] = right_root
        degree[left] += 1
        degree[right] += 1
        links[left].append(right)
        links[right].append(left)

    seen = set()
    paths = []
    for start in range(pattern_count):
        if start in seen or degree[start] > 1:
            continue
        path, previous, current = [], -1, start
        while current >= 0 and current not in seen:
            seen.add(current)
            path.append(current)
            following = [item for item in links[current] if item != previous]
            previous, current = current, following[0] if following else -1
        paths.append(path)

    # Cycles are rejected above.  Retain a defensive deterministic fallback so a
    # malformed caller can never silently omit a pattern from the emitted pool.
    paths.extend([item] for item in range(pattern_count) if item not in seen)
    paths.sort(key=lambda path: (-sum(frequency[item] for item in path), path[0]))
    order = []
    for path in paths:
        if len(path) > 1 and frequency[path[-1]] > frequency[path[0]]:
            path.reverse()
        order.extend(path)
    return order


def tgm1_lookup(lookups, position, pattern_count):
    """Encode and independently replay the constant-time sparse lookup."""
    group_values = defaultdict(dict)
    for (round_id, color_set, code, background, pattern_id), _count in lookups.items():
        group = (round_id, background, color_set, code >> 6)
        low = code & 63
        mapped = position[pattern_id]
        if low in group_values[group] and group_values[group][low] != mapped:
            raise AssertionError(f"conflicting pattern for lookup group {group} code {low}")
        group_values[group][low] = mapped
    groups = sorted(group_values)
    table_count = 1 + max((group[0] for group in groups), default=-1)
    index = [0xffff] * (table_count * 2 * 128)
    bases = []
    entries = []
    for block_id, (round_id, background, color_set, code_block) in enumerate(groups):
        at = (round_id * 2 + background) * 128 + color_set
        if index[at] != 0xffff:
            raise AssertionError("more than one physical code block for a table/set/plane")
        index[at] = block_id
        bases.append(code_block)
        entries.extend(group_values[groups[block_id]].get(low, 0xffff)
                       for low in range(64))
    header_bytes = 24
    index_offset = header_bytes
    bases_offset = index_offset + 2 * len(index)
    entries_offset = bases_offset + 2 * len(bases)
    blob = struct.pack(">4sHHHHIII", b"TGM1", table_count, len(groups),
                       pattern_count, 0, index_offset, bases_offset,
                       entries_offset)
    blob += struct.pack(f">{len(index)}H", *index)
    blob += struct.pack(f">{len(bases)}H", *bases)
    blob += struct.pack(f">{len(entries)}H", *entries)
    for round_id, color_set, code, background, pattern_id in lookups:
        at = (round_id * 2 + background) * 128 + color_set
        block_id = index[at]
        if (block_id == 0xffff or bases[block_id] != code >> 6 or
                entries[block_id * 64 + (code & 63)] != position[pattern_id]):
            raise AssertionError("TGM1 lookup replay failed")
    return blob, dict(tables=table_count, groups=len(groups),
                      index_offset=index_offset, bases_offset=bases_offset,
                      entries_offset=entries_offset)


def tgm2_lookup(lookups, position, pattern_count):
    """Encode and independently replay an exact live-map direct lookup."""
    values = {}
    for (map_word, code, background, pattern_id), _count in lookups.items():
        mapped = position[pattern_id]
        key = (map_word, background, code)
        if key in values and values[key] != mapped:
            raise AssertionError(f"conflicting pattern for live lookup {key}")
        values[key] = mapped
    maps = sorted({key[0] for key in values})
    map_index = {map_word: index for index, map_word in enumerate(maps)}
    groups = defaultdict(dict)
    for (map_word, background, code), pattern_id in values.items():
        group = (map_index[map_word], background, code >> 6)
        low = code & 63
        if low in groups[group] and groups[group][low] != pattern_id:
            raise AssertionError(f"conflicting pattern in live block {group}/{low}")
        groups[group][low] = pattern_id
    ordered_groups = sorted(groups)
    block_id = {group: index for index, group in enumerate(ordered_groups)}
    index = [0xffff] * (len(maps) * 2 * 256)
    entries = []
    for group in ordered_groups:
        map_id, background, code_block = group
        index[(map_id * 2 + background) * 256 + code_block] = block_id[group]
        entries.extend(groups[group].get(low, 0xffff) for low in range(64))
    header_bytes = 28
    maps_offset = header_bytes
    index_offset = maps_offset + len(maps) * 4
    entries_offset = index_offset + len(index) * 2
    blob = struct.pack(">4sHHHHIIII", b"TGM2", 1, len(maps),
                       len(ordered_groups), pattern_count, 0, maps_offset,
                       index_offset, entries_offset)
    blob += struct.pack(f">{len(maps)}I", *maps)
    blob += struct.pack(f">{len(index)}H", *index)
    blob += struct.pack(f">{len(entries)}H", *entries)

    def find(map_word, code_plane):
        try:
            map_id = map_index[map_word]
        except KeyError:
            return 0xffff
        background, code = (code_plane >> 14) & 1, code_plane & 0x3fff
        block = index[(map_id * 2 + background) * 256 + (code >> 6)]
        return 0xffff if block == 0xffff else entries[block * 64 + (code & 63)]
    for (map_word, code, background, pattern_id) in lookups:
        if find(map_word, code | (background << 14)) != position[pattern_id]:
            raise AssertionError("TGM2 lookup replay failed")
    return blob, dict(version=1, maps=len(maps), blocks=len(ordered_groups),
                      entries=len(values), maps_offset=maps_offset,
                      index_offset=index_offset, entries_offset=entries_offset,
                      missing=0xffff, find=find)


def verify_prefixes(prefixes, art, maps, args, generated):
    patterns = {}
    aliases = defaultdict(set)
    frequency = Counter()
    lookups = Counter()
    macros = Counter()
    adjacency = Counter()
    samples = [snapshot(prefix, art, maps, args, patterns, aliases, frequency,
                        lookups, macros, adjacency) for prefix in prefixes]

    def score(local_patterns, local_lookups):
        by_id = [None] * len(local_patterns)
        for pattern, pattern_id in local_patterns.items():
            by_id[pattern_id] = pattern
        counts = Counter()
        for key, count in local_lookups.items():
            identity, pattern_id = key[:-1], key[-1]
            expected = generated.get(identity)
            result = ("missing" if expected is None else
                      "wrong" if expected != by_id[pattern_id] else "hit")
            counts[f"{result}_identities"] += 1
            counts[f"{result}_references"] += count
        total = sum(counts[f"{result}_references"]
                    for result in ("hit", "missing", "wrong"))
        return dict(unique_identities=len(local_lookups), references=total,
                    hit_identities=counts["hit_identities"],
                    missing_identities=counts["missing_identities"],
                    wrong_identities=counts["wrong_identities"],
                    hit_references=counts["hit_references"],
                    missing_references=counts["missing_references"],
                    wrong_references=counts["wrong_references"],
                    reference_hit_percent=(round(100 * counts["hit_references"] / total, 2)
                                           if total else 100.0))

    for index, prefix in enumerate(prefixes):
        local_patterns = {}
        local_lookups = Counter()
        snapshot(prefix, art, maps, args, local_patterns, defaultdict(set),
                 Counter(), local_lookups, Counter(), Counter())
        samples[index]["verification"] = score(local_patterns, local_lookups)
    return dict(samples=samples, **score(patterns, lookups))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefixes", nargs="+", type=Path,
                        help="snapshot prefix before _tilemap.bin/_text.bin/_wram.bin")
    parser.add_argument("--tiles", type=Path, default=Path("sh_src/tiles.bin"))
    parser.add_argument("--maps", type=Path, default=Path("sh_src/pal_rounds_md.h"))
    parser.add_argument("--map-source", choices=("live", "static"), default="live",
                        help="live renderer pen maps (default), or retired static round tables")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--emit-bin", type=Path,
                        help="write the canonical 32-byte pattern pool in mapped order")
    parser.add_argument("--emit-lookup", type=Path,
                        help="write the generated TGM2 live or TGM1 static lookup")
    parser.add_argument("--verify-prefix", action="append", type=Path, default=[],
                        help="held-out snapshot prefix; report hits without training on it")
    parser.add_argument("--cart-base", type=lambda value: int(value, 0), default=0,
                        help="optional absolute cart base for addresses in the manifest")
    parser.add_argument("--page-bytes", type=lambda value: int(value, 0), default=0x80000)
    parser.add_argument("--valid-pages", type=int, default=13)
    parser.add_argument("--coverage", choices=("visible", "selected-pages", "all-pages"),
                        default="visible",
                        help="source cells to map; larger modes remain snapshot-derived")
    parser.add_argument("--bank-offset", type=lambda value: int(value, 0), default=0x3095)
    parser.add_argument("--round-offset", type=lambda value: int(value, 0), default=0x3142)
    args = parser.parse_args()

    art = args.tiles.read_bytes()
    if len(art) != 16384 * 64:
        raise ValueError(f"{args.tiles}: expected 16K decoded 8x8 tiles")
    maps = (c_array(args.maps, "mdr_s_map", 1024)
            if args.map_source == "static" else None)
    if args.page_bytes <= 0 or args.page_bytes % 32:
        parser.error("--page-bytes must be a positive multiple of 32")

    patterns = {}
    aliases = defaultdict(set)
    frequency = Counter()
    lookups = Counter()
    macro_frequency = Counter()
    adjacency = Counter()
    samples = [snapshot(prefix, art, maps, args, patterns, aliases, frequency,
                        lookups, macro_frequency, adjacency) for prefix in args.prefixes]

    order = placement_order(len(patterns), frequency, adjacency)
    by_id = [None] * len(patterns)
    for pattern, pattern_id in patterns.items():
        by_id[pattern_id] = pattern
    position = {pattern_id: index for index, pattern_id in enumerate(order)}
    pool = b"".join(by_id[pattern_id] for pattern_id in order)
    replayed = sum(vdp_pattern(art[code * 64:(code + 1) * 64],
                               bytes.fromhex(pen_map), bool(background))
                   != by_id[pattern_id]
                   for pattern_id, entries in aliases.items()
                   for code, pen_map, background in entries)
    if replayed:
        raise AssertionError(f"{replayed} source aliases failed exact replay")
    generated = {key[:-1]: by_id[key[-1]] for key in lookups}
    verification = (verify_prefixes(args.verify_prefix, art, maps, args, generated)
                    if args.verify_prefix else None)

    adjacent_weight = sum(weight for pair, weight in adjacency.items()
                          if abs(position[pair[0]] - position[pair[1]]) == 1)
    total_weight = sum(adjacency.values())
    pattern_rows = []
    for pattern_id in order:
        offset = position[pattern_id] * 32
        pattern_rows.append(dict(
            id=pattern_id, sha256=hashlib.sha256(by_id[pattern_id]).hexdigest(),
            references=frequency[pattern_id], aliases=len(aliases[pattern_id]),
            blob_offset=offset, cart_address=args.cart_base + offset,
            page=offset // args.page_bytes, page_offset=offset % args.page_bytes))

    macro_rows = []
    for macro, count in sorted(macro_frequency.items(),
                               key=lambda item: (-item[1], item[0])):
        macro_rows.append(dict(references=count,
                               patterns=[position[value] if value >= 0 else -1
                                         for value in macro]))

    lookup_rows = []
    for key, count in sorted(lookups.items()):
        if args.map_source == "live":
            map_word, code, background, pattern_id = key
            identity = dict(pen_map=f"{map_word:08x}")
        else:
            round_id, color_set, code, background, pattern_id = key
            identity = dict(round_table=round_id, color_set=color_set)
        offset = position[pattern_id] * 32
        lookup_rows.append(dict(**identity, physical_code=code, background=background,
                                references=count, pattern=position[pattern_id],
                                blob_offset=offset,
                                cart_address=args.cart_base + offset,
                                page=offset // args.page_bytes,
                                page_offset=offset % args.page_bytes))

    if args.map_source == "live":
        lookup_blob, lookup_info = tgm2_lookup(lookups, position, len(patterns))
        lookup_format = dict(magic="TGM2", version=lookup_info["version"],
                             maps=lookup_info["maps"], blocks=lookup_info["blocks"],
                             entries=lookup_info["entries"],
                             missing=lookup_info["missing"],
                             maps_offset=lookup_info["maps_offset"],
                             index_offset=lookup_info["index_offset"],
                             entries_offset=lookup_info["entries_offset"],
                             runtime_bundle_bytes=len(pool) + len(lookup_blob))
        lookup_groups = lookup_info["blocks"]
    else:
        lookup_blob, lookup_info = tgm1_lookup(lookups, position, len(patterns))
        lookup_format = dict(magic="TGM1", tables=lookup_info["tables"],
                             missing=65535, index_offset=lookup_info["index_offset"],
                             bases_offset=lookup_info["bases_offset"],
                             entries_offset=lookup_info["entries_offset"],
                             runtime_bundle_bytes=len(pool) + len(lookup_blob))
        lookup_groups = lookup_info["groups"]

    report = dict(
        scope=(f"sampled {args.coverage} tile generation and placement; not whole-game coverage, "
               "runtime dirty traffic, cadence or hardware speed"),
        format=dict(pattern_bytes=32, macro_side_tiles=4, macro_descriptor_bytes=32,
                    page_bytes=args.page_bytes, cart_base=args.cart_base),
        inputs=dict(tiles=dict(path=str(args.tiles), sha256=hashlib.sha256(art).hexdigest()),
                    map_source=args.map_source,
                    maps=(dict(path=str(args.maps),
                               sha256=hashlib.sha256(args.maps.read_bytes()).hexdigest())
                          if args.map_source == "static" else None)),
        totals=dict(samples=len(samples), nonblank_references=sum(frequency.values()),
                    source_variants=sum(len(entries) for entries in aliases.values()),
                    lookup_entries=len(lookup_rows),
                    lookup_groups=lookup_groups, lookup_blob_bytes=len(lookup_blob),
                    unique_patterns=len(patterns), pattern_pool_bytes=len(pool),
                    unique_macros_32=len(macro_frequency),
                    macro_dictionary_bytes=len(macro_frequency) * 32,
                    weighted_macro_edges=total_weight,
                    mapped_adjacent_edges=adjacent_weight,
                    mapped_adjacent_edge_percent=(round(100 * adjacent_weight / total_weight, 2)
                                                  if total_weight else 0),
                    exact_replay_errors=replayed),
        lookup_format=lookup_format,
        samples=samples, verification=verification,
        patterns=pattern_rows, lookups=lookup_rows,
        macros_32=macro_rows)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2) + "\n")
    if args.emit_bin:
        args.emit_bin.parent.mkdir(parents=True, exist_ok=True)
        args.emit_bin.write_bytes(pool)
    if args.emit_lookup:
        args.emit_lookup.parent.mkdir(parents=True, exist_ok=True)
        args.emit_lookup.write_bytes(lookup_blob)
    print(json.dumps(report["totals"], indent=2))


if __name__ == "__main__":
    main()
