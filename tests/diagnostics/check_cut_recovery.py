#!/usr/bin/env python3
"""Run the actual SH-2 page hold logic against normal and aborted transformations."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    source = (ROOT / 'sh_src/r60/r60_planes.c').read_text()
    begin = source.index('static unsigned r60_pf_cut_ready')
    end = source.index('static void r60_pf_release', begin)
    test = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
unsigned char WRAM_BASE[0x4000];
@CUT@

static unsigned step(unsigned owner, uint32_t pages, unsigned uploading) {
    WRAM_BASE[0x3148] = owner;
    return r60_pf_cut_hold(pages, uploading);
}

static void enter(unsigned slot) {
    unsigned char *hero = WRAM_BASE + slot;
    hero[0x6B] = 3;
    hero[0x20] = 0x15;
    hero[0x22] = 2;
    assert(!step(0, 0, 0) && r60_pf_cut_phase == 1);
    hero[0x22] = 3;
    assert(step(0, 0, 0) && r60_pf_cut_phase == 2);
    memset(hero, 0, 0x80);
    /* An idle lead-in must never release the hold, even on a second cut. */
    for (int i = 0; i < 100; i++) assert(step(0, 0, 0));
}

int main(void) {
    for (unsigned slot = 0; slot <= 0x400; slot += 0x400) {
        /* An ordinary power-up owns the same effect byte. */
        assert(!step(1, 0, 0) && !step(0, 0, 0));
        enter(slot);
        assert(step(1, 0, 0));
        assert(step(0, 0, 1));
        assert(step(0, 0, 0) && r60_pf_cut_phase == 4);
        assert(!step(0, 0, 0) && !r60_pf_cut_phase);

        /* Interrupted during prefill. No stale windows may count next time. */
        enter(slot);
        assert(step(1, 0xAAAA0000, 0));
        assert(step(1, 0xAAAA0000, 0));
        assert(step(0, 0, 0) && r60_pf_cut_phase == 4);
        assert(!step(0, 0, 0) && !r60_pf_cut_ready);

        uint32_t face = slot ? 0xBBBB : 0xAAAA0000;
        enter(slot);
        assert(step(1, face, 1));
        for (int i = 0; i < 4; i++) assert(step(1, face, 0));
        assert(!step(1, face, 0) && r60_pf_cut_phase == 3);
        assert(step(0, face, 0) && r60_pf_cut_phase == 4);
        assert(step(0, 0, 1));
        assert(!step(0, 0, 0) && !r60_pf_cut_phase);
    }
}
""".replace('@CUT@', source[begin:end])
    with tempfile.TemporaryDirectory(prefix='cut-recovery-') as tmp:
        binary = Path(tmp) / 'test'
        subprocess.run([os.environ.get('CC', 'clang'), '-std=c99', '-O2',
                        '-fsanitize=address,undefined', '-x', 'c', '-', '-o', binary],
                       input=test, text=True, check=True)
        subprocess.run([binary], check=True)
    print('Cut recovery passed for both players, both face pages and interrupted uploads.')


if __name__ == '__main__':
    main()
