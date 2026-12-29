#!/usr/bin/env python3
"""Exercise the actual SH-2 hold transfer with a slow 68000 and both bank parities."""
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    source = (Path(__file__).resolve().parents[2] /
              'sh_src/r60/r60_text_planes.inc').read_text()
    start = source.index('    if (r60_stage_full) {', source.index('void r60_planes_prepare('))
    stop = source.index('    r60_tx_scan();', start)
    check = source.index('#ifdef R60_WRAM_PLANES', source.index('static void r60_publish_planes(void)\n{'))
    copy = source.index('        { unsigned la = R60_PKTA_LEN', check)
    video = source.index('        unsigned ven = R60_VIDEO_EN')
    gate = source.index('        extern volatile unsigned port_tile_load_serial;', video)
    fixture = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>

#define R60_WRAM_PLANES
#define R60_PKTA_DIRECT 0x80000000u
#define R60_PKTA_CAP_STAGE 4000u
#define R60_FM_IS_UP 1
#define R60_FMDOWN 0
#define R60_FMSOON 0
#define R60_PKT_A_U R60_PKT_A_DW
_Alignas(4) static uint16_t R60_PKT_A_DW[16], R60_PKT_A_ALTW[16], R60_STAGE_DIRECT[16];
static uint16_t R60_PKT_B_U[16], R60_PKTSEQ, r60_stage_nxt;
static unsigned R60_BUILDING, R60_TORN_M, R60_DIAG[11], R60_PKTA_LEN[2];
static unsigned r60_stage_full, r60_stage_words = 16, r60_stage_tcopy;

static void land(void) {
@LAND@
}

static unsigned published, R60_PKTDONE;
static void publish(void) {
    uint16_t seq = R60_PKTSEQ;
@CHECK@
    published++;
    R60_PKTDONE = seq;
}

// Exit is hidden as soon as the game requests a blank. Entry still
// waits for the interrupt to enable the port and for the fill gate.
#define GAME_WRAM_VIDEO_REQUEST 0xfff018u
#define SDRAM_WRAM_AT(address) (&request)
static unsigned video_enabled(uint8_t R60_VIDEO_EN, uint8_t request) {
@VIDEO@
    return ven;
}

int main(void) {
    assert(!video_enabled(0xa0, 0x80));
    assert(!video_enabled(0x80, 0xa0));
    assert(!video_enabled(0x80, 0x80));
    assert(video_enabled(0xa0, 0xa0) == 0x20);

    for (unsigned parity = 0; parity < 2; ++parity) {
        for (unsigned busy = 1; busy <= 3; ++busy) {
            // The previous packet has been published, but one or both
            // halves are still waiting for the 68000.
            R60_PKTSEQ = 0x3e + parity;
            r60_stage_nxt = R60_PKTSEQ + 1;
            r60_stage_full = 1;
            R60_PKTA_LEN[r60_stage_nxt & 1] = 0;
            R60_PKT_A_DW[0] = busy & 1 ? 0xb6b6 : 0;
            R60_PKT_B_U[0] = busy & 2 ? 0xb6b6 : 0;
            R60_PKT_A_DW[2] = R60_PKT_A_ALTW[2] = R60_PKTSEQ;
            R60_STAGE_DIRECT[0] = 0xb6b6;
            R60_STAGE_DIRECT[2] = r60_stage_nxt;
            R60_STAGE_DIRECT[15] = 0xcafe;
            for (int retry = 0; retry < 3; ++retry) {
                land();
                assert(!R60_BUILDING && r60_stage_full);
                assert(R60_PKTSEQ == 0x3e + parity);
                assert(R60_PKT_A_DW[2] == R60_PKTSEQ && R60_PKT_A_ALTW[2] == R60_PKTSEQ);
                assert(!R60_PKTA_LEN[r60_stage_nxt & 1]);
            }
            R60_PKT_A_DW[0] = R60_PKT_B_U[0] = 0;
            land();
            assert(!R60_BUILDING && !r60_stage_full && R60_PKTSEQ == r60_stage_nxt);
            assert(R60_PKTA_LEN[R60_PKTSEQ & 1] == (16 | R60_PKTA_DIRECT));
            assert(R60_PKT_A_DW[0] == 0xb6b6 && R60_PKT_A_DW[2] == R60_PKTSEQ);
            assert(!!(R60_PKT_A_DW[1] & 0x800) == (R60_PKTSEQ & 1));
            assert((R60_PKTSEQ & 1 ? R60_PKT_A_ALTW : R60_PKT_A_DW)[15] == 0xcafe);
        }
    }
    assert(R60_DIAG[7] == 6);
    // Direct A is already in place. B must complete exactly once.
    publish();
    publish();
    assert(published == 1);
    // The following ordinary packet must wait for each half to drain.
    R60_PKTSEQ++;
    R60_PKTA_LEN[R60_PKTSEQ & 1] = 16;
    R60_PKT_B_U[0] = 0xb6b6;
    publish();
    R60_PKT_A_DW[0] = 0;
    publish();
    assert(published == 1);
    R60_PKT_B_U[0] = 0;
    publish();
    assert(published == 2 && R60_PKTDONE == R60_PKTSEQ);
}
"""
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / 'check'
        fixture = fixture.replace('@LAND@', source[start:stop])
        fixture = fixture.replace('@CHECK@', source[check:copy])
        fixture = fixture.replace('@VIDEO@', source[video:gate])
        subprocess.run([os.environ.get('CC', 'clang'), '-std=c11', '-O2',
                        '-fno-strict-aliasing', '-x', 'c', '-', '-o', exe],
                       input=fixture, text=True, check=True)
        subprocess.run([exe], check=True)


if __name__ == '__main__':
    main()
