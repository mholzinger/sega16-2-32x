#!/usr/bin/env python3
"""Exercise retained layer invalidation with the renderer's actual C function."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'sh_src/r60/r60_clear.inc').read_text()
start = source.index('static __attribute__((noinline)) void r60_recheck_kept(')
end = source.index('\n}', start) + 2
fixture = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#define R60_KS_KEEP_DRAW(i) (ks_keep[i] & 1u)
static uint8_t ks_keep[64], ks_repunch[64];
static uint16_t ks_box[2][64][4];
@RECHECK@

int main(void) {
    // Layer 2 was refused by the forward pass. Its clear touches 0.
    // Repainting 0 also requires repainting 1. Layer 3 only abuts 1.
    const uint16_t boxes[][4] = {
        {8, 24, 80, 100}, {20, 32, 90, 110}, {0, 12, 86, 96},
        {32, 40, 90, 110}, {0, 40, 110, 150}, {0, 0, 0, 0}
    };
    for (unsigned bk = 0; bk < 2; ++bk) {
        uint8_t changed[64] = {0};
        memset(ks_box, 0, sizeof ks_box);
        memcpy(ks_box[bk], boxes, sizeof boxes);
        memset(ks_keep, 1, sizeof ks_keep);
        ks_keep[2] = ks_keep[5] = 0;
        ks_repunch[0] = 1;
        r60_recheck_kept(bk, 6, changed);
        assert(!ks_keep[0] && !ks_keep[1] && !ks_keep[2] && !ks_repunch[0]);
        assert(ks_keep[3] && ks_keep[4] && !ks_keep[5]);
        // A chain that runs backwards through every slot, including slot 0.
        for (unsigned i = 0; i < 64; ++i) {
            uint16_t *b = ks_box[bk][i];
            b[0] = i * 4; b[1] = i * 4 + 8; b[2] = 60; b[3] = 80;
            ks_keep[i] = 1; changed[i] = 0;
        }
        ks_keep[63] = 0;
        r60_recheck_kept(bk, 64, changed);
        for (unsigned i = 0; i < 64; ++i) assert(!ks_keep[i]);
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'check'
    subprocess.run([os.environ.get('CC', 'clang'), '-std=c11', '-O2', '-x', 'c',
                    '-', '-o', exe], input=fixture.replace('@RECHECK@', source[start:end]),
                   text=True, check=True)
    subprocess.run([exe], check=True)
