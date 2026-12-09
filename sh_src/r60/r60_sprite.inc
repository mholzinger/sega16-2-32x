/* r60_sprite.inc -- r60_sprite: one sprite record plotted live from the S16 art.
 * Part of r60_main.c: included there, in this order, so the compiler sees one unit. */
/* The row loop: the PLOT5 row functions with ROWCLR spans and the RECTCLR/KEEPSPR box, zoom by
 * the word form, no priority mask and no probe plotter (called ROWFAST in the notes, 2026-10-23).
 * The earlier loop that carried every probe form is in git history (before 2026-11-20). */
#define R60SPRCODE R60CODE
/* the plotter's per-core reads: under MBAND through the draw context (the master must never
 * read the slave's cached r60_xo nor write its box / pixel count), else the slave statics */
#define XO_ r60_xo
#define RP_ r60_rowpix
#define LB_ r60_last_box
R60SPRCODE static void r60_sprite(const volatile uint16_t *e, unsigned ylo, unsigned yhi,
                               volatile uint32_t *mask, unsigned bank, unsigned mlist)
{
    unsigned bx0 = FB_W + 512u, bx1 = 0, by0 = FB_H, by1 = 0;
    int      top   = e[0] & 0xFF, bot = e[0] >> 8;
    int      xpos  = (int)(e[1] & 0x1FF) - 184 + (int)XO_;
    uint16_t d2    = e[2];
    int      pitch = (int)(signed char)(d2 & 0xFF);
    int      flip  = d2 & 0x100;
    unsigned addr  = e[3];
    const uint16_t *sd = game_sprites + R60_SPR_BANK((e[4] >> 8) & 0xF) * 0x10000u;
    unsigned base  = (unsigned)(R60_BANK_OF(e[4] & 0x3Fu) << 4);   /* FB byte = bank*16 + pen; bank = this palette's 32X bank */
    int      y;
    const uint16_t *pt5; int lim5 = (int)(FB_W + XO_), xo5 = (int)XO_; unsigned npx5 = 0;   /* per sprite, not per row */
    if (!r60_pt_init) r60_pt_build();
    pt5 = r60_pt[flip ? R60_PT_FI : 0u][base >> 4];
    /* ZOOM, as the chip does it (jts16_obj_scan.v:78-80, jts16_obj_draw.v:70-93). Vertical:
     * a 5-bit accumulator adds vzoom (e[5] bits 9:5) each row; its carry doubles the
     * current row's pitch, so a source row is skipped and the sprite shrinks. Horizontal:
     * a 6-bit accumulator starts at (hzoom & 15) << 2 and adds hzoom (bits 4:0) per
     * source pixel; on its carry the pixel is neither drawn nor advanced. */
    unsigned vz = ((unsigned)e[5] >> 5) & 0x1Fu, hz = (unsigned)e[5] & 0x1Fu;
    unsigned vacc = 0, vcarry = 0;
    /* THE HORIZONTAL DROP PATTERN, ONCE A SPRITE (2026-10-15). The 6-bit accumulator
     * restarts at (hz & 15) << 2 on every row and adds hz a source pixel, so whether
     * source pixel k is kept is (((h0 + k * hz) & 63) + hz) < 64: a function of k mod 64
     * alone (the period divides 64). Two 32-bit words hold it; a row reads four bits a
     * source word instead of running the accumulator per pixel. One zoomed logo sprite
     * (vz 9 hz 9, ~93 px) tipped the eye scenes to two-vint frames (sw58 0.77/0.83 ->
     * sw60 0.62/0.67 flips/vint in windows 1000-2000 / 4000-5000). */
    uint32_t keep_lo = 0, keep_hi = 0;
    uint8_t zkn[16];                              /* the pattern as 16 nibbles, once a sprite (was per row inside the row function) */
    if (hz) {
        unsigned k;
        r60_zoom_keep_copy(hz, zkn);
        /* Retain masks for scalar left clipping, other backends and checks.
         * Reverse nibble order keeps every shift constant on the SH-2. */
        for (k = 8u; k; k--) {
            keep_lo = (keep_lo << 4) | zkn[k - 1u];
            keep_hi = (keep_hi << 4) | zkn[k + 7u];
        }
    }

    if (top >= bot || xpos >= (int)(FB_W + XO_))
        return;
    /* ROWFAST (2026-10-23): the row loop below spent ~150 instructions a row on per-SPRITE
     * constants and stack reloads (plotter-audit, sw307 objdump: the band test, the x & 3 /
     * flip / left-clip dispatch at the PLOT5 entry, the bx0/by0/by1 box arithmetic, and
     * R60_ROWSPAN_REC's eight stack words to pack one span word). Here the rows above the
     * band only step the address, the drawn rows are [ys, ye), the flip and the zoom form
     * are chosen once a sprite, the span word is a per-sprite header | y << 24 | the row's end
     * group through a carried pointer, and bx1 is the running maximum clamped once. Every
     * row calls the same row function with the same arguments as the loop below, so it
     * stores the same bytes; the span word and the box are the same by construction, and
     * R60PLOT5CHECK=1 shadows the old per-row formulas and counts disagreements in
     * r60_span_bad (rows + 0x10000 a box). */
    {
        int ys = top > (int)ylo ? top : (int)ylo, ye = bot < (int)yhi ? bot : (int)yhi;
        int xo = (int)XO_, x0 = xpos;
        int xs = x0 < 0 ? 0 : (x0 & ~3), cap = (int)(FB_W + 512u), xmax = 0;
        unsigned sp_full = 0;
        unsigned bk = bank & 1u;
        uint32_t sp_hdr = ((uint32_t)(ks_cur & 63u) << 16) | ((uint32_t)(xs >> 2) << 8);
        uint32_t *spw = &r60_rowspans[bk][r60_rowspan_n[bk]], *sp_end = &r60_rowspans[bk][R60_SSPAN_CAP];
        (void)vcarry;
#define RF_VSTEP() do { vacc += vz; if (vacc & 0x20u) { addr = (unsigned)(addr + pitch); vacc &= 0x1Fu; } } while (0)
#define RF_STEP() do { addr = (unsigned)(addr + pitch); RF_VSTEP(); } while (0)
#define RF_SHADOW(xe, had, w) do { } while (0)
        /* the span and the box of a drawn row that ended at xe (R60_ROWSPAN_REC(xpos, xe), hoisted) */
#define RF_SPAN(xe) do { int xe4_ = ((int)(xe) + 3) & ~3; unsigned had_ = 0; uint32_t w_ = 0; if (xe4_ > cap) xe4_ = cap; \
            if (xe4_ > xs) { had_ = 1; w_ = sp_hdr | ((uint32_t)(unsigned)y << 24) | (uint32_t)(xe4_ >> 2); \
                if (spw < sp_end) *spw++ = w_; else sp_full = 1; } \
            if ((int)(xe) > xmax) xmax = (int)(xe); RF_SHADOW(xe, had_, w_); } while (0)
#define RF_CHECK5() do { } while (0)
#define RF_ROWS5(FN) \
        for (y = ys; y < ye; y++) { \
            volatile uint8_t *row; unsigned xe; \
            RF_STEP(); \
            row = FB_OVR((unsigned)y * FB_W); \
            RF_CHECK5(); \
            xe = FN(sd, addr, x0, row, lim5, xo5, pt5, &npx5); \
            RF_SPAN(xe); \
        }
        for (y = top; y < ys; y++) RF_STEP();      /* above the band: the address steps, nothing is drawn */
        if (ys < ye) {
            if (x0 > xo && (unsigned)x0 < bx0) bx0 = (unsigned)x0; else if (x0 <= xo) bx0 = XO_;
            by0 = (unsigned)ys; by1 = (unsigned)ye;
        }
        if (hz) {
            if (x0 >= xo) {                          /* the word form: the row starts on the canvas */
                unsigned zpx = 0;
                for (y = ys; y < ye; y++) {
                    volatile uint8_t *row; unsigned xe;
                    RF_STEP();
                    row = FB_OVR((unsigned)y * FB_W);
                    xe = flip ? r60_zoom_row_f(sd, addr, x0, row, lim5, pt5, zkn, &zpx)
                              : r60_zoom_row_n(sd, addr, x0, row, lim5, pt5, zkn, &zpx);
                    RF_SPAN(xe);
                }
                RP_ += zpx;
            } else {                                 /* left-clipped: the per-pixel form */
                for (y = ys; y < ye; y++) {
                    volatile uint8_t *row; unsigned xe;
                    RF_STEP();
                    row = FB_OVR((unsigned)y * FB_W);
                    xe = r60_zoom_row_ref(sd, addr, flip ? 1 : 0, x0, row, lim5, xo, base, keep_lo, keep_hi);
                    RF_SPAN(xe);
                }
            }
        } else
        if (flip) RF_ROWS5(r60_plot_row5f) else RF_ROWS5(r60_plot_row5n)
        if (xmax > 0) { unsigned xe2 = (unsigned)xmax > FB_W + XO_ ? FB_W + XO_ : (unsigned)xmax; if (xe2 > bx1) bx1 = xe2; }
        r60_rowspan_n[bk] = (uint16_t)(spw - r60_rowspans[bk]);
        if (sp_full) r60_rowspan_full[bk] = 1;
#undef RF_ROWS5
#undef RF_CHECK5
#undef RF_SPAN
#undef RF_SHADOW
#undef RF_STEP
#undef RF_VSTEP
    }
    RP_ += npx5;
    if (by1 > by0 && bx1 > bx0) { LB_[0] = (uint16_t)bx0; LB_[1] = (uint16_t)bx1; LB_[2] = (uint16_t)by0; LB_[3] = (uint16_t)by1; }
    else { LB_[0] = 0; LB_[1] = 0; LB_[2] = 0; LB_[3] = 0; }
    if (by1 > by0 && bx1 > bx0) {
        volatile uint16_t *rc = mlist ? R60_MRECTS(bank) : R60_RECTS(bank);
        unsigned n = mlist ? R60_MRECTN(bank) : R60_RECTN(bank);
        if (n < 64u) {
            rc[n * 4] = (uint16_t)bx0; rc[n * 4 + 1] = (uint16_t)bx1; rc[n * 4 + 2] = (uint16_t)by0; rc[n * 4 + 3] = (uint16_t)by1;
            if (mlist) R60_MRECTN(bank) = (uint16_t)(n + 1u); else R60_RECTN(bank) = (uint16_t)(n + 1u);
        }
    }
    (void)mask;
}
