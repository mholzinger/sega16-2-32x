/* Exercise both player records using the actual hand-written high-score code.
 * Build on the host with cc -std=c99 -fsanitize=address,undefined. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef unsigned int uint, undefined4;
typedef unsigned short ushort;
typedef unsigned char byte, undefined;
static byte ram[65536], text[65536], rom[0x5000];
static byte *_r_unaff_A6, DAT_fffff026, DAT_fffff142, DAT_00c41001 = 0xff;
static unsigned translations;
#define ROM_BASE rom
#define W68PTR(x) (ram + ((x) & 0xffff))
#define W68(x) W68PTR(x)
/* The game casts real pointers to 32 bits before taking the low word. */
#define A68OF16(x) ((ushort)((x) - (unsigned)(uintptr_t)ram))
static byte *translate(uintptr_t v) {
    translations++;
    if (v >= (uintptr_t)ram && v < (uintptr_t)(ram + sizeof ram)) return (byte *)v;
    return (v & 0xff0000) == 0x410000 ? text + (v & 0xffff) : W68PTR(v);
}
#define A68PTR(x) translate((uintptr_t)(x))
static uint LD32U(const byte *p) {
    return ((uint)p[0]<<24) | ((uint)p[1]<<16) | ((uint)p[2]<<8) | p[3];
}
static void ST32(byte *p, uint v) {
    p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v;
}

#include "../../games/altbeast/hand/FUN_00004276.c"
#include "../../games/altbeast/hand/FUN_00004254.c"

static void reset(void) {
    memset(ram, 0, sizeof ram);
    memset(text, 0, sizeof text);
    DAT_00c41001 = 0xff;
    ST32(ram+0xe008,0x410000);
    ST32(ram+0xe088,0x410400);
    for (unsigned n=0; n<7; n++) ST32(ram+0xfc00+n*8, 0x1000);
}
int main(void) {
    for (unsigned bits=0; bits<=255; bits++) {
        if (bits & 6) continue;
        reset();
        ram[0xf028] = ram[0xf029] = bits;
        translations = 0;
        FUN_00004254();
        assert(translations == 2); /* A6 only for each player */
        assert(ram[0xf028]==bits && ram[0xf029]==bits && _r_unaff_A6==ram+0xf029);
    }
    for (int p=0; p<2; p++) {
        byte *state=ram+0xf028+p, *player=ram+0xe000+p*128, *entry=ram+0xfc74+p*14;
        reset();
        *state=2;
        FUN_00004254();
        assert(*state==0 && LD32U(ram+0xfc00)==0x1000); /* rejected */
        for (int timeout=0; timeout<=1; timeout++) {
            reset();
            ST32(player, 0x9000);
            *state=6; /* start wins over the existing edit bit */
            FUN_00004254();
            assert(*state==4 && entry[1]==0x30 && LD32U(ram+0xfc00)==0x9000);
            player[0x1e]=0x40;
            FUN_00004254();
            assert(entry[3]==1 && entry[6]=='A');
            player[0x1e]=1;
            FUN_00004254();
            assert(entry[4]==1);
            player[0x1e]=0;
            if (timeout) entry[0]=entry[1]=0;
            else DAT_00c41001 &= ~(0x10<<p);
            FUN_00004254();
            assert(*state==0 && ram[0xfc05]=='A');
            assert(!memcmp(ram+0xfc00,ram+0xfc3a,0x3a));
            assert(LD32U(ram+0xf010)==0x9000);
        }
    }
    reset();
    ST32(ram+0xe000,0x8000); ST32(ram+0xe080,0x9000);
    ram[0xf028]=ram[0xf029]=2;
    FUN_00004254();
    assert(ram[0xf028]==4 && ram[0xf029]==4);
    DAT_00c41001=0xef;
    FUN_00004254();
    assert(!ram[0xf028] && ram[0xf029]==4 && LD32U(ram+0xf010)==0);
    DAT_00c41001=0xdf;
    FUN_00004254();
    assert(!ram[0xf029] && LD32U(ram+0xf010)==0x9000);
    puts("PASS name entry: idle flags, P1/P2 rank, edit, timeout, start and deferred commit");
}
