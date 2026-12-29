#!/usr/bin/env python3
"""Exercise the real upload loop against a host VDP register recorder.

Only the bus addresses, MMIO ports and the four 68000 moves are emulated.
Target instruction timing and actual FB ownership require emulator/rig runs.
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
body = (root / 'md_src/md_wram_dma.inc').read_text()
assert body.count('move.l (%0)+,(%1)+') == 4
body, count = re.subn(r'__asm__ volatile .*?\);',
                      'for (int i=0; i<8; i++) *dst++ = *src++;', body, flags=re.S)
assert count == 1
body = body.replace('__attribute__((section(".data"), noinline))', '')
body = body.replace('(uint32_t)src', 'bus(src)').replace('(uint32_t)dma', 'bus(dma)')
body = body.replace('volatile uint16_t *ctrl = (volatile uint16_t *)VDP_CTRL_PORT;', '')
body = body.replace('*ctrl =', 'control =').replace('*vdp_ctrl_wide =', 'command =')

fixture = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
static uint32_t bus(const volatile uint16_t *);
static uint16_t regs[32], input[258];
static unsigned transfers, copied, length, base, start;
static bool queued;
static struct Control {
    void operator=(uint16_t v) {
        assert((v & 0xC000) == 0x8000);
        regs[(v >> 8) & 31] = v & 255;
    }
} control;
static struct Command { void operator=(uint32_t); } command;
@BODY@
static uint32_t bus(const volatile uint16_t *p) {
    if (p == r60_dma_row) return 0xFF4200;
    for (unsigned i=0; i<258; ++i) if (p == input+i) return base+2*i;
    assert(false);
    return 0;
}
void Command::operator=(uint32_t v) {
    unsigned src = (regs[21] | regs[22]<<8 | regs[23]<<16)*2;
    unsigned n = regs[19] | regs[20]<<8;
    unsigned dest = ((v>>16)&0x3FFF) | ((v&3)<<14);
    assert(regs[15] == 2 && (v & 0xC000FFFC) == 0x40000080);
    assert(dest == start + 2*copied && n && n+copied <= length);
    assert(src == (queued ? base : 0xFF4200));
    if (!queued) {
        assert(n <= R60_DMA_WORDS);
        for (unsigned i=0; i<n; i++) assert(r60_dma_row[i] == input[i+copied]);
    }
    copied += n;
    transfers++;
}
int main() {
    unsigned cases = 0;
    unsigned sources[] = {0x851E02, 0x857000, 0x85E802, 0xFF3380, 0xFF39AA};
    unsigned destinations[] = {0x20, 0x3FC0, 0x7FE0, 0xC000, 0xE000};
    for (unsigned i=0; i<258; ++i) input[i]=i*79+37;
    for (auto addr : sources) for (auto dest : destinations) {
        base=addr; queued=addr >= 0xFF0000; start=dest;
        for (length=0; length<=256; ++length) {
            transfers = copied = 0;
            r60_vram_upload(input, length, dest);
            assert(copied == length);
            assert(transfers == (queued ? (length!=0) : (length+63)/64));
            cases++;
        }
    }
    printf("PASS %u WRAM DMA cases, 0..256 words, both alignments and VRAM address carries\n", cases);
}
'''
with tempfile.TemporaryDirectory(prefix='wram-dma-') as tmp:
    exe = Path(tmp) / 'check'
    subprocess.run(['clang++', '-std=c++11', '-O1', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-x', 'c++', '-', '-o', exe],
                   input=fixture.replace('@BODY@', body), text=True, check=True)
    subprocess.run([exe], check=True)
