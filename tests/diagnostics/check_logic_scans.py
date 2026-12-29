#!/usr/bin/env python3
"""Exercise the actual dispatch lookup and generated IRQ4 scan after make port."""
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PORT = ROOT / 'build/port/sh_src/portfull'


def fragment(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]


def main():
    dispatch = (ROOT / 'sh_src/port_l2.c').read_text()
    lookup = fragment(dispatch, 'static unsigned short last_handler[SLOTS]', '{   uint h;')
    rows = re.findall(r'\{ (0x[\da-fA-F]+u), thk0?_\w+ \}', (PORT / 'objdispatch.c').read_text())
    assert rows and len(rows) < 65536
    table = ','.join('{' + row + '}' for row in rows)
    generated = (PORT / 'altbeast_port.c').read_text()
    scan = fragment(generated, 'sVar6 = 0xff;\n      pbVar8 = &DAT_ffffec80;', 'palette_queue_drain();')
    assert '__builtin_assume_aligned' in scan
    source = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char byte;
typedef unsigned short undefined2, ushort;
typedef unsigned int undefined4;
#define SLOTS 64
static const struct { unsigned a68; } port_handlers[] = { @TABLE@ };
static const unsigned port_handlers_n = sizeof(port_handlers)/sizeof(port_handlers[0]);

static unsigned lookup(unsigned i, unsigned a68) {
    @LOOKUP@
    return lo;
}

static byte tags[256] __attribute__((aligned(4)));
static unsigned records[128][4];
#define DAT_ffffec80 tags[0]
#define W68PTR(addr) ((byte *)records + ((addr) - 0xfff800u))
static void gather(unsigned *p_A2) {
    short sVar6;
    int iVar1;
    byte *pbVar8;
    @SCAN@
}

static void compare(void) {
    unsigned expected[257][4], actual[257][4];
    memset(expected, 0xa5, sizeof expected);
    memset(actual, 0xa5, sizeof actual);
    unsigned count=0;
    for (unsigned i=0; i<256; i++)
        if (tags[i] < 128)
            memcpy(expected[count++], records[tags[i]], 12);
    memset(&expected[count][0], 0xff, 2);
    memset(&expected[count][1], 0xff, 2);
    gather(&actual[0][0]);
    assert(!memcmp(expected, actual, sizeof actual));
}

int main(void) {
    for (unsigned i=0; i<SLOTS; i++) {
        for (unsigned j=0; j<port_handlers_n; j++) {
            unsigned key=port_handlers[j].a68;
            assert(lookup(i,key)==j);
            assert(lookup(i,key)==j);
            assert(lookup(i,key|0x80000000u)==port_handlers_n);
            assert(lookup(i,key)==j);
            assert(lookup(i,key-1)==j);
        }
    }
    for (unsigned j=0; j<128; j++)
        for (unsigned k=0; k<4; k++) records[j][k]=j*4+k;
    memset(tags,0xff,sizeof tags);
    compare();
    for (unsigned group=0; group<64; group++)
        for (unsigned mask=0; mask<16; mask++) {
            memset(tags,0x80,sizeof tags);
            for (unsigned k=0; k<4; k++)
                if (mask & (1u<<k)) tags[group*4+k]=(group*4+k)&127;
            compare();
        }
    unsigned state=17;
    for (unsigned n=0; n<4096; n++) {
        for (unsigned k=0; k<256; k++) {
            state=state*1664525u+1013904223u;
            tags[k]=state>>24;
        }
        compare();
    }
    memset(tags,127,sizeof tags);
    compare();
    puts("PASS slot hits, replacement, unknown keys and 5122 ordered sprite tables");
}
"""
    source = source.replace('@TABLE@', table).replace('@LOOKUP@', lookup).replace('@SCAN@', scan)
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / 'check-scans'
        subprocess.run([os.getenv('CC', 'clang'), '-std=c99', '-O2', '-fsigned-char',
                        '-fsanitize=address,undefined', '-fno-strict-aliasing', '-x', 'c',
                        '-', '-o', str(exe)], input=source, text=True, check=True)
        subprocess.run([exe], check=True)


if __name__ == '__main__':
    main()
