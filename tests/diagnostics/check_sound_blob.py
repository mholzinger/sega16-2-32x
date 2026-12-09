#!/usr/bin/env python3
"""The compact sound blob may remove only streams the runtime never reads."""
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def table_rows(text, name):
    body = re.search(rf'{name}\[\d+\] = \{{(.*?)\n\}};', text, re.S).group(1)
    return [tuple(int(x) for x in row)
            for row in re.findall(r'\{\s*(\d+)u?,\s*(\d+)u?,\s*(\d+)\s*\}', body)]


def rendered_rows(text):
    body = re.search(r'snd_rend\[\d+\] = \{(.*?)\n\};', text, re.S).group(1)
    return [tuple(int(x, 0) for x in row) for row in re.findall(
        r'\{\s*(0x[0-9A-Fa-f]+|\d+)u?,\s*(\d+)u?,\s*(\d+)u?,\s*'
        r'(\d+)u?,\s*(\d+)u?\s*\}', body)]


def page_rendered_rows(text):
    body = re.search(r'snd_page_rend\[[^]]+\]\[[^]]+\] = \{(.*?)\n\};',
                     text, re.S).group(1)
    rows = [tuple(int(x) for x in row) for row in re.findall(
        r'\{\s*(\d+)u?,\s*(\d+)u?,\s*(\d+)u?,\s*(\d+)u?\s*\}', body)]
    count = int(re.search(r'#define SND_PAGE_REND_COUNT (\d+)u', text).group(1))
    return [rows[i:i + count] for i in range(0, len(rows), count)]


def check_page_profile(td, music, compact_h, compact_blob, specs, padding,
                       expected_size, label):
    """Build one page policy and prove every retained stream byte-for-byte."""
    page_prefix = td/f'{label}_p'
    page_h = td/f'{label}.h'
    page_cmd = ['python3', str(ROOT/'tools/sound_pages.py'), str(music),
                str(ROOT/'sndtest/md/sndmap_data.h'), '--pages', specs,
                *padding, '--out-prefix', str(page_prefix), '--header',
                str(page_h)]
    subprocess.run(page_cmd, check=True)
    wanted = [{int(x, 16) for x in spec.split(',')}
              for spec in specs.split(';')]
    pages = [(td/f'{label}_p{i}.bin').read_bytes()
             for i in range(8, 8 + len(wanted))]
    assert all(len(page) == expected_size for page in pages)
    base_rend = rendered_rows(compact_h.read_text())
    local_rend = page_rendered_rows(page_h.read_text())
    assert len(local_rend) == len(pages)
    for pi, page in enumerate(pages):
        for (cmd, bo, bn, blo, bln), (po, pn, plo, pln) in zip(
                base_rend, local_rend[pi]):
            if cmd not in wanted[pi]:
                assert (po, pn, plo, pln) == (0, 0, 0, 0)
                continue
            assert (pn, pln) == (bn, bln)
            assert page[po:po + pn] == compact_blob[bo:bo + bn]
            assert page[plo:plo + pln] == compact_blob[blo:blo + bln]
    return page_cmd, pages


def main():
    music = ROOT/'sndtest/md/render_music_psg.h'
    if not music.is_file():
        music = ROOT/'sndtest/md/render_music.h'
    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        full, compact = td/'full.bin', td/'compact.bin'
        full_h, compact_h = td/'full.h', td/'compact.h'
        base = ['python3', str(ROOT/'tools/sound_blob.py'),
                str(music),
                str(ROOT/'sndtest/md/sndmap_data.h')]
        subprocess.run(base + [str(full), str(full_h)], check=True)
        subprocess.run(base + [str(compact), str(compact_h), '--omit-unplayed-sfx'], check=True)
        fb, cb = full.read_bytes(), compact.read_bytes()
        assert len(cb) < len(fb)
        ft, ct = table_rows(full_h.read_text(), 'snd_trks'), table_rows(compact_h.read_text(), 'snd_trks')
        map_text = (ROOT/'sndtest/md/sndmap_data.h').read_text()
        map_body = re.search(r'sndmap\[256\] = \{(.*?)\};', map_text, re.S).group(1)
        entries = [tuple(int(x, 0) for x in row) for row in
                   re.findall(r'\{\s*(\d+),\s*(\d+),\s*(0x[0-9A-Fa-f]+|\d+)\s*\}', map_body)]
        assert len(ft) == len(ct) and len(entries) == 256
        live = {idx for typ, idx, _ in entries if typ == 1}
        dead = {idx for typ, idx, _ in entries if typ == 2}
        assert live and dead and live.isdisjoint(dead)
        for i in live:
            fo, fn, fl = ft[i]; co, cn, cl = ct[i]
            assert (fn, fl) == (cn, cl)
            assert fb[fo:fo+fn] == cb[co:co+cn]
        sentinels = set()
        for i in dead:
            off, size, _ = ct[i]
            assert size == 1 and cb[off:off+1] == b'\xFF'
            sentinels.add(off)
        assert len(sentinels) == 1
        assert cb[:min(row[0] for row in ct)] == fb[:min(row[0] for row in ft)]
        stamp = ROOT/'sh_src/sound.bin.src'
        accepted = ROOT/'sh_src/sound.bin'
        if (stamp.is_file() and accepted.is_file() and
                stamp.read_text().strip() == str(music.relative_to(ROOT))):
            assert fb == accepted.read_bytes()
        # Page-local packing must preserve every retained stream exactly.  Page
        # 8 is the complete compact blob; later pages omit only rendered songs
        # absent from their explicit level roster and keep all live raw tracks.
        specs = ('90,91,92,93,94,95,96,97;90,91,93,95,96;'
                 '90,91,93,94;90,91,93,95,97')
        prefix = len(cb)
        page_cmd, pages = check_page_profile(
            td, music, compact_h, cb, specs,
            ['--pad-after-first', str(prefix)], prefix, 'sound')
        assert pages[0] == cb
        # The three-page profile groups levels by both music and sprite demand.
        # Equal prefixes keep the baked-art address constant on every page, so
        # the hot renderer needs no page-dependent address selection.
        packed_specs = ('90,91,92,93,94,96;90,91,93,94,95;'
                        '90,91,93,95,97')
        _, packed_pages = check_page_profile(
            td, music, compact_h, cb, packed_specs,
            ['--pad-all-to', '153579'], 153579, 'packed')
        assert len(packed_pages) == 3
        two_page_specs = ('90,91,92,93,94,96;90,91,93,94,95,97')
        _, two_pages = check_page_profile(
            td, music, compact_h, cb, two_page_specs,
            ['--pad-all-to', '202661'], 202661, 'two_page')
        assert len(two_pages) == 2
        bad_cmd = list(page_cmd)
        bad_cmd[bad_cmd.index('--pad-after-first') + 1] = '1'
        bad_cmd[bad_cmd.index('--out-prefix') + 1] = str(td/'bad_p')
        bad_cmd[bad_cmd.index('--header') + 1] = str(td/'bad.h')
        bad = subprocess.run(bad_cmd,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        assert bad.returncode != 0
        conflicting = list(page_cmd)
        insert = conflicting.index('--pad-after-first') + 2
        conflicting[insert:insert] = ['--pad-all-to', str(prefix)]
        bad = subprocess.run(conflicting,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        assert bad.returncode != 0
    print(f'sound blob compact: PASS ({music.name})')


if __name__ == '__main__':
    main()
