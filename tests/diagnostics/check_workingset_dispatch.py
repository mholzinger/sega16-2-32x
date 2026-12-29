#!/usr/bin/env python3
"""Run the actual bake/raw dispatch and common metadata tail on host fixtures.

Backends are deterministic stubs, not replacements for the native pixel oracle.
The test checks routing, side effects and retained metadata; it makes no timing
or cross-core memory-order claim.
"""
from pathlib import Path
import subprocess
import tempfile
import sys; sys.path.insert(0, str(__import__('pathlib').Path(__file__).parent)); from srctext import expanded

ROOT = Path(__file__).resolve().parents[2]
source = expanded(ROOT/'sh_src/r60/r60_main.c')
slave = source[source.index('R60CODE void s_main(void)'):]
binding = 'r60_ws_active = R60_WS_PAGE_VALID(R60_PAGE_CURRENT);'
# Use the actual optional second-page definition and the normal header fallback.
bake = (ROOT/'sh_src/r60/r60_baked_sprite.inc').read_text()
predicates = bake[bake.index('#ifdef R60_WORKSET_PHASE2'):bake.index('#include "r60_workingset.h"')]
assert slave.index('r60_ws_claim_latest(') < slave.index('R60_PAGE_SLAVE();') < slave.index(binding)
assert slave.index('frontend_slave_pause();continue;') < slave.index(binding)
# Exercise the exact post-claim generation transition, including rollover.
pause = source[source.index('static void frontend_slave_pause(void)'):source.index('R60CODE void s_main(void)')]
assert pause.index('R60_ZB_RESET();') < pause.index('MARS_SYS_COMM6 = FE_SLAVE_IDLE;')
assert slave.index('R60_ZB_RESET();') < slave.index('r60_ws_claim_latest(')
transition = slave[slave.index('uint16_t previous_page_generation'):slave.index('/* The accepted GO lease')]
start = slave.index('                    uint16_t t0_ = r60_frt();')
end = slave.index('                    else r60_bk_stat[5] +=', start)
end = slave.index('\n', end)
dispatch = slave[start:end]
start = slave.index('                /* the box punch', end)   # its R60_PRIO guard is resolved
end = slave.index('                drew++;', start) + len('                drew++;')
metadata = slave[start:end]

