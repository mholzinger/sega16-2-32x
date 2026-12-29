/* md_slim.inc: part of md_main.c, included there.
 * slim_walk: the art records of a name-table packet, from the framebuffer to VRAM by
 * VDP DMA at FM=0. The SH-2 writes them (r60_art_tail2 in sh_src/r60/r60_planes.c).
 *
 * Three record forms, told apart by the first word:
 *   R60_TB_ZERO          one word: clear tile 0
 *   R60_TB_RUN | slot    [count] then count x 16 art words: a run of consecutive slots
 *   0x4000 | slot        16 art words: one tile
 * Anything else is a malformed packet and stops the walk.
 *
 * History: until 2026-11-18 a fourth form, a 2-word record, made the 68K fetch baked
 * art from the cart (docs/design/SLIM-PIPELINE.md). No emitter of it was left. */
#ifdef CRAM_PROBE
static uint16_t pal_shadow_w[64];         /* last BG palette block consumed (four lines) */
static uint16_t pal_shadow_seen;          /* palette-flagged consumes */
#endif

__attribute__((section(".data"), noinline))
static void slim_walk(volatile uint16_t *e, uint16_t cnt
#ifdef R60_WRAM_PLANES
                      , uint32_t source_end
#endif
)
{
#ifndef R60_WRAM_PLANES
    const uint32_t source_end = 0x860000uL;
#endif
	for (uint16_t i = 0; i < cnt; i++) {
#ifdef R60_WRAM_PLANES
        if ((uint32_t)e >= source_end) { r60_tb_rx[3]++; return; }
#endif
        uint16_t w0 = e[0];
        if ((w0&0x7000u)==R60_TB_ZERO) {
            if (w0!=R60_TB_ZERO) { r60_tb_rx[3]++; return; }
            if (!r60_tb_blank_resident) {
                *(volatile uint16_t*)VDP_CTRL_PORT=0x8F02;
                *vdp_ctrl_wide=0x40000000uL;
                for (unsigned z=0;z<16u;z++) *vdp_data_port=0;
                r60_tb_blank_resident=1; r60_tb_rx[5]++;
                r60_md_completed();
            } else r60_tb_rx[4]++;
            e++; continue;
        }
        if ((w0 & R60_TB_RUN)==R60_TB_RUN) {
            uint32_t from=(uint32_t)e;
            unsigned tiles, first=w0&0x3FFu;
            if (from<0x840000uL || from>source_end-4uL) { r60_tb_rx[3]++; return; }
            tiles=e[1];
            if (!r60_tb_valid(first,tiles,(unsigned)(cnt-i),258u) ||
                from+4uL+32uL*tiles>source_end) { r60_tb_rx[3]++; return; }
#ifdef R60_WRAM_DMA
            r60_vram_upload(e + 2, (uint16_t)(tiles * 16u), (uint16_t)(first * 32u));
#else
            {
                uint16_t words=(uint16_t)(tiles*16u);
                uint32_t va=(uint32_t)first*32u, src=(from+4u)>>1;
                *(volatile uint16_t*)VDP_CTRL_PORT=0x8F02;
                *(volatile uint16_t*)VDP_CTRL_PORT=(uint16_t)(0x9300u|(words&255u));
                *(volatile uint16_t*)VDP_CTRL_PORT=(uint16_t)(0x9400u|(words>>8));
                *(volatile uint16_t*)VDP_CTRL_PORT=(uint16_t)(0x9500u|(src&255u));
                *(volatile uint16_t*)VDP_CTRL_PORT=(uint16_t)(0x9600u|((src>>8)&255u));
                *(volatile uint16_t*)VDP_CTRL_PORT=(uint16_t)(0x9700u|((src>>16)&127u));
                *vdp_ctrl_wide=((uint32_t)(0x4000u|(va&0x3FFFu))<<16)|((va>>14)|0x80u);
            }
#endif
            r60_tb_rx[0]++; r60_tb_rx[1]+=tiles;
            if (tiles>r60_tb_rx[2]) r60_tb_rx[2]=tiles;
            r60_md_completed();
            e+=2u+16u*tiles; i=(uint16_t)(i+tiles-1u);
            continue;
        }
		if (w0 & 0x4000u) {
#ifdef R60_WRAM_PLANES
            if ((uint32_t)e + 34uL > source_end) { r60_tb_rx[3]++; return; }
#endif
            if (!(w0&0x3FFu)) { r60_tb_rx[3]++; return; }
			uint32_t va = (uint32_t)(w0 & 0x03FFu) * 32u;
			if (va + 32u <= 0xB000u) {
#ifdef R60_WRAM_DMA
				r60_vram_upload(e + 1, 16u, (uint16_t)va);
#else
				uint32_t src = ((uint32_t)(e + 1)) >> 1;
				*(volatile uint16_t*)VDP_CTRL_PORT = 0x8F02;
				*(volatile uint16_t*)VDP_CTRL_PORT = 0x9310;
				*(volatile uint16_t*)VDP_CTRL_PORT = 0x9400;
				*(volatile uint16_t*)VDP_CTRL_PORT = (uint16_t)(0x9500 | (src & 0xFF));
				*(volatile uint16_t*)VDP_CTRL_PORT = (uint16_t)(0x9600 | ((src >> 8) & 0xFF));
				*(volatile uint16_t*)VDP_CTRL_PORT = (uint16_t)(0x9700 | ((src >> 16) & 0x7F));
				*vdp_ctrl_wide = ((uint32_t)(0x4000u | (va & 0x3FFFu)) << 16)
					| (((va >> 14) & 3u) | 0x80u);
#endif
                r60_md_completed();
			}
			e += 17;
		} else { r60_tb_rx[3]++; return; }   /* not a record */
	}
}