prefix = r'''
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
#define R60_PRIO
#define R60_KEEPSPR
#define FB_H 224u
#define PHT_B() ((void)0)
#define PHT_E(k) ((void)0)
#define span0 0u
typedef struct {
 unsigned rowpix, bk_stat[8], requests, fb[16], spans[4], rects[4];
 uint16_t last_box[4], box[2][64][4], pyr[2][64];
 uint8_t punched[2][64];
 unsigned stats[4], touched, drew;
} State;
static State state;
static unsigned physical_page, page_reads, bk_calls, raw_calls, fixture_hit, clock_tick;
static unsigned prio_ymin, prio_ymax;
#define r60_rowpix state.rowpix
#define r60_bk_stat state.bk_stat
#define r60_last_box state.last_box
#define ks_box state.box
#define ks_pyr state.pyr
#define ks_punched state.punched
#define ks_stats state.stats
#define drew state.drew
#if TEST_STATS
#define R60_ZB_STAT(k,v) (state.requests += (v))
#else
#define R60_ZB_STAT(k,v) ((void)0)
#endif
static unsigned read_page(void){page_reads++;return physical_page;}
#define R60_PAGE_CURRENT read_page()
#if TEST_PHASE2
#define R60_WORKSET_PHASE2
#define R60_WORKSET_PHASE2_PAGE 9u
#endif
''' + predicates + r'''
#include "r60_workingset.h"
static uint16_t r60_frt(void){return (uint16_t)++clock_tick;}
static void emit(const volatile uint16_t *e,unsigned bkp,unsigned i){
 unsigned seed=e[3];
 for(unsigned j=0;j<16;j++)state.fb[j]=(seed*17u+j*13u)^bkp;
 for(unsigned j=0;j<4;j++){state.spans[j]=(i<<16)|(seed+j);state.rects[j]=seed+j*2u;}
 r60_last_box[0]=(uint16_t)(seed&31u);r60_last_box[1]=(uint16_t)((seed&31u)+16u);
 r60_last_box[2]=83;r60_last_box[3]=87;r60_rowpix+=16;
}
static unsigned r60_bk_sprite(const volatile uint16_t *e,unsigned bkp,unsigned i){
 bk_calls++;
 if(e[5]&0x3ffu){R60_ZB_STAT(0,1u);if(!R60_WS_PAGE_VALID(physical_page))return 0;}
 if(!fixture_hit)return 0;
 emit(e,bkp,i);return 1;
}
static void raw_sprite(const volatile uint16_t *e,unsigned lo,unsigned hi,unsigned bkp,unsigned i){
 assert(lo==0&&hi==224);raw_calls++;emit(e,bkp,i);
}
#define R60_SPRITE_S(e,lo,hi) raw_sprite(e,lo,hi,bkp,i)
static unsigned punch(const uint16_t *box){prio_ymin=box[2];prio_ymax=box[3];return box[0]&1u;}
#define R60_PUNCH(box) punch(box)
static void r60_text_touched(const uint16_t *box){state.touched+=box[1]-box[0];}
'''
# The metadata fragment closes the `{ unsigned span0 = ...` block the source opens above the
# dispatch; the harness opens it. R60_WORKSET is resolved in the source now, so there is
# no second variant to diff against: the rule is asserted per case in main.
functions = r'''
static struct r60_zb_proofs cache;
static uint16_t r60_page_seen;
static unsigned macro_resets;
#define R60_PAGE_SLAVE() (r60_page_seen = generation)
#define R60_ZB_RESET() r60_zb_forget(&cache)
#define r60_mc_page_changed() (++macro_resets)
static void accept(uint16_t generation) {
    {
''' + transition + '}\n'
functions += '\nstatic unsigned bind_pass(void){unsigned r60_ws_active;'+binding+'return r60_ws_active;}\n'
functions += '#define R60_WORKSET\nstatic void current(const volatile uint16_t *e,unsigned bkp,unsigned i,unsigned r60_ws_active){\n'+dispatch+'\n{\n'+metadata+'\n}\n'
main = r'''
int main(void){
 unsigned cases=0;
 r60_page_seen=UINT16_MAX;
 cache.valid[0]=cache.valid[1]=1;
 accept(UINT16_MAX);
 assert(cache.valid[0] && cache.valid[1] && !macro_resets);
 accept(0);
 assert(!cache.valid[0] && !cache.valid[1] && macro_resets==1);
 cache.valid[1]=1;
 accept(1);
 assert(!cache.valid[1] && macro_resets==2);
 for(unsigned page=6;page<=10;page++)for(unsigned zoom=0;zoom<1024;zoom++)
 for(unsigned hit=0;hit<2;hit++)for(unsigned bank=0;bank<2;bank++){
  volatile uint16_t e[8]={0};e[3]=(uint16_t)(zoom+hit+1u);e[5]=(uint16_t)zoom;
  physical_page=page;fixture_hit=hit;page_reads=0;
  unsigned expected_active=(page==7u || (TEST_PHASE2 && page==9u));
  unsigned active=bind_pass();
  assert(active==expected_active);
  unsigned reads=page_reads;
  assert(reads==(TEST_PHASE2 && page!=7u ? 2u : 1u));
  /* The no-working-set dispatch this used to diff against is compiled out of the source.
   * The rule is stated here instead: a scaled record off the atlas page goes straight to
   * the plotter; otherwise the bake is tried once and the plotter draws only its misses. */
  unsigned raw_only=(!expected_active&&zoom);
  unsigned expected_raw=(raw_only||!hit)?1u:0u;
  memset(&state,0,sizeof state);clock_tick=bk_calls=raw_calls=0;
  current(e,bank,13,active);
  assert(raw_calls==expected_raw);
  assert(bk_calls==((!expected_active&&zoom)?0u:1u));
  assert(page_reads==reads); /* No per-sprite committed-page reads. */
  assert(drew==1&&state.stats[1]==1&&state.touched==16);
  assert(!memcmp(state.box[bank][13],state.last_box,sizeof state.last_box));
  cases++;
 }
 printf("PASS %u actual-source dispatch cases: all10-bit zooms, active/off-page, bake hit/miss, both banks, generation reset and common metadata (stats=%d, phase2=%d)\n",cases,TEST_STATS,TEST_PHASE2);
 return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='ws-dispatch-') as directory:
    path = Path(directory)
    code = path/'check.c'
    code.write_text(prefix+functions+main)
    for phase2, stats in ((0,0), (0,1), (1,0), (1,1)):
        exe = path/f'check{stats}'
        subprocess.run(['clang', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-Wno-unused-parameter', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', f'-DTEST_STATS={stats}',
                        f'-DTEST_PHASE2={phase2}', '-I'+str(ROOT/'sh_src/r60'),
                        str(code), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
