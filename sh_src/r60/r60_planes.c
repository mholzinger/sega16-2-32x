/* THE MD PLANES FOR r60 — the slot allocator CARRIED, the walk NEW.
 *
 * The claim/evict loop below is native1 m_main.c:19180-19280 brought across with its
 * state at the addresses it already uses, because it is the most tuned thing in the
 * repo and REBUILD says to keep it. The WALK is new: the old one is woven through
 * cat1code/cat1scr/c1cell_release, the rows-24-27 rowscroll band with its own page set,
 * fgcov and the purple backstop, all of which REBUILD section 5 deletes.
 *
 * The 68K's own consume defines both packet shapes and needs no change:
 *   TYPE 0  (md_main.c:2326-2340)  cnt records of 17 words, slot then 16 words of art;
 *                                  the 68K writes VRAM at slot * 32.
 *   TYPE 1  (md_main.c:2342-2412)  NT_WRAP's seven row records then the hscroll delta
 *                                  tail; nbase 0xC000 plane A, 0xE000 plane B.
 *   palette 48 words at offset 688 -> CRAM entries 16-63, MD lines 1-3.
 */
#include <stdint.h>
#include "mars.h"
#include "sdram_map.h"
#include "game_cfg.h"
#include "r60_tiles.h"
#include "r60_plane_rows.h"
volatile unsigned r60_pr_stats[4]; /* visible rows, resolved segments, invalid segments, cells */
#include "r60_tile_batches.h"

#define R60CODE __attribute__((section(".ramtext")))
/* R60COLD (2026-10-23): the master's once-a-build art fit and the hold fill. In .ramtext on the
 * line; under R60ZOOMFAST they run from cart so the slave's zoom row functions fit the slot
 * (.ramtext ended 20 bytes under its cap on sw307). They cost the master ~4 lines a build on
 * ares; the master idles 150-200 lines a vint. */
#define R60COLD
#define R60FITCODE   /* probe builds: the phase timers need .ramtext room; the master's fit runs from cart.
                      * 2026-10-23: under R60ZOOMFAST too (the zoom row functions take the room), see R60COLD */
/* R60ARTCODE (2026-10-24): the master's per-slot art copy and its tail. Cart under R60ROWFAST /
 * R60PUNCH2, whose slave loops take the .ramtext room (720 bytes over with both); the master idles
 * 150-200 lines a vint on the line (START-HERE MASTER BUDGET). */
#define R60ARTCODE __attribute__((noinline))
#define R60_YIELD() ((void)0)
extern unsigned r60_unlined;                     /* sw276: defined beside r60_plan_soft below */
#define R60WALKCODE R60CODE
#define R60PHWALKCODE  /* and the bars' timers need two more small master helpers out (sw264ph) */

#define NSETS          128u
#define MD_NWAYS       8u
#define MD_SLOTS       (NSETS * MD_NWAYS)        /* 1024 */
/* THE BLANK IS TILE 0, NOT 1023. The name table writes entry 0 for an empty cell and
 * plane A's table is all zeros, so MD tile 0 is what every empty cell and the whole of
 * plane A show. With slot 0 claimable it held art (measured: 64 non-zero nibbles) and
 * plane A painted that tile over the entire screen in palette line 0, in front of plane
 * B: the planes were loaded, coloured and invisible. Slot 0 is reserved and zeroed. */
#define MD_BLANK_SLOT  0u
#define md_tag         ((uint32_t *)0x0603B400)  /* [1024] longs  -- carried addresses */
#define md_ref         ((uint8_t  *)0x0603B000)  /* [1024] bytes */
#define R60_DISPHOLD_W (*(volatile uint16_t *)0x26028FE0u)   /* the master's display-gate hold (r60_main.c R60_DISPHOLD) */
static inline uint16_t r60_frt_p(void)
{
    uint8_t h = SH2_FRT_FRCH, l = SH2_FRT_FRCL;
    return (uint16_t)((h << 8) | l);
}
#define md_dirty       ((volatile uint32_t *)0x06028EC0)  /* [32] longs; DIAG2 ends at
                                                           * 0x28EC0, do not grow it */
/* THE SLOT KEY IS (PEN MAP, PLANE, CODE). Sets with the same line and the same
 * pixel-to-pen map bake identical art (the title's ten letter sets share one map), so
 * r60_mapid[cset] names the first set with that (line, map) and the key carries it. The
 * plane bit is in the key AND the hash: hashing the code alone put a tile's FG and BG
 * variants in one set and that collision was the whole demo defect (LESSONS.md:3404-3420,
 * old fix m_main.c:3563). The cache is flushed when the plan moves a set. */
#define MD_KEY(code, cset, bg) (((uint32_t)r60_mapid[cset] << 16) | ((bg) << 15) | (code))
#define MD_SET(code, cset, bg) ((((code) ^ ((code) >> 7) ^ ((unsigned)r60_mapid[cset] << 1) ^ ((bg) ? 0x2Bu : 0u))) & (NSETS - 1u))
#define MD_MARK(sl)    (md_dirty[(sl) >> 5] |= 1u << ((sl) & 31u))
/* PINS (2026-10-15): how many shadow cells name each slot. A slot a cell on the table
 * still names is never evicted, so no cell ever shows another tile's art: at forty art
 * records a window the demo cut read 22 stale cells (sw63 census) where twenty read 0,
 * the evictions of a sweep's own slots. Off-screen rows release their cells when the
 * walk skips them, so a scroll cannot pin the cache with rows nobody draws. */
static uint8_t md_pin[MD_SLOTS];
/* THE SOLID FALLBACK (sw155, 2026-10-17). A BG cell whose art cannot ship this window used to
 * name the blank tile, and the blank over the black backdrop is a BLACK CELL where the arcade
 * draws the set's colour 0 (scr2 is opaque). At the title cut the arcade shows flat 0a60 for
 * thirty frames while the logo's 622 tiles are invisible under an all-blue palette; we showed
 * black blocks for the ~16 windows the art took (Mike's items 1/2/10). The last eight slots
 * (set 127, 1016..1023) hold SOLID tiles, one per (line, pen) in use, pen = the set's
 * colour-0 pen, so an unshipped BG cell is the colour it will mostly be. A stale cell is kept
 * only when it is the SAME tile on the same line (a re-bake); any other stale is garbage.
 * One new solid a window (its record is reserved in the packet); the rest blank until next. */
#define R60_SOLID0     (MD_SLOTS - 8u)           /* 1016: set 127's eight ways */
#define R60_NSOLID     8u
static uint8_t  r60_solid_lp[R60_NSOLID];        /* (line - 1) << 4 | pen, 0 = free */
static uint16_t r60_solid_pin[R60_NSOLID];       /* cells naming each solid (16-bit: a cut names hundreds) */
static unsigned r60_solid_ship, r60_solid_new;   /* the solid assigned this window (+1), 0 = none */
volatile unsigned r60_solid_stats[4];            /* [0] cells sent solid [1] solids assigned [2] refused [3] stale kept */
#define MD_UNPIN(sl)   do { if ((sl) >= R60_SOLID0) { if (r60_solid_pin[(sl) - R60_SOLID0]) r60_solid_pin[(sl) - R60_SOLID0]--; } else if ((sl) && md_pin[(sl)]) md_pin[(sl)]--; } while (0)
#define MD_PIN(sl)     do { if ((sl) >= R60_SOLID0) r60_solid_pin[(sl) - R60_SOLID0]++; else if (sl) md_pin[(sl)]++; } while (0)
static void r60_solid_reset(void)
{
    unsigned i;
    for (i = 0; i < R60_NSOLID; i++) { md_tag[R60_SOLID0 + i] = 0xFFFFFFFEu; md_pin[R60_SOLID0 + i] = 1; r60_solid_lp[i] = 0; r60_solid_pin[i] = 0; }
    r60_solid_new = 0;
}
/* the solid slot for pen `pen` of line `line` (1..4): an existing one, else a free or
 * unreferenced one (assigned and shipped this window), else 0 = blank */
static unsigned r60_solid_get(unsigned line, unsigned pen)
{
    unsigned i, key;
    if (!pen || !line) return 0;
    key = ((line - 1u) << 4) | pen;
    for (i = 0; i < R60_NSOLID; i++) if (r60_solid_lp[i] == key) return R60_SOLID0 + i;
    if (r60_solid_new) { r60_solid_stats[2]++; return 0; }
    for (i = 0; i < R60_NSOLID; i++)
        if (!r60_solid_lp[i] || !r60_solid_pin[i]) {
            r60_solid_lp[i] = (uint8_t)key; r60_solid_pin[i] = 0;
            r60_solid_new = i + 1u; r60_solid_stats[1]++;
            return R60_SOLID0 + i;
        }
    r60_solid_stats[2]++;
    return 0;
}
/* a stale cell is worth keeping only when it is the same art: same line, same code, same map */
extern uint8_t r60_mapid[NSETS];
R60PHWALKCODE static unsigned r60_stale_same(uint16_t cell, unsigned line, unsigned code, unsigned cset)
{
    unsigned os = cell & 0x3FFu;
    uint32_t tg;
    if (!os || os >= R60_SOLID0 || ((cell >> 13) & 3u) != line - 1u) return 0;
    tg = md_tag[os];
    return tg < 0xFFFFFFFEu && (tg & 0x3FFFu) == code && ((tg >> 16) & 0x7Fu) == r60_mapid[cset];
}

#define TILEMAP_U      ((const volatile uint16_t *)SDRAM_TILEMAP_U)  /* 13 pages x 0x800 w */
#define TEXT_U         ((const volatile uint16_t *)SDRAM_TEXT_U)     /* S16 text RAM, the port's copy */
#define PAL_SH         ((const volatile uint16_t *)SDRAM_PAL_SH)
#define R60_DIAG       ((volatile uint32_t *)0x26028E40u)
#define R60_MDHOLD     (*(volatile uint16_t *)0x26028FE2u)   /* the display gate's hold for the MD (packet bit 13); the slave's word is 0x26028FE0 */
#define R60_DIAG2      ((volatile uint32_t *)0x26028E80u)
extern unsigned r60_artcap;

/* THE PEN PACK, the old renderer's rule made static (m_main.c:622-633, 3855-3917): four
 * MD lines of fifteen pens, pen 0 reserved and never drawn, the backdrop black on purpose
 * (md_main.c:2287-2291). A set lands whole on one line; each of its colours shares an
 * exact match already on the line, else takes a free pen, else the nearest colour
 * (DIAG2[8] counts those). Colour 0 is a real pen for a set the BACKGROUND uses, because
 * the arcade draws scr2 opaque (MAME segas16b_v.cpp:46-47); for an FG-only set pixel 0
 * is transparent and claims nothing (m_main.c:4059, "set 76 pixel 0 is literal magenta").
 * One backdrop cannot carry colour 0: level 1 has six index-0 colours (commit baa33165).
 * Colours are quantised by ROUNDING (+2 >> 2, clamp 7; m_main.c:3595-3602): truncation
 * drew the stage-1 sky's 5/6 checker at 4x contrast and darkened everything.
 * Pen COLOURS re-send from live PAL_SH through the owning (set, pixel) every window, so
 * fades track; the grouping is static between plans. */
#define R60_LINES      4u
static uint16_t r60_lc[R60_LINES * 16];          /* quantised 9-bit colour a pen holds, FFFF free */
static uint8_t  r60_pown_s[R60_LINES * 16];      /* owning set and pixel: the live colour source */
static uint8_t  r60_pown_p[R60_LINES * 16];
uint8_t  r60_smap[NSETS * 8];             /* pixel -> pen, 0 = unmapped */
uint8_t  r60_set_line[NSETS];             /* cset -> 1..4, 0 = not resident */
uint8_t  r60_mapid[NSETS];                /* cset -> first set with the same (line, map) */
uint8_t  r60_set_bg[NSETS];               /* the BG uses the set: colour 0 is a pen */
#ifdef R60_TILE_GENERATED
#include "r60_tile_generated.h"
#endif
static uint16_t r60_nt_shadow[2][2048];          /* what the MD name tables hold, per plane */
static uint8_t  r60_rel_wc[2][32];               /* (wc0 & 63) + 1 at each row's last off-screen release, 0 = none */
#define R60_NT_RELEASED 0x0400u                  /* shadow of an off-screen cell whose pin was dropped: bit 10 is no slot (< 1024) and no attribute */
static uint16_t r60_nt_prev[2][2048];              /* the cell each shadow entry held before this window's walk: a cell whose new art did not ship keeps it (stale, not black) */
static uint32_t md_reused[MD_SLOTS / 32 + 1];       /* slots re-tagged since the last plan: a stale cell naming one goes blank (sw147: garbage mid-roll) */
#define R60_STALE_OK(cell) (!((md_reused[((cell) & 0x3FFu) >> 5] >> ((cell) & 31u)) & 1u))

/* cart-resident since sw243: .ramtext is full and this is cold */ static uint16_t r60_quant(uint16_t v)
{
    unsigned r = (((v & 0xFu) << 1) | ((v >> 12) & 1u)) + 2u;
    unsigned g = ((((v >> 4) & 0xFu) << 1) | ((v >> 13) & 1u)) + 2u;
    unsigned b = ((((v >> 8) & 0xFu) << 1) | ((v >> 14) & 1u)) + 2u;
    r >>= 2; g >>= 2; b >>= 2;
    if (r > 7u) r = 7u;
    if (g > 7u) g = 7u;
    if (b > 7u) b = 7u;
    return (uint16_t)((b << 6) | (g << 3) | r);
}

/* ONE PEN for colour q on line l, for set s pixel p: share an exact match, else a free
 * pen, else the nearest. */
/* PENS PER COLOUR INDEX (2026-10-16/17). A palette write must be a CRAM write, not new art:
 * a set's pixel p owns a pen of its own, shared across sets only with an IDENTICAL set at the
 * same index (recoloured together). Under pressure (a line cannot fit the set's indices) the
 * set falls back to the deduping pack (r60_set_mode 0) and behaves as the old line did. */
static uint8_t  r60_set_mode[NSETS];             /* 1 = per-index pens, 0 = deduped (pressure) */
static unsigned r60_claim_mode;                  /* the mode the claims below use */
volatile unsigned r60_pen_stats[8];
volatile unsigned r60_pen_dbg[12];
/* r60_pen_stats: [0] calls [1] in-place recolours [2] splits [3] moves [4] pens with >4 owners
 * [5] disagree-unsettled [6] degraded sets re-packed [7] idle pens freed */
R60CODE static unsigned r60_sets_identical(unsigned s, unsigned t)
{
    unsigned k;
    if (s == t) return 1u;
    for (k = 0; k < 8u; k++) if (r60_quant(PAL_SH[s * 8u + k]) != r60_quant(PAL_SH[t * 8u + k])) return 0;
    return 1u;
}
/* STABILITY PER (SET, PIXEL) (2026-10-25, the face's orange field). The deduping pack folds
 * equal colours onto one pen, and the pen's colour follows ONE owner. A set whose palette cycles
 * some pixels and holds others (set 20, the face's flames: pixels 2-5 run a 16-frame wave through
 * 305F..30BF and red, pixels 6-7 hold the red field 100F, sw321 f900-1090) packed pixels 5-7 onto
 * one pen whenever pixel 5 was red at pack time, pixel 5 drove the pen, and the field went orange
 * a quarter of every cycle (f1066-1114). Stability was tracked per SET, and set 20 never settles,
 * so the recolour pass never split them. Tracked here for all 1024 (set, pixel) entries every
 * window, resident or not, so a set packs with its history: r60_pix_chg is the window of the
 * pixel's last QUANTISED change (a raw change that quantises the same is no change). */
static uint32_t r60_pal_prev[NSETS * 4u];        /* PAL_SH as longs at the last track */
static uint8_t  r60_pix_chg[NSETS * 8u];         /* (uint8) window of the last change; kept within 128 + 64 of now */
static uint8_t  r60_pix_win;
#define R60_PIX_AGE(s, p)  ((uint8_t)(r60_pix_win - r60_pix_chg[(s) * 8u + (p)]))
#ifndef R60_PIX_SETTLE
#define R60_PIX_SETTLE 32u                       /* windows: R60_SETTLE's 8 recolour passes, one every 4th window */
#endif
#define R60_PIX_SETTLED(s, p) (R60_PIX_AGE(s, p) >= R60_PIX_SETTLE)
__attribute__((noinline)) void r60_pix_track(void)   /* cart; the master, once a window, before the recolour pass */
{
    const volatile uint32_t *pl = (const volatile uint32_t *)PAL_SH;
    uint8_t w = ++r60_pix_win;
    unsigned i;
    for (i = 0; i < NSETS * 4u; i++) {
        uint32_t v = pl[i], o = r60_pal_prev[i];
        if (v == o) continue;
        r60_pal_prev[i] = v;
        if (r60_quant((uint16_t)(v >> 16)) != r60_quant((uint16_t)(o >> 16))) r60_pix_chg[i * 2u] = w;
        if (r60_quant((uint16_t)v) != r60_quant((uint16_t)o)) r60_pix_chg[i * 2u + 1u] = w;
    }
    if (!(w & 63u))                              /* clamp: an age stays readable across the 8-bit wrap */
        for (i = 0; i < NSETS * 8u; i++) if ((uint8_t)(w - r60_pix_chg[i]) > 128u) r60_pix_chg[i] = (uint8_t)(w - 128u);
}
/* sets packed with a nearest-colour fallback: re-packed once stale sets are evicted (r60_repair_degraded) */
static uint8_t r60_set_degraded[NSETS];
static uint32_t r60_row_baked[NSETS];            /* per map id: the pen row its slots were baked with (r60_map_sync) */
/* ONE PEN for colour q on line l, for set s pixel p: share an exact match, else a free pen,
 * else the nearest (counted in R60_DIAG[10]). An exact match whose owner is of the other
 * stability class (one settled, one cycling) is shared only when no pen is free: a steady
 * pixel never rides a cycling one's pen while the line has room. */
/* Equal MD quantisations need not survive the game's palette transforms:
 * S16 2C74/4B73 both quantise to 1A2 but Neff's grayscale gives 16D/124.
 * Keep their source identities while space allows instead of rebaking tiles. */
#define R60_RAW_SAME(s,p,t,k) ((PAL_SH[(s)*8u+(p)] & 0x7FFFu) == (PAL_SH[(t)*8u+(k)] & 0x7FFFu))
static unsigned r60_claim_pen(unsigned l, uint16_t q, unsigned s, unsigned p)
{
    unsigned pen, freepen = 0, best = 0, bd = 0xFFFFu, xpen = 0, mine = R60_PIX_SETTLED(s, p);
    for (pen = 1; pen < 16u; pen++) {
        uint16_t c = r60_lc[l * 16u + pen];
        if (c == q) {
            if (mine == R60_PIX_SETTLED(r60_pown_s[l * 16u + pen], r60_pown_p[l * 16u + pen]) && R60_RAW_SAME(s,p,r60_pown_s[l * 16u + pen],r60_pown_p[l * 16u + pen])) return pen;
            if (!xpen) xpen = pen;               /* another source/class: only if nothing is free */
            continue;
        }
        if (c == 0xFFFFu) { if (!freepen) freepen = pen; continue; }
        {
            int dr = (int)(c & 7u) - (int)(q & 7u);
            int dg = (int)((c >> 3) & 7u) - (int)((q >> 3) & 7u);
            int db = (int)((c >> 6) & 7u) - (int)((q >> 6) & 7u);
            unsigned d = (unsigned)(dr * dr + dg * dg + db * db);
            if (d < bd) { bd = d; best = pen; }
        }
    }
    if (freepen) {
        r60_lc[l * 16u + freepen] = q;
        r60_pown_s[l * 16u + freepen] = (uint8_t)s;
        r60_pown_p[l * 16u + freepen] = (uint8_t)p;
        return freepen;
    }
    if (xpen) return xpen;                       /* full: a quantised match beats the nearest */
    R60_DIAG[10]++;                              /* nearest-colour fallbacks (low 16) */
    r60_set_degraded[s] = 1u;
    return best ? best : 1u;
}
/* A PEN FOR A PIXEL SPLIT OFF A SHARED PEN. A settled pixel: an exact colour whose owner is
 * settled, else a free pen, else the nearest (stable: next pass the nearest is the pen it is on).
 * A cycling pixel: a free pen only, its own for good; a nearest pen would change with every step
 * of its cycle and re-key the set each pass (sw126's churn). 0 = stay. */
__attribute__((noinline)) static unsigned r60_claim_split(unsigned l, uint16_t q, unsigned s, unsigned p)
{
    unsigned pen, freepen = 0, best = 0, bd = 0xFFFFu, mine = R60_PIX_SETTLED(s, p);
    for (pen = 1; pen < 16u; pen++) {
        uint16_t c = r60_lc[l * 16u + pen];
        if (c == 0xFFFFu) { if (!freepen) freepen = pen; continue; }
        if (c == q && mine && R60_PIX_SETTLED(r60_pown_s[l * 16u + pen], r60_pown_p[l * 16u + pen]) && R60_RAW_SAME(s,p,r60_pown_s[l * 16u + pen],r60_pown_p[l * 16u + pen])) return pen;
        {
            int dr = (int)(c & 7u) - (int)(q & 7u);
            int dg = (int)((c >> 3) & 7u) - (int)((q >> 3) & 7u);
            int db = (int)((c >> 6) & 7u) - (int)((q >> 6) & 7u);
            unsigned d = (unsigned)(dr * dr + dg * dg + db * db);
            if (d < bd) { bd = d; best = pen; }
        }
    }
    if (freepen) {
        r60_lc[l * 16u + freepen] = q;
        r60_pown_s[l * 16u + freepen] = (uint8_t)s;
        r60_pown_p[l * 16u + freepen] = (uint8_t)p;
        return freepen;
    }
    return mine ? best : 0u;
}

/* the pens set s would need on line l: deduped (equal colours collapse, any equal pen on the
 * line counts) or per index (a pen per index unless an identical set already owns one) */
static unsigned r60_pens_needed(unsigned l, const uint16_t *qc, unsigned mask, unsigned s, unsigned idx)
{
    unsigned need = 0, p, k, pen;
    (void)s; (void)idx;
    for (p = 0; p < 8u; p++) {
        unsigned seen = 0;
        if (!(mask & (1u << p))) continue;
        for (k = 0; k < p; k++) if ((mask & (1u << k)) && qc[k] == qc[p] && R60_RAW_SAME(s,p,s,k)) { seen = 1; break; }
        if (seen) continue;
        for (pen = 1; pen < 16u; pen++) if (r60_lc[l * 16u + pen] == qc[p] && R60_RAW_SAME(s,p,r60_pown_s[l * 16u + pen],r60_pown_p[l * 16u + pen])) { seen = 1; break; }
        if (!seen) need++;
    }
    return need;
}

/* A SET'S LINE, on demand: the line needing the fewest new pens that has them, else the
 * line with the most free pens (the rest go nearest). Packing only ADDS pens, so a set
 * that appears mid-scene costs no flush; the plan every 32 windows re-packs by cell count
 * and flushes only when a resident set would move. force < R60_LINES tries that line only
 * (a resident set under the plan) and returns 0 when it does not fit. */
/* IDENTITY PENS (sw165, 2026-10-17). The title logo is ten colour sets (37-46) that stay IDENTICAL
 * through the whole title (MAME palette RAM at 240/280/300/320/400) and arrive at the cut as a flat
 * provisional palette (three colours). The deduping pack folded their seven indices onto two pens
 * owned by whichever set claimed first, so the fade-in and the red flip could only be drawn by
 * re-baking 622 tiles (the "logo roll", ~30 frames). A set that arrives with a PROVISIONAL palette
 * (<= 3 distinct colours), display up, gets a pen PER INDEX owned by itself; sets identical to it
 * that arrive within the next windows (a run of set numbers, |s - owner| <= 15) share its map. Their
 * recolours are CRAM writes. The plan restores identity sets' pens before packing the rest; a
 * member whose colours leave the owner's drops out and re-packs deduped (its cells re-bake). */
static uint8_t  r60_set_id[NSETS];               /* 0 none, else 1 + the family's owner set */
static unsigned r60_id_open, r60_id_openwin;     /* the family open for joining (1 + owner), windows left */
volatile unsigned r60_id_stats[4];               /* [0] families [1] members joined [2] refused (pens) [3] splits */
static unsigned r60_pack_identity(unsigned s, unsigned bg, const uint16_t *qc, unsigned mask)
{
    unsigned p, k, distinct = 0, need = 0, l, bestl = R60_LINES, bestfree = 0;
    uint16_t seen[8];
    /* A presentation hold on a live picture replacement still needs identity
     * pens: the logo's provisional blue palette must fade without rebaking it. */
    extern unsigned r60_bulk_hold;
    /* Altered Beast's bank-2 crystal picture fades four identical colour sets
     * from one flat colour. Preserve its pixel indices while the blanked scene
     * is packed too: merging those indices requires hundreds of tile rebakes
     * during a short fade, leaving horizontal holes in the portrait. */
    if (R60_DISPHOLD_W && !r60_bulk_hold && r60_tile_bank1() != 2u) return 0;
    for (p = 0; p < 8u; p++) {
        if (!(mask & (1u << p))) continue;
        need++;
        for (k = 0; k < distinct; k++) if (seen[k] == qc[p]) break;
        if (k == distinct) seen[distinct++] = qc[p];
    }
    if (distinct > 3u) return 0;
    if (r60_id_open) {                           /* join the open family when identical to its owner now */
        unsigned o = r60_id_open - 1u, same = 1;
        if (r60_set_line[o] && (s > o ? s - o : o - s) <= 15u) {
            for (p = 0; p < 8u && same; p++) if ((mask & (1u << p)) && r60_smap[o * 8u + p] && r60_quant(PAL_SH[o * 8u + p]) != qc[p]) same = 0;
            if (same) {
                unsigned ln = r60_set_line[o] - 1u;
                for (p = 0; p < 8u; p++) {
                    if (!(mask & (1u << p))) { r60_smap[s * 8u + p] = 0; continue; }
                    r60_smap[s * 8u + p] = r60_smap[o * 8u + p] ? r60_smap[o * 8u + p] : (uint8_t)r60_claim_pen(ln, qc[p], s, p);
                }
                r60_set_line[s] = r60_set_line[o]; r60_set_bg[s] = (uint8_t)bg; r60_mapid[s] = r60_mapid[o];
                r60_set_id[s] = (uint8_t)r60_id_open; r60_id_stats[1]++;
                return r60_set_line[s];
            }
        }
    }
    for (l = 0; l < R60_LINES; l++) {            /* a new family: the line with the most free pens, if it has enough */
        unsigned nfree = 0, pen;
        for (pen = 1; pen < 16u; pen++) if (r60_lc[l * 16u + pen] == 0xFFFFu) nfree++;
        if (nfree >= need && nfree > bestfree) { bestfree = nfree; bestl = l; }
    }
    if (bestl == R60_LINES) { r60_id_stats[2]++; return 0; }
    for (p = 0; p < 8u; p++) {
        unsigned pen;
        if (!(mask & (1u << p))) { r60_smap[s * 8u + p] = 0; continue; }
        for (pen = 1; pen < 16u && r60_lc[bestl * 16u + pen] != 0xFFFFu; pen++) ;
        r60_lc[bestl * 16u + pen] = qc[p]; r60_pown_s[bestl * 16u + pen] = (uint8_t)s; r60_pown_p[bestl * 16u + pen] = (uint8_t)p;
        r60_smap[s * 8u + p] = (uint8_t)pen;
    }
    r60_set_line[s] = (uint8_t)(bestl + 1u); r60_set_bg[s] = (uint8_t)bg; r60_mapid[s] = (uint8_t)s;
    r60_set_id[s] = (uint8_t)(s + 1u); r60_id_open = s + 1u; r60_id_openwin = 8u; r60_id_stats[0]++;
    return bestl + 1u;
}
static unsigned r60_pack_set_on(unsigned s, unsigned bg, unsigned force)
{
    uint16_t qc[8];
    unsigned mask = bg ? 0xFFu : 0xFEu, p, l, bestl = 0, bestneed = 99u, bestfree = 0, idx = 0;
    for (p = 0; p < 8u; p++) qc[p] = r60_quant(PAL_SH[s * 8u + p]);
    r60_set_degraded[s] = 0;                     /* r60_claim_pen marks it again on a nearest fallback */
    if (force >= R60_LINES) { unsigned r = r60_pack_identity(s, bg, qc, mask); if (r) return r; }
    bestl = 0; bestneed = 99u; bestfree = 0;
    for (l = 0; l < R60_LINES; l++) {
        unsigned need, nfree = 0, pen;
        if (force < R60_LINES && l != force) continue;
        for (pen = 1; pen < 16u; pen++) if (r60_lc[l * 16u + pen] == 0xFFFFu) nfree++;
        need = r60_pens_needed(l, qc, mask, s, idx);
        if (need <= nfree) { if (need < bestneed || (need == bestneed && nfree > bestfree)) { bestneed = need; bestl = l; bestfree = nfree; } }
        else if (bestneed == 99u && nfree >= bestfree) { bestl = l; bestfree = nfree; }
    }
    (void)force;
    for (p = 0; p < 8u; p++)
        r60_smap[s * 8u + p] = (mask & (1u << p)) ? (uint8_t)r60_claim_pen(bestl, qc[p], s, p) : 0u;
    r60_set_line[s] = (uint8_t)(bestl + 1u);
    r60_set_bg[s] = (uint8_t)bg;
    {   /* the map id: the first set with this line and map */
        unsigned t;
        r60_mapid[s] = (uint8_t)s;
        for (t = 0; t < s; t++) {
            if (r60_set_line[t] != r60_set_line[s]) continue;
            for (p = 0; p < 8u; p++) if (r60_smap[t * 8u + p] != r60_smap[s * 8u + p]) break;
            if (p == 8u) { r60_mapid[s] = r60_mapid[t]; break; }
        }
    }
    return bestl + 1u;
}
static unsigned r60_pack_set(unsigned s, unsigned bg) { return r60_pack_set_on(s, bg, R60_LINES); }

#define R60_DROPSTALE 1
uint8_t r60_set_stale[NSETS];                    /* resident but on no page at the last plan; cleared when the walk uses it */
static unsigned r60_stale_any;
static void r60_drop_stale(void);
/* would set s fit some line with no nearest-colour fallback (the deduping count)? */
static unsigned r60_set_fits(unsigned s, unsigned bg)
{
    uint16_t qc[8];
    uint8_t nfree[R60_LINES];
    unsigned mask = bg ? 0xFFu : 0xFEu, p, l, pen;
    for (l = 0; l < R60_LINES; l++) {            /* eight free pens on a line fit any set: the common case, no quantising */
        nfree[l] = 0;
        for (pen = 1; pen < 16u; pen++) if (r60_lc[l * 16u + pen] == 0xFFFFu) nfree[l]++;
        if (nfree[l] >= 8u) return 1u;
    }
    for (p = 0; p < 8u; p++) qc[p] = r60_quant(PAL_SH[s * 8u + p]);
    for (l = 0; l < R60_LINES; l++)
        if (r60_pens_needed(l, qc, mask, s, 0u) <= nfree[l]) return 1u;
    return 0u;
}
void r60_map_sync(void);
void r60_line_plan(void);
#define R60_MAP_SYNC() r60_map_sync()
/* LIVE-SCREEN PLAN MAINTENANCE, SPREAD OVER ONE 32-WINDOW ROTATION.
 *
 * A soft r60_line_plan() could never publish its trial packing: if it differed,
 * the live-screen guard refused it, and if it did not, the routine restored the
 * saved packing.  Its useful side effects were only to mark colour sets which
 * had left every selected page, retire dead identity families, and age out the
 * name-table slot-reuse guard.  Doing the complete page census in one window
 * made the following game tick miss a vblank every 32 packets.
 *
 * Scan one tilemap row per ordinary window instead.  A selector change restarts
 * the sweep, so a completed bitmap always describes one stable pair of planes.
 * Visible sets remain protected independently by r60_line_for(), which clears
 * their stale bit on every use.  Hard plans behind a display hold still use the
 * full weighted census and are not changed by this maintenance path. */
__attribute__((noinline, section(".r60workerprobe")))
static void r60_soft_plan_step(unsigned reset)
{
    static uint32_t seen[4], selectors;
    static unsigned row;
    uint32_t now;
    unsigned page, q;

    if (reset) { row = 0; selectors = 0xFFFFFFFFu; return; }
    now = ((uint32_t)TEXT_U[0x740u] << 16) | TEXT_U[0x741u];
    if (row == 0u || now != selectors) {
        for (q = 0; q < 4u; q++) seen[q] = 0u;
        selectors = now;
        row = 0u;
    }
    for (page = 0; page < 13u; page++) {
        const volatile uint32_t *p;
        uint32_t mask = 0u, s = selectors;
        for (q = 0; q < 8u; q++, s >>= 4)
            if ((s & 0xFu) == page) { mask = 1u; break; }
        if (!mask) continue;
        p = (const volatile uint32_t *)(TILEMAP_U + page * 0x800u + row * 64u);
        for (q = 0; q < 32u; q++) {
            uint32_t v = p[q];
            unsigned cset;
            if (v >> 16) { cset = (v >> 22) & 0x7Fu; seen[cset >> 5] |= 1u << (cset & 31u); }
            if (v & 0xFFFFu) { cset = (v >> 6) & 0x7Fu; seen[cset >> 5] |= 1u << (cset & 31u); }
        }
    }
    if (++row < 32u) return;
    row = 0u;
    for (q = 0; q < MD_SLOTS / 32u + 1u; q++) md_reused[q] = 0u;
#ifdef R60_DROPSTALE
    r60_stale_any = 0u;
    for (q = 0; q < NSETS; q++) {
        unsigned present = (seen[q >> 5] >> (q & 31u)) & 1u;
        if (r60_set_id[q] && (!r60_set_line[q] || !present)) r60_set_id[q] = 0u;
        r60_set_stale[q] = (uint8_t)(r60_set_line[q] && !present);
        r60_stale_any |= r60_set_stale[q];
    }
#endif
    R60_MAP_SYNC();
}

/* Keep the live-plan cadence out of the master's packed hot-RAM image.  The
 * ordinary path does one small row sweep; full plans still run only behind a
 * hold or when visible cells have remained unlined long enough to demand one. */
__attribute__((noinline, section(".r60workerprobe")))
void r60_plan_schedule(unsigned held, unsigned win)
{
    static unsigned quiet, hard_quiet, hard_wait, hard_last;
    unsigned hard_due;
    extern volatile uint16_t r60_census[8];

    if (hard_quiet) hard_quiet--;
    hard_due = r60_unlined >= 16u && !hard_quiet;
    r60_soft_plan_step(held || quiet || hard_due);
    if (held) {
        if (*(volatile uint32_t *)0x26028FF0u == 1u ||
            (*(volatile uint32_t *)0x26028FF0u == 0u && (win & 3u) == 0u)) {
            uint32_t before = R60_DIAG[0];
            r60_line_plan();
            r60_census[6] += (uint16_t)(R60_DIAG[0] - before);
        }
        quiet = 32u;
    } else if (quiet) {
        quiet--;
    } else if (hard_due) {
        hard_quiet = (hard_last && r60_unlined >= hard_last) ?
            (hard_wait < 256u ? hard_wait * 2u : 256u) : 8u;
        hard_wait = hard_quiet;
        hard_last = r60_unlined;
        r60_line_plan();
        R60_DIAG2[14]++;
    }
    r60_unlined = 0;
}
/* the slow path, cart: a set packs or gains colour 0, then the slots baked on a moved row re-mark */
__attribute__((noinline)) static unsigned r60_line_slow(unsigned cset, unsigned bg)
{
    unsigned line;
    if (r60_set_line[cset]) {                    /* FG-packed set now used on the BG: needs colour 0 */
        unsigned l = r60_set_line[cset] - 1u;
        r60_smap[cset * 8u] = (uint8_t)r60_claim_pen(l, r60_quant(PAL_SH[cset * 8u]), cset, 0u);
        r60_set_bg[cset] = 1u;
        R60_MAP_SYNC();                          /* pixel 0's pen joined the row: the set's slots re-mark, its map id re-derives */
        return r60_set_line[cset];
    }
#ifdef R60_DROPSTALE
    if (r60_stale_any && !r60_set_fits(cset, bg)) r60_drop_stale();   /* evict only under pressure: a stale set's art may come back (the face, f1054) */
#endif
    line = r60_pack_set(cset, bg);
    R60_MAP_SYNC();
    return line;
}
R60PHWALKCODE static unsigned r60_line_for(unsigned cset, unsigned bg)
{
#ifdef R60_DROPSTALE
    r60_set_stale[cset] = 0;                     /* on a page: not stale */
#endif
    if (r60_set_line[cset] && (!bg || r60_set_bg[cset])) return r60_set_line[cset];
    return r60_line_slow(cset, bg);
}

/* THE CLAIM, carried. Primary set, eight ways: a hit refreshes, a free way claims, and
 * a full set evicts the oldest by md_ref. MD_TWO_CHOICE is left out -- measured on the
 * FPGA at 2026-09-25 as costing ~20 lines for four cache lines a hit -- so this is the
 * single-set form the line already ran. */
#define MD_SET2(code, cset, bg) (((((code) * 2654435761u) >> 16) ^ ((unsigned)r60_mapid[cset] * 7u) ^ ((bg) ? 0x55u : 0u)) & (NSETS - 1u))
/* TWO CANDIDATE SETS, AND NEVER EVICT A SLOT USED THIS WINDOW. A slot evicted and
 * re-claimed in the same window leaves the name-table cells written earlier in the
 * window pointing at the new tile until their row comes round again (five windows):
 * the title screen drew its letters as a blue hash of each other's tiles (sw23). With
 * the age-0 refusal a cell goes blank for a window instead; the second set makes that
 * rare. The hit path checks both sets. */
static uint32_t r60_ckey[256]; static uint16_t r60_cslot[256];   /* sw197: recent (key, slot), direct-mapped; a stale entry fails the tag check and costs one compare */
#ifdef R60_TILE_BLOCKCLAIM
/* Exact preferred-slot hits, new claims, occupied hints.  The hint is not a
 * third eviction set: only an empty slot may be claimed through it. */
volatile unsigned r60_block_stats[3];
/* Cart-resident: the recent-key hit above handles the normal hot case.  Return
 * A negative slot marks an exact preferred hit, slot + 1 marks an empty hint,
 * and zero means the preferred slot cannot help this claim.
 * Keeping this arithmetic out of .ramtext protects the renderer's hard slot. */
__attribute__((noinline)) static int r60_block_hint(uint32_t key,
                                                    unsigned code,
                                                    unsigned cset,
                                                    unsigned bg,
                                                    unsigned win,
                                                    unsigned ci)
{
    unsigned hint_set = ((code >> 2) ^ ((unsigned)r60_mapid[cset] << 1) ^
                         (bg ? 0x2Bu : 0u)) & (NSETS - 1u);
    unsigned hint = hint_set * MD_NWAYS + (code & 3u);
    if (!hint || hint >= R60_SOLID0) return 0;
    if (md_tag[hint] == key) {
        md_ref[hint] = (uint8_t)win;
        r60_ckey[ci] = key; r60_cslot[ci] = (uint16_t)hint;
        r60_block_stats[0]++;
        return -(int)hint;
    }
    if (!md_pin[hint] && md_tag[hint] == 0xFFFFFFFFu) return hint + 1u;
    if (md_tag[hint] != 0xFFFFFFFFu) r60_block_stats[2]++;
    return 0;
}
#endif
/* ANY UNPINNED SLOT BEFORE A REFUSAL (2026-10-25). Both candidate sets can be pinned by visible
 * cells while hundreds of slots elsewhere are free to evict: level 1's zombie walls (pur8g f20880,
 * 614 pinned, an FG wall cell refused for 700 frames, set 74's colour-0 purple through it). Cart,
 * cold: it runs only where the claim would refuse, at most eight times a window. The slot is found
 * again through the cell's own shadow and the recent-key cache, not the set probe. */
__attribute__((noinline)) static unsigned r60_claim_any(unsigned win)
{
    static unsigned any_win, any_n;
    unsigned i, best = MD_BLANK_SLOT, bage = 0;
    if (any_win != win) { any_win = win; any_n = 0; }
    if (any_n >= 8u) return MD_BLANK_SLOT;
    any_n++;
    for (i = 1; i < MD_SLOTS; i++) {
        unsigned age;
        if (md_pin[i]) continue;
        if (md_tag[i] == 0xFFFFFFFFu) return i;
        age = (uint8_t)((uint8_t)win - md_ref[i]);
        if (age > bage) { bage = age; best = i; }
    }
    return best;
}
R60CODE static unsigned r60_claim(unsigned code, unsigned cset, unsigned win, unsigned bg)
{
    /* ONE PASS OVER THE 16 WAYS (sw195): hit, first free way, oldest victim, all from one loop.
     * Three passes cost a cut's walk 1-3 vints a window (sw194 census, 1344 new cells a window). */
    uint32_t key = MD_KEY(code, cset, bg);
    unsigned base[2], k, w;
    unsigned victim = MD_BLANK_SLOT, vage = 0, freei = MD_BLANK_SLOT;
#ifdef R60_TILE_BLOCKCLAIM
    int block_hint;
#endif
    /* RECENT-KEY CACHE (sw197): a scene repeats its tiles (sky, ground, walls); the cell that
     * claimed a tile last leaves (key, slot) in a 256-entry direct-mapped table, and the next
     * cell with that tile checks the slot's tag once instead of probing 16 ways. */
    unsigned ci = (code ^ (cset << 3) ^ (bg << 7)) & 255u;
    if (r60_ckey[ci] == key) { unsigned i = r60_cslot[ci]; if (md_tag[i] == key) { md_ref[i] = (uint8_t)win; return i; } }
#ifdef R60_TILE_BLOCKCLAIM
    /* Four consecutive physical codes of one canonical map/plane prefer four
     * consecutive slots.  The key uses r60_mapid, so this remains stable when
     * a palette row is recoloured in place (a generated-pattern id would not). */
    block_hint = r60_block_hint(key, code, cset, bg, win, ci);
    if (block_hint < 0) return (unsigned)-block_hint;
#endif
    base[0] = MD_SET(code, cset, bg) * MD_NWAYS;
    base[1] = MD_SET2(code, cset, bg) * MD_NWAYS;
    for (k = 0; k < 2u; k++)
        for (w = 0; w < MD_NWAYS; w++) {
            unsigned i = base[k] + w;
            uint32_t tg;
            if (i == MD_BLANK_SLOT) continue;
            tg = md_tag[i];
            if (tg == key) { md_ref[i] = (uint8_t)win; r60_ckey[ci] = key; r60_cslot[ci] = (uint16_t)i; return i; }
            if (md_pin[i]) continue;
            if (tg == 0xFFFFFFFFu) { if (freei == MD_BLANK_SLOT) freei = i; }
            else { unsigned age = (uint8_t)((uint8_t)win - md_ref[i]); if (age > vage) { vage = age; victim = i; } }
        }
#ifdef R60_TILE_BLOCKCLAIM
    if (block_hint) {
        freei = (unsigned)block_hint - 1u;
        r60_block_stats[1]++;
    }
#endif
    if (freei != MD_BLANK_SLOT) {
        md_reused[freei >> 5] |= 1u << (freei & 31u);   /* a free way after a flush is a reuse as far as a stale cell is concerned */
        md_tag[freei] = key; md_ref[freei] = (uint8_t)win; MD_MARK(freei);
        r60_ckey[ci] = key; r60_cslot[ci] = (uint16_t)freei;
        return freei;
    }
    if (victim == MD_BLANK_SLOT || vage == 0) {
        victim = r60_claim_any(win);
        if (victim == MD_BLANK_SLOT) { R60_DIAG2[14]++; return MD_BLANK_SLOT; }
    }
    md_reused[victim >> 5] |= 1u << (victim & 31u);   /* a stale cell naming this slot would show the new art: blank it instead */
    md_tag[victim] = key; md_ref[victim] = (uint8_t)win; MD_MARK(victim);
    r60_ckey[ci] = key; r60_cslot[ci] = (uint16_t)victim;
    return victim;
}

/* ONE TILE'S ART, 32 bytes, exactly the conversion native1 m_main.c:12345-12356 does:
 * one byte a pixel in, two pixels a byte out, through the set's pen map. */
R60ARTCODE static void r60_art_pixels(volatile uint16_t *out, unsigned slot)
{
    if (slot>=R60_SOLID0) {
        unsigned pen=r60_solid_lp[slot-R60_SOLID0]&15u, k;
        uint16_t v=(uint16_t)(pen*0x1111u);
        for (k=0;k<16u;k++) out[k]=v;
        return;
    }
#ifdef R60_TILE_GENERATED
    {
        const uint16_t *prepared = r60_tg_pattern(md_tag[slot]);
        if (prepared) {
            unsigned k;
            for (k = 0; k < 16u; k++) out[k] = prepared[k];
            return;
        }
    }
#endif
    r60_tb_pixels(out, (const uint32_t *)r60_tile_pixels(md_tag[slot]),
                  r60_smap+((md_tag[slot]>>16)&0x7Fu)*8u, (md_tag[slot]>>15)&1u);
}

/* THE WALK, new. Plane B, the background: page 0 of the tilemap (the page selects never
 * change -- BG page 0, FG page 7), 64 columns by 32 rows of words, read as the arcade
 * means them: code and cset DO overlap in an S16B tile word and that is not a bug. */

/* ONE PLANE'S SEVEN ROWS, FULL WIDTH. The S16 page is 64 cells wide and so is the MD name
 * table, and the game selects one page for all four quadrants (BG 0x0000, FG 0x7777), so
 * S16 page column c IS MD column c and the MD's own hscroll does the scrolling. Each row
 * record is the 68K's full-row form: hdr bit 15, then 64 cells, one DMA (md_main.c,
 * `if (hdr & 0x8000u)`). Returns the write pointer after the rows. */
/* ONE PLANE'S SEVEN ROWS, PLACED BY WORLD POSITION. The System 16 plane is a 2 x 2
 * arrangement of 64 x 32 pages (128 x 64 cells) chosen by the page-select word (text RAM
 * 0x740 FG / 0x741 BG; nibbles UL, UR, LL, LR per segaic16, pages > 12 blank) and
 * scrolled by xs = (0xC0 - TEXT[0x74C+which]) & 0x3FF, ys = TEXT[0x748+which] & 0x1FF.
 * The title's art sits on page 2 with the camera over the left half (pages 0x1212); a
 * walk pinned to page 0 showed nothing there. World cell (wc, wr) goes to MD cell
 * (wc & 63, wr & 31) and the MD's own scroll, hscroll = -xs, vscroll = ys & 0xFF, places
 * it; only the 42 x 29 visible cells are written, the rest of the table is stale and off
 * screen. Each row record is the 68K's (start, count) span, diffed against a shadow. */
unsigned r60_walk_rows = 7u;                     /* rows a window: 7 with the display up, 14 under the game's blank (sw168) */
/* A fast pan updates the entering edge across every physical row. The steady
 * walk still rotates full visible rows; the short strip avoids waiting a rotation
 * for a newly exposed column (Mike's sw327 captures 897..933, 2026-10-26).
 * Six columns lead the camera and ten overlap its entering edge. The largest
 * row block is 8 + 32 * (2 + 16) = 584 words, below B's palette at word 688. */
static unsigned r60_walk_cols = 42u, r60_pan_strip, r60_bank1;
static int r60_walk_bias[2];
static unsigned r60_sw_active;                   /* a page switch's own two windows: no entering-edge strip for its scroll jump */
__attribute__((noinline)) static void r60_pan_walk(uint16_t ha, uint16_t hb)
{
    static uint16_t prev[2]; static unsigned ready, tail[2];
    static int bias[2];
    unsigned h[2], k, strip = 0;
    h[0] = ha; h[1] = hb;
    for (k = 0; k < 2u; k++) {
        int d = (int)((h[k] - prev[k]) & 0x3FFu);
        if (d > 512) d -= 1024;
        if (R60_DISPHOLD_W) tail[k] = 0;
        else if (ready && (d >= 8 || d <= -8)) { tail[k] = 4u; bias[k] = d > 0 ? -6 : 30; }
        if (r60_sw_active) tail[k] = 0;          /* the jump is a page switch: its walk rewrites the whole screen */
        if (tail[k]) { tail[k]--; strip = 1; }
        prev[k] = h[k];
    }
    ready = 1;
    r60_pan_strip = strip;
    r60_walk_cols = strip ? 16u : 42u;
    r60_walk_bias[0] = strip ? bias[0] : 0;
    r60_walk_bias[1] = strip ? bias[1] : 0;
    if (strip) r60_walk_rows = 32u;
}
R60WALKCODE static volatile uint16_t *r60_walk_plane(volatile uint16_t *pk, unsigned which,
                                                 unsigned row0, unsigned win,
                                                 unsigned *art_slot, unsigned *nslot,
                                                 unsigned cap)
{
    uint16_t psel = TEXT_U[0x740u + which];
    unsigned xs = (0xC0u - TEXT_U[0x74Cu + which]) & 0x3FFu;
    unsigned ys = TEXT_U[0x748u + which] & 0x1FFu;
    unsigned wc0 = xs >> 3, wr0 = ys >> 3;
    unsigned start_col = wc0 + (unsigned)r60_walk_bias[which];
    volatile uint16_t *cells = pk + 8;
    uint16_t *shadow = r60_nt_shadow[which];
    struct r60_pr_view source_view={TILEMAP_U,13u,psel};
    unsigned r, c;
    for (r = 0; r < r60_walk_rows; r++) {
        unsigned mrow = (row0 + r) & 31u;
        R60_YIELD();
        unsigned wr = wr0 + ((mrow - wr0) & 31u);        /* the visible world row on this MD row */
        unsigned firstc = 64u, lastc = 0u;         /* WALK-RELATIVE (2026-11-05): tracked by MD column the span of a
                                                     * window wrapping the 64-column table (the cut at columns 24..65) was
                                                     * min(24.., 0)..1 = the two wrapped cells, and the other 40 waited a
                                                     * window; every scroll past column 22 paid the same */
        /* Scratch holds only this walk's new cells. Emission is either the
         * first..last changed subspan or the full pan strip, so every emitted
         * column has been assigned below, including a wrap at column 63. */
        uint16_t row[64];
        if (((mrow - wr0) & 31u) >= 29u) {              /* MD rows outside the 29 visible: skip */
            for (c = 0; c < 64u; c++) {                 /* and release what they named */
                unsigned os = shadow[mrow * 64u + c] & 0x3FFu;
                if (os) { MD_UNPIN(os); shadow[mrow * 64u + c] = 0u; }
            }
            *cells++ = (uint16_t)(mrow << 8); *cells++ = 0u; continue;
        }
        /* OFF-SCREEN COLUMNS RELEASE TOO (2026-10-25). The 22 table columns outside the 42 walked
         * kept the pins of cells that scrolled off: on level 1 after the gravestones 211 of 879
         * pinned slots were named only by them, every way of both candidate sets of a wall tile was
         * pinned, the claim refused, and the BG cell drew its set's colour 0 as a solid (set 75,
         * 0x0D07 purple) or the FG cell went blank over a BG pen-0 tile (Mike's purple tiles, sw319).
         * The table entry is left as it is, so the shadow says R60_NT_RELEASED, not 0: it equals no real
         * cell and the walk rewrites the entry when the column is walked again, an empty cell included
         * (a shadow of 0 left the old level's FG standing over the face cut's flames, pur1); a span
         * crossing a released entry writes the blank.
         * Once per row per column position, so a static scene pays nothing (the every-window version
         * landed the attract's packets a frame later from f157 and its cuts 1-2 frames later). */
        if (r60_pan_strip) {
            r60_rel_wc[which][mrow] = 0; /* retain pins until their entering strip replaces them */
        } else if (r60_rel_wc[which][mrow] != (uint8_t)((wc0 & 63u) + 1u)) {
            r60_rel_wc[which][mrow] = (uint8_t)((wc0 & 63u) + 1u);
            for (c = 42u; c < 64u; c++) {
                unsigned mc = (wc0 + c) & 63u;
                /* Release from the authoritative shadow. These columns lie outside
                 * the normal walk and its emitted span, so scratch is unnecessary. */
                uint16_t sv = shadow[mrow * 64u + mc];
                if (sv && sv != 0xFFFFu && sv != R60_NT_RELEASED) { MD_UNPIN(sv & 0x3FFu); shadow[mrow * 64u + mc] = R60_NT_RELEASED; }
            }
        }
        r60_pr_stats[0]++; r60_pr_stats[3]+=r60_walk_cols;
        c=0;
        while (c<r60_walk_cols) {
            unsigned count,end;
            const volatile uint16_t *source=r60_pr_segment(&source_view,start_col+c,wr,&count);
            if (count>r60_walk_cols-c) count=r60_walk_cols-c;
            end=c+count; r60_pr_stats[1]++;
            if (!source) r60_pr_stats[2]++;
            for (;c<end;c++) {
            unsigned mcol=(start_col+c)&63u;
            uint16_t w=source?*source++:0u;
            unsigned code = r60_tile_index(w, r60_bank1);
            unsigned cset = ((unsigned)w >> 6) & 0x7Fu;
            unsigned line, slot;
            uint16_t cell = 0u;
            if (w) {
                R60_DIAG2[4]++;
                line = r60_line_for(cset, which);
                if (!line) r60_unlined++;        /* sw276: a set the pack never lined; enough of them schedule a hard plan */
                if (line) {
                    uint16_t sv0 = shadow[mrow * 64u + mcol];
                    unsigned sl0 = sv0 & 0x3FFu;
                    R60_DIAG2[5]++;
                    /* THE SHADOW'S OWN SLOT FIRST (sw195): a cell that has not changed names a slot whose
                     * tag is this very tile; one compare instead of the 16-way claim. Steady scenes are
                     * almost all such cells. */
#define R60_FAST_TOP R60_SOLID0                  /* solid slots carry no tag */
                    if (sv0 != 0xFFFFu && sl0 && sl0 < R60_FAST_TOP && ((sv0 >> 13) & 3u) == line - 1u && md_tag[sl0] == MD_KEY(code, cset, which)) { slot = sl0; md_ref[sl0] = (uint8_t)win; }
                    else
                    slot = r60_claim(code, cset, win, which);
                    if (slot != MD_BLANK_SLOT) {
                        if ((md_dirty[slot >> 5] >> (slot & 31u)) & 1u) {
                            if (*nslot < cap) {
                                md_dirty[slot >> 5] &= ~(1u << (slot & 31u));
                                art_slot[(*nslot)++] = slot;
                            } else {
                                slot = 0x8000u; R60_DIAG2[7]++;   /* art not shipped yet: KEEP the old cell (stale beats black; its slot stays pinned by this cell) */
                            }
                        }
                        if (slot == 0x8000u) {
                            uint16_t sv = shadow[mrow * 64u + mcol];
                            cell = (sv == 0xFFFFu) ? r60_nt_prev[which][mrow * 64u + mcol] : sv;
                            if (cell == 0xFFFFu || cell == R60_NT_RELEASED || !R60_STALE_OK(cell)) cell = 0u;
                            if (cell && r60_stale_same(cell, line, code, cset)) r60_solid_stats[3]++;
                            else {                   /* not the same art: the set's colour 0 on the BG, blank on the FG */
                                cell = 0u;
                                if (which) { unsigned ss = r60_solid_get(line, r60_smap[cset * 8u]); if (ss) { cell = (uint16_t)(((line - 1u) << 13) | ss); r60_solid_stats[0]++; } }
                            }
                        } else
                        cell = (uint16_t)(((line - 1u) << 13) | slot);
                    }
                    else if (which) {            /* claim REFUSED (both sets' ways pinned, the splash's 800 tiles): the set's colour 0 as a
                                                  * solid, not black (sw229: black cell holes in the cast art on the MiSTer, ares refuses 16 there) */
                        unsigned ss = r60_solid_get(line, r60_smap[cset * 8u]);
                        if (ss) { cell = (uint16_t)(((line - 1u) << 13) | ss); r60_solid_stats[1]++; }
                    }
                }
            }
            row[mcol] = cell;
            if (cell != shadow[mrow * 64u + mcol]) { if (c < firstc) firstc = c; lastc = c; }
        }
        }
        if (firstc > lastc) {
            *cells++ = (uint16_t)(mrow << 8);
            *cells++ = 0u;
        } else {
            unsigned first = (start_col + firstc) & 63u;
            unsigned n = r60_pan_strip ? r60_walk_cols : lastc - firstc + 1u;
            if (r60_pan_strip) first = start_col & 63u;
            if (!which) (*(volatile uint16_t *)0x26028FB6u)++;   /* R60_FGGEN: the FG changed (the slave's punched sprites key on it) */
            *cells++ = (uint16_t)((mrow << 8) | first);
            *cells++ = (uint16_t)n;
            for (unsigned j = 0; j < n; j++) {
                c = (first + j) & 63u;
                uint16_t nv = (row[c] == R60_NT_RELEASED) ? 0u : row[c];
                unsigned os = shadow[mrow * 64u + c] & 0x3FFu, ns = nv & 0x3FFu;
                if (os != ns) { MD_UNPIN(os); MD_PIN(ns); }
                if (shadow[mrow * 64u + c] != 0xFFFFu) r60_nt_prev[which][mrow * 64u + c] = shadow[mrow * 64u + c];   /* a flushed shadow keeps the older cell as the stale fallback */
                *cells++ = nv; shadow[mrow * 64u + c] = nv;
            }
        }
    }
    return cells;
}

/* CUT-ART PRELOAD (R60CUTPF, sw249). The demo's transformation cut (the face, then the flames)
 * is a page switch to pages 10 (FG) and 11 (BG), and the game wrote those pages long before:
 * measured on sw248, both pages are byte-identical from frame 600 to the switch at 1054 (127 FG
 * tiles in sets 20/21, 32 BG tiles in set 19), while the demo leaves ~280 of 1024 slots free.
 * The live cut then shipped that art over ten frames after the switch (records at 1054, 1062-1064,
 * 1069) and the face painted in patches. So while an attract demo runs and those pages are not on
 * screen, walk them PF_ROWS rows a window, pack their sets (identity pens first, nothing that is
 * resident moves), claim FREE ways only (never a victim: the level is in view) and ship their art
 * in packet A's spare room. Each preloaded slot is pinned once (r60_pf_pinned) so the demo's own
 * claims cannot evict it; the pins are released after the window in which the switch is walked,
 * by which time the cells naming those slots hold their own pins. The old pipeline did the same on
 * the state word's cut bit (m_main.c CUT_PREFETCH); here the bit leads by two frames only, so the
 * trigger is the scene (attract step 0x0C, demo 1) and the pages' absence. */
#define PF_ROWS 4u
#ifndef R60_PF_FORM
#define R60_PF_FORM 2u                           /* in play, preload the cut pages once the hero holds this many orbs (Makefile R60PFFORM) */
#endif
static uint32_t r60_pf_pinned[MD_SLOTS / 32u];
static unsigned r60_pf_row, r60_pf_npin, r60_pf_cur, r60_pf_hold, r60_pf_clean;
static unsigned r60_pf_cut_ready, r60_pf_cut_saw_owner;
unsigned r60_pf_cut_phase;                        /* 0 play, 1 armed, 2 entering, 3 cut, 4 leaving; publisher scopes atomic back-pressure to this transaction */
static uint16_t r60_pf_ret_sel[2], r60_pf_ret_xs[2], r60_pf_ret_ys[2];   /* the pages and scroll the game returns to after the cut (saved at the switch in) */
unsigned r60_pf_stats[6];                        /* [0] slots preloaded [1] art shipped [2] no free way [3] releases [4] return-page walks [5] cut-page walks */
/* A beast cut is one renderer transaction.  Arm it from the hero's specific
 * transformation state, then use the transformation effect owner only while
 * that transaction is armed.  The retracted prehold treated every mismatch
 * between the generic effect-owner byte and cut pages as a cut; ordinary
 * power-up effects consequently blanked live play on MiSTer. */
__attribute__((noinline)) static unsigned r60_pf_cut_hold(uint32_t pages,
                                                          unsigned active)
{
    unsigned cut = (pages >> 16) == 0xAAAAu || (pages & 0xFFFFu) == 0xBBBBu;
    extern unsigned char WRAM_BASE[];
    const volatile uint8_t *w = (const volatile uint8_t *)WRAM_BASE;
    unsigned owner = w[0x3148u] != 0u;
    unsigned entering = (w[0x6Bu] == 3u && w[0x20u] == 0x15u &&
                         w[0x22u] != 0u && w[0x22u] <= 2u) ||
                        (w[0x46Bu] == 3u && w[0x420u] == 0x15u &&
                         w[0x422u] != 0u && w[0x422u] <= 2u);

    if (!r60_pf_cut_phase && entering) {
        r60_pf_cut_saw_owner = 0u;
        r60_pf_cut_phase = 1u;
    }
    if (r60_pf_cut_phase == 1u) {
        /* State 15 identifies this as a beast cut, but precedes the effect by
         * several presented frames.  Arm at count two; hide once that state
         * finishes, before the first large face sprite can share the level
         * planes.  Waiting for the generic effect owner is one frame late. */
        if (!entering || owner || cut) r60_pf_cut_phase = 2u;
        else return 0u;
    }
    if (r60_pf_cut_phase == 2u) {
        /* An early transformation can finish without ever selecting the
         * face pages. Wait for this effect to take and release ownership.
         * Before that edge a quiet level is also the normal lead-in. */
        if (owner) r60_pf_cut_saw_owner = 1u;
        if (r60_pf_cut_saw_owner && !owner && !cut && !active) {
            r60_pf_cut_ready = 0u;
            /* Use the regular exit so the publisher protects the return
             * packet and the next play packet from an early flip. */
            r60_pf_cut_phase = 4u;
            return 1u;
        }
        if (cut && !active) {
            /* Five renderer windows cover the provisional-pen re-key and its
             * tile uploads.  Releasing earlier exposes blue field cells; the
             * arcade keeps this interval hidden inside the cut as well. */
            if (++r60_pf_cut_ready < 5u) return 1u;
            r60_pf_cut_ready = 0u;
            r60_pf_cut_phase = 3u;
        } else return 1u;
    }
    if (r60_pf_cut_phase == 3u) {
        if (!owner && cut) { r60_pf_cut_phase = 4u; return 1u; }
        return active != 0u;
    }
    if (r60_pf_cut_phase == 4u) {
        if (!cut && !active) r60_pf_cut_phase = 0u;
        else return 1u;
    }
    return 0u;
}
static void r60_pf_release(void)
{
    unsigned i;
    r60_pf_row = 0; r60_pf_clean = 0;
    if (!r60_pf_npin) return;
    for (i = 0; i < MD_SLOTS; i++)
        if ((r60_pf_pinned[i >> 5] >> (i & 31u)) & 1u) { MD_UNPIN(i); }
    for (i = 0; i < MD_SLOTS / 32u; i++) r60_pf_pinned[i] = 0;
    r60_pf_npin = 0; r60_pf_stats[3]++;
}
/* ONE CELL OF A PAGE THAT IS NOT ON SCREEN: find its slot by tag or claim a FREE way (never a
 * victim: the scene in view keeps its art), pin it once, and ship its art if it is dirty and
 * the window has room. */
static unsigned r60_pf_cell(uint16_t w, unsigned which, unsigned win, unsigned *art, unsigned n, unsigned cap)
{
    unsigned code, cset, line, i;
    if (!w) return n;
    code = r60_tile_index(w, r60_bank1); cset = ((unsigned)w >> 6) & 0x7Fu;
    line = r60_line_for(cset, which);
    if (!line) return n;
    /* THE NORMAL CLAIM (2026-11-05): a hit, a free way, or the oldest UNPINNED victim. The first
     * cut only took free ways and left 10 of the level-1 cut's 320 tiles without a slot: the
     * shared ones (the field, the chevron), so the switch's first window sent 40 cells and the
     * rest waited on those tiles' art for four more windows. Every cell on screen pins its slot,
     * so an unpinned victim is off screen and costs one re-ship if it scrolls back in. */
    i = r60_claim(code, cset, win, which);
    if (i == MD_BLANK_SLOT) { r60_pf_stats[2]++; return n; }
    if (((md_dirty[i >> 5] >> (i & 31u)) & 1u) && !((r60_pf_pinned[i >> 5] >> (i & 31u)) & 1u)) r60_pf_stats[0]++;
    md_ref[i] = (uint8_t)win;
    if (!((r60_pf_pinned[i >> 5] >> (i & 31u)) & 1u)) { r60_pf_pinned[i >> 5] |= 1u << (i & 31u); MD_PIN(i); r60_pf_npin++; }
    if (((md_dirty[i >> 5] >> (i & 31u)) & 1u) && n < cap) {
        md_dirty[i >> 5] &= ~(1u << (i & 31u));
        art[n++] = i; r60_pf_stats[1]++;
    }
    return n;
}
/* WHAT TO PRELOAD (2026-11-05, the transformation seam's second half). The target is the
 * page set that is NOT on screen but is about to be:
 *   1 = the cut pages 10/11, while demo 1 runs (attract step 0x0C, as before) or in play once
 *       the hero holds R60_PF_FORM orbs (0xFFC06A; the next orb is the cut). Pages 10/11 are
 *       written at level load (byte-identical at frames 1000, 1500 and inside the cut on the
 *       level-1 tape), so the walk is safe any time; the pins are held only through that
 *       last orb so the level's own claims are not starved (demo 2's pins raised its flicker
 *       32k -> 51k, sw252).
 *   2 = the RETURN pages, while the cut is up: the page select and scroll of the last window
 *       before the switch (r60_pf_ret_*), the 29 visible rows by world position. The cut's
 *       ~85 windows ship no cells, so the level's art evicted by the cut's (35 + 5 + 3
 *       records on the level-1 return, measured) is back before the game switches back.
 * When the target changes the old pins hold three windows (the switch walk claims under
 * them), then everything releases and the new target starts from row 0. */
__attribute__((noinline)) static unsigned r60_pf_step(unsigned win, unsigned *art, unsigned n, unsigned cap)
{
    extern unsigned char WRAM_BASE[];
    const volatile uint8_t *w8 = (const volatile uint8_t *)WRAM_BASE;
    unsigned step = w8[GAME_WRAM_ATTRACT_STEP - SDRAM_WRAM_68K];
    uint16_t fsel = TEXT_U[0x740u], bsel = TEXT_U[0x741u];
    unsigned want = 0, limit, r, which, c;
    if (fsel == 0xAAAAu || bsel == 0xBBBBu) want = 2u;
    else if (step == 0x0Cu || ((w8[0x3028] & 1u) && w8[0x6A] >= (unsigned)(R60_PF_FORM) && w8[0x6A] < 3u)) want = 1u;
    if (want != r60_pf_cur) {
        r60_pf_cur = want; r60_pf_row = 0; r60_pf_clean = 0;
        if (r60_pf_npin) r60_pf_hold = 3u; else r60_pf_release();
    }
    if (r60_pf_hold) { if (--r60_pf_hold == 0u) r60_pf_release(); return n; }
    if (!want) return n;
    limit = (want == 2u) ? 29u : 32u;
    if (r60_pf_row >= limit) {                   /* walked; the pins hold until the switch. SHIP WHAT THE WALK
                                                  * COULD NOT FIT: the last rows' slots stayed dirty (17 of 310 on the
                                                  * level-1 cut, the field tiles among them, so the switch's first
                                                  * window sent 40 cells and kept the rest stale: KEEPSTALE waits for
                                                  * the art). One scan per quiet window until it finds nothing. */
        unsigned i;
        if (r60_pf_clean) return n;
        r60_pf_clean = 1;
        for (i = 1; i < MD_SLOTS; i++)
            if (((r60_pf_pinned[i >> 5] >> (i & 31u)) & 1u) && ((md_dirty[i >> 5] >> (i & 31u)) & 1u)) {
                if (n >= cap) { r60_pf_clean = 0; break; }
                md_dirty[i >> 5] &= ~(1u << (i & 31u)); art[n++] = i; r60_pf_stats[1]++;
            }
        return n;
    }
    for (r = 0; r < PF_ROWS && r60_pf_row < limit; r++, r60_pf_row++)
        for (which = 0; which < 2u; which++) {
            if (want == 1u) {
                const volatile uint16_t *row = TILEMAP_U + (10u + which) * 0x800u + r60_pf_row * 64u;
                for (c = 0; c < 64u; c++) n = r60_pf_cell(row[c], which, win, art, n, cap);
                r60_pf_stats[5]++;
            } else {
                unsigned xs = (0xC0u - r60_pf_ret_xs[which]) & 0x3FFu, ys = r60_pf_ret_ys[which] & 0x1FFu;
                unsigned wc0 = xs >> 3, wr = (ys >> 3) + r60_pf_row;
                for (c = 0; c < 42u; c++) {
                    unsigned wc = wc0 + c;
                    unsigned q = ((wc >> 6) & 1u) | (((wr >> 5) & 1u) << 1);
                    unsigned page = (r60_pf_ret_sel[which] >> (q * 4u)) & 0xFu;
                    uint16_t w = page > 12u ? 0u : TILEMAP_U[page * 0x800u + (wr & 31u) * 64u + (wc & 63u)];
                    n = r60_pf_cell(w, which, win, art, n, cap);
                }
                r60_pf_stats[4]++;
            }
        }
    return n;
}

/* THE ART TAIL: [n] then n inline records (slot|0x4000, 16 art words), the 68K's
 * slim_walk form. The blank tile (slot 0) is re-sent in packet B every window. */
static unsigned r60_art_tail_words;
volatile unsigned r60_tb_stats[8]; /* tails, tiles, DMAs, multi runs, largest run, words saved, bad slots, zero commands */
R60ARTCODE static unsigned r60_art_tail2(volatile uint16_t *cells, const unsigned *art_slot,
                                      unsigned nslot, const unsigned *art2, unsigned n2, unsigned with_blank)
{
    struct r60_tb_set set;
    struct r60_tb_iter iter;
    volatile uint16_t *start=cells++, *header;
    unsigned i, first, count, tiles=0;
    r60_tb_clear(&set);
    if (with_blank) r60_tb_add(&set,0);
    if (with_blank && r60_solid_ship) { r60_tb_add(&set,r60_solid_ship); r60_solid_ship=0; }
    for (i=0;i<nslot;i++) if (!r60_tb_add(&set,art_slot[i])) r60_tb_stats[6]++;
    for (i=0;i<n2;i++) if (!r60_tb_add(&set,art2[i])) r60_tb_stats[6]++;
    r60_tb_begin(&iter,&set);
    while ((count=r60_tb_next(&iter,&first))) {
        R60_YIELD();
        if (!first) {
            *cells++=R60_TB_ZERO; tiles++; r60_tb_stats[7]++;
            first++; if (!--count) continue;
        }
        header=cells++;
        if (count>1u) *cells++=(uint16_t)count;
        for (i=0;i<count;i++,cells+=16) {
            r60_art_pixels(cells,first+i);
        }
        *header=(uint16_t)(first|(count>1u?R60_TB_RUN:0x4000u));
        tiles+=count; r60_tb_stats[2]++;
        if (count>1u) r60_tb_stats[3]++;
        if (count>r60_tb_stats[4]) r60_tb_stats[4]=count;
    }
    *start=(uint16_t)tiles;
    r60_art_tail_words=(unsigned)(cells-start);
    r60_tb_stats[0]++; r60_tb_stats[1]+=tiles;
    r60_tb_stats[5]+=1u+17u*tiles-r60_art_tail_words;
    return tiles;
}
R60COLD static unsigned r60_art_tail(volatile uint16_t *cells, const unsigned *art_slot,
                                     unsigned nslot, unsigned with_blank)
{
    return r60_art_tail2(cells, art_slot, nslot, (const unsigned *)0, 0u, with_blank);
}

/* THE ART BUDGET IS THE PACKET'S FREE SPACE (2026-10-15). The walk claims art up to
 * R60_ARTMAX before the rows' size is known; what does not fit behind the rows is given
 * back: its dirty bit returns (shipped next visit) and every cell this packet wrote that
 * names it goes blank, in the packet and in the shadow, so no cell ever names art the
 * 68K has not landed. Measured need: the boot card is 800 unique tiles and the demo cut
 * 581; at ten a plane the card took ~100 windows and the demo still had 117 holes 90
 * frames after its cut (sw61 cell census). The 68K's consume ends by line 238 of 262
 * with that ten, so vblank holds the rest. */
R60FITCODE static unsigned r60_art_fit_n(volatile uint16_t *pk, volatile uint16_t *e, unsigned avail,
                                      unsigned *art_slot, unsigned n, unsigned which);
R60COLD static unsigned r60_art_fit(volatile uint16_t *pk, volatile uint16_t *e, unsigned limit,
                                    unsigned *art_slot, unsigned n, unsigned which)
{
    unsigned used = (unsigned)(e - pk), avail;
    if (used + 1u >= limit) avail = 0; else avail = (limit - used - 1u) / 17u;
    /* THE BLANK RECORD COUNTS (sw166, 2026-10-17). Packet B's tail is the count word, the
     * blank (slot 0) record, then the art; this budget had counted the art alone, so a full
     * tail (25 art + blank = 26 records) ran 17 words past 688 and the palette block, written
     * after the tail, overwrote the LAST art record: its slot's cells stayed black until some
     * later window re-shipped it (the title cut's 4x3 grid of black cells, slot 895; the
     * 68K also read that record as slot 0 with palette words for art). */
    if (which && avail) avail--;                 /* the blank record */
    if (which && avail) avail--;                 /* one record kept for this window's solid (the blank's packet) */
    return r60_art_fit_n(pk, e, avail, art_slot, n, which);
}
R60FITCODE static unsigned r60_art_fit_n(volatile uint16_t *pk, volatile uint16_t *e, unsigned avail,
                                      unsigned *art_slot, unsigned n, unsigned which)
{
    unsigned i;
    uint16_t *shadow = r60_nt_shadow[which];
    volatile uint16_t *q;
    if (n <= avail) return n;
    for (i = avail; i < n; i++) md_dirty[art_slot[i] >> 5] |= 1u << (art_slot[i] & 31u);
    {   /* sw231: the given-back slots as a bitmap, one test a cell; the k-loop was cells x
         * (n - avail) compares, ~56k a plane at a cut (0.25 frame of the fat window's 2-2.7) */
        static uint32_t gb[MD_SLOTS / 32u];
        for (i = 0; i < MD_SLOTS / 32u; i++) gb[i] = 0;
        for (i = avail; i < n; i++) gb[art_slot[i] >> 5] |= 1u << (art_slot[i] & 31u);
    q = pk + 8;
    while (q < e) {                              /* every row record this packet carries */
        unsigned mrow = q[0] >> 8, first = q[0] & 0xFFu, cnt = q[1], c;
        q += 2;
        for (c = 0; c < cnt; c++) {
            unsigned sl = q[c] & 0x3FFu, k;
            if (!q[c]) continue;
            if (!((gb[sl >> 5] >> (sl & 31u)) & 1u)) continue;
            for (k = avail; k < n; k++)
                if (art_slot[k] == sl) {
                    uint16_t pv = r60_nt_prev[which][mrow * 64u + ((first + c) & 63u)];   /* row spans may wrap */
                    if (pv == 0xFFFFu || pv == R60_NT_RELEASED || !R60_STALE_OK(pv)) pv = 0u;
                    {   unsigned ln = ((q[c] >> 13) & 3u) + 1u, mid = (md_tag[sl] >> 16) & 0x7Fu;
                        if (pv && r60_stale_same(pv, ln, md_tag[sl] & 0x3FFFu, mid)) r60_solid_stats[3]++;
                        else {
                            pv = 0u;
                            if (which) { unsigned ss = r60_solid_get(ln, r60_smap[mid * 8u]); if (ss) { pv = (uint16_t)(((ln - 1u) << 13) | ss); r60_solid_stats[0]++; } }
                        }
                    }
                    q[c] = pv; shadow[mrow * 64u + ((first + c) & 63u)] = pv; MD_UNPIN(sl); MD_PIN(pv & 0x3FFu); R60_DIAG2[7]++; break;
                }
        }
        q += cnt;
    }
    }
    return avail;
}

/* BOTH PLANES, BOTH PACKETS. A = the FG plane (S16 scr1, page 7) to MD plane A, B = the
 * BG plane (scr2, page 0) to MD plane B with the palette block. Scroll: the old renderer's
 * chain (native1 m_main.c:4603 vx0 = (0xC0 - xraw) & 0x3FF; :12412 word = -vx0), i.e.
 * MD hscroll = (xraw - 0xC0) & 0x3FF, xraw = TEXT[0x74C + which]. Both packets carry both
 * words because the 68K writes 0xFC00/0xFC02 from every packet (md_main.c:2021). Rows
 * cost 8 + 7 x 65 = 463 words; the tail fits 13 records before the palette at 688. */
unsigned r60_pkta_words = 736u;                  /* words of packet A the master copies to the FB this window */
unsigned r60_pkta_cap = 3072u;                   /* packet A's word cap this window (11264 direct) */
unsigned r60_artmax = 160u;                      /* the walk's art list this window (500 direct) */
unsigned r60_pktb_words = 752u;                  /* words of packet B (through the palette block when it ships) */
#ifdef R60_WRAM_PLANES
unsigned r60_pktb_payload_words;
#endif
R60CODE unsigned r60_planes_build(volatile uint16_t *pa, volatile uint16_t *pb,
                                  unsigned row0, unsigned win)
{
    r60_bank1 = r60_tile_bank1();
#define R60_ARTMAX 160u                          /* the walk's list; the packet's free space bounds what ships (r60_art_fit) */
    /* THE DIRECT HOLD PACKET (sw169, 2026-10-17). Under the game's blank the master writes
     * packet A straight into the framebuffer (no staging copy, no flip): 11264 words a
     * window, 500 art records, where the staged fat packet held 3072 and 160. The art lists
     * live in the probe scrap (0x38000, 4 KB, free on the line: mars.ld:323). */
#define R60_PKTA_CAP r60_pkta_cap
#define R60_ARTLIST  r60_artmax
    unsigned *art_a = (unsigned *)0x06038000u, *art_b = (unsigned *)0x06038800u, na = 0, nb = 0, nart;   /* 0x38000-0x38FFF: not .ramtext's to grow into (2026-10-23: the 0x29000 scratch was tried and holds the speech PWM buffer at 0x29800) */
    volatile uint16_t *e, *eb;
    unsigned fat = r60_artcap > 40u;             /* FAT window (the master sets artcap 160 under the blank hold): both planes' art rides packet A */
    unsigned a_empty = 0;
    uint16_t hsA = (uint16_t)((TEXT_U[0x74Cu] - 0xC0u) & 0x3FFu);   /* = -xs mod 1024 */
    uint16_t hsB = (uint16_t)((TEXT_U[0x74Du] - 0xC0u) & 0x3FFu);
    uint16_t vsA = (uint16_t)(TEXT_U[0x748u] & 0xFFu);             /* ys mod 256: the NT is 32 rows */
    uint16_t vsB = (uint16_t)(TEXT_U[0x749u] & 0xFFu);
    unsigned l, p, page_hold;

    r60_solid_new = 0; r60_solid_ship = 0;
    /* UNDER THE GAME'S BLANK, TWICE THE ROWS (sw168, 2026-10-17). A cut's art reached the
     * screen at the pace the 7-row rotation visited it: the face-to-eye cut shipped 1-2
     * records on most of its 14 windows while the fat packet had room for 140, and we held
     * black 32 frames where the arcade shows 4. Fourteen rows a window visits the screen in
     * two; packet B's rows still end before the palette block (14 x 44 + 8 = 624 < 688). */
    /* 14, NOT 16 (sw256). Packet B's rows must end before its palette block at word 688: 16 full
     * rows are 16 x 44 + 8 = 712 words, the palette is written after the rows and overwrote B's
     * last cells and its art-tail count, and the 68K read a colour as the count and walked
     * thousands of garbage "records" through the framebuffer (slim_diag: 2041 dropped and 160
     * bogus baked records per event; junk art DMA'd into random slots; tools/artaudit.py: 19
     * persistent wrong cells after START, 47 in the second logo splash). 14 x 44 + 8 = 624. */
    r60_walk_rows = (R60_DISPHOLD_W == 1u) ? 14u : 7u;
    {   /* THE SWITCH WALK (2026-11-05, the transformation seam's second half; replaces sw250's
         * three 14-row windows). A page switch comes with a scroll jump, and the jump started the
         * pan strip: 32 rows x 16 entering-edge columns, then THREE MORE windows of the same 16
         * columns that ship nothing because the camera does not move again, then 7-row windows
         * for the other 26 columns -- 8 windows, ~20 frames of half-and-half (build/pairs_form2,
         * packets decoded 1778-1790 and 1956-1970). Instead: two windows of the visible rows at
         * full width, top-down, 15 then 14 rows (15 x 44 + 8 = 668 < packet B's palette block at
         * 688; the 68K's row cap is 32), the rotation parked at the visible top row, no strip.
         * The rows the switch finds already correct cost two words each. The art the switch needs
         * is preloaded (r60_pf_step: the cut pages in play once the hero has two orbs, the return
         * pages during the cut), so the four records the first window has room for are enough. */
        static uint32_t pf_prev; static unsigned sw_left, sw_row0;
        static uint16_t prev_sel[2], prev_xs[2], prev_ys[2];
        uint32_t ps = ((uint32_t)TEXT_U[0x740u] << 16) | TEXT_U[0x741u];
        if (ps != pf_prev) {
            if ((ps >> 16) == 0xAAAAu || (ps & 0xFFFFu) == 0xBBBBu) {   /* into the cut: remember where to return */
                r60_pf_ret_sel[0] = prev_sel[0]; r60_pf_ret_sel[1] = prev_sel[1];
                r60_pf_ret_xs[0] = prev_xs[0]; r60_pf_ret_xs[1] = prev_xs[1];
                r60_pf_ret_ys[0] = prev_ys[0]; r60_pf_ret_ys[1] = prev_ys[1];
            }
            pf_prev = ps; sw_left = 2u; sw_row0 = (TEXT_U[0x749u] & 0x1FFu) >> 3;
        }
        prev_sel[0] = TEXT_U[0x740u]; prev_sel[1] = TEXT_U[0x741u];
        prev_xs[0] = TEXT_U[0x74Cu]; prev_xs[1] = TEXT_U[0x74Du];
        prev_ys[0] = TEXT_U[0x748u]; prev_ys[1] = TEXT_U[0x749u];
        /* A switch under the game hold is filled by the established 14-row
         * windows.  Do not extend the hold from independently sampled game,
         * page-owner and selector state: those values cross CPUs at different
         * times.  The attempted prehold transaction produced incomplete name
         * tables and palette garbage on MiSTer while remaining clean in ares. */
        if (R60_DISPHOLD_W != 0u) sw_left = 0;
        r60_sw_active = sw_left;
        r60_pan_walk(hsA, hsB);
        if (sw_left) {
            r60_walk_rows = (sw_left == 2u) ? 15u : 14u;
            row0 = (sw_row0 + ((sw_left == 2u) ? 0u : 15u)) & 31u;
            sw_left--;
        }
    }
    /* Keep only the two packets which make up a live page switch hidden.
     * This is packet-local state, unlike the retracted prehold which sampled
     * page owner and game state on different CPUs and blanked ordinary play.
     * The next ordinary packet releases the MD display after both full-width
     * halves have reached VRAM. */
    page_hold = R60_MDHOLD |
        r60_pf_cut_hold(((uint32_t)TEXT_U[0x740u] << 16) | TEXT_U[0x741u],
                        r60_sw_active);
    if (r60_id_openwin && --r60_id_openwin == 0u) r60_id_open = 0;
    {   /* a member whose colours left its owner's leaves the family: its cells re-pack deduped */
        unsigned s2;
        for (s2 = 0; s2 < NSETS; s2++) {
            unsigned o = r60_set_id[s2] ? r60_set_id[s2] - 1u : 0u, p2;
            if (!r60_set_id[s2] || o == s2 || !r60_set_line[s2]) continue;
            for (p2 = 0; p2 < 8u; p2++)
                if (r60_smap[s2 * 8u + p2] && r60_quant(PAL_SH[s2 * 8u + p2]) != r60_quant(PAL_SH[o * 8u + p2])) {
                    r60_set_id[s2] = 0; r60_set_line[s2] = 0; r60_set_bg[s2] = 0; r60_mapid[s2] = (uint8_t)s2; r60_id_stats[3]++;
                    break;
                }
        }
    }
    { extern volatile uint16_t r60_census[8]; r60_census[2] = r60_frt_p(); }   /* phase timers (sw196 probe): [2] walk B [3] walk A [5] fits + tails, FRT ticks */
    e = r60_walk_plane(pb, 1u, row0, win, art_b, &nb, r60_artcap < R60_ARTLIST ? r60_artcap : R60_ARTLIST);   /* BG = scr2 -> plane B */
    { extern volatile uint16_t r60_census[8]; uint16_t _t = r60_frt_p(); r60_census[2] = (uint16_t)(_t - r60_census[2]); r60_census[3] = _t; }
    eb = e;
    if (!fat) {
        nb = r60_art_fit(pb, e, 688u, art_b, nb, 1u);    /* the palette block sits at 688 */
        if (r60_solid_new) r60_solid_ship = R60_SOLID0 + r60_solid_new - 1u;
        nart = r60_art_tail(e, art_b, nb, 1u);
        r60_pktb_words = (unsigned)(e - pb) + 1u + 17u * nart;
        r60_pktb_words = (unsigned)(e-pb)+r60_art_tail_words;
    } else { nart = 0; r60_pktb_words = (unsigned)(e - pb) + 1u; }   /* FAT: B's art goes out on A; B's tail is written after A's fit */
    /* A live page switch takes two full-width name-table packets.  The new
     * palette is already in packet B, so presenting a partial table renders
     * old tiles through new colours.  Hide those internal packets and let the
     * following ordinary packet reveal the completed scene. */
    pb[1] = (uint16_t)(0xC001u | (page_hold ? 0x2000u : 0u));   /* type 1, palette (15), art tail (14), MD display hold (13) */
    pb[2] = (uint16_t)(win & 0xFFu);             /* plane B; low byte = this window's sequence (sw173: the 68K skips a stale, unconsumed packet) */
    pb[3] = hsA; pb[7] = hsB; pb[4] = vsB; pb[6] = vsA;
    pb[5] = (uint16_t)(r60_walk_rows * 64u);   /* rows walked x 64: the 68K's row loop bound (sw168) */

    e = r60_walk_plane(pa, 0u, row0, win, art_a, &na, r60_artcap < R60_ARTLIST ? r60_artcap : R60_ARTLIST);   /* FG = scr1 -> plane A */
    { extern volatile uint16_t r60_census[8]; uint16_t _t = r60_frt_p(); r60_census[3] = (uint16_t)(_t - r60_census[3]); r60_census[5] = _t; }
    if (!fat) {
        if (na == 0u && nb == 0u)                /* sw251: only in a window whose own walk shipped no art, so a scene's fill is never delayed */
            na = r60_pf_step(win, art_a, na, r60_artcap < R60_ARTLIST ? r60_artcap : R60_ARTLIST);   /* the cut's art in A's spare room; what does not fit is given back below */
        na = r60_art_fit(pa, e, 736u, art_a, na, 0u);    /* 368 longs a packet */
        nart += r60_art_tail(e, art_a, na, 0u);
        r60_pkta_words = (unsigned)(e - pa) + 1u + 17u * na;   /* exact: the publish copies only this (752 longs a pass cost ~9 lines of FB writes) */
        r60_pkta_words = (unsigned)(e-pa)+r60_art_tail_words;
        a_empty = (na == 0u && (unsigned)(e - pa) == 8u + 14u) ? 0x1000u : 0u;   /* EMPTY: seven rows of nothing, no art: the 68K may skip the walk (its empty consume cost 8 lines) */
    } else {
        /* FAT WINDOW: A carries its rows, the blank slot, its art, then B's art, up to
         * R60_PKTA_CAP words. Under the display gate's hold the slave draws nothing, so
         * the 68K may take the frame: a record is ~1 line of VDP DMA, so a scene fills in
         * a few windows instead of ten (2026-10-16, the title rewrite and the cut lag). */
        unsigned used = (unsigned)(e - pa);
        unsigned avail = used + 1u + 17u >= R60_PKTA_CAP ? 0u : (R60_PKTA_CAP - used - 1u - 17u) / 17u;
        unsigned share_b;
        if (avail) avail--;                      /* the solid's record */
        /* THE BG GETS ITS SHARE (sw171): A's list took the whole budget and the eye's BG never
         * landed under the hold (plane B all blank at release). B is served first up to half. */
        share_b = nb < avail / 2u ? nb : avail / 2u;
        na = r60_art_fit_n(pa, e, avail - share_b, art_a, na, 0u);
        nb = r60_art_fit_n(pb, eb, avail > na ? avail - na : 0u, art_b, nb, 1u);
        if (r60_solid_new) r60_solid_ship = R60_SOLID0 + r60_solid_new - 1u;
        nart = r60_art_tail2(e, art_a, na, art_b, nb, 1u);
        *eb = 0u;                                /* B's tail: no records */
        r60_pkta_words = used + 1u + 17u * nart;
        r60_pkta_words = used+r60_art_tail_words;
    }
    pa[1] = (uint16_t)(0x4001u | (page_hold ? 0x2000u : 0u));   /* type 1, art tail, no palette; the MD hold rides BOTH packets (sw113: A without it turned the display back on until B landed ~150 lines later, fragments of the loading scene) */
    pa[1] |= (uint16_t)a_empty;                /* written after the header, which the line above rebuilds */
    pa[2] = (uint16_t)(0x8000u | (win & 0xFFu)); /* plane A; low byte = the window sequence */
    pa[3] = hsA; pa[7] = hsB; pa[4] = vsB; pa[6] = vsA;
    pa[5] = (uint16_t)(r60_walk_rows * 64u);

#ifdef R60_WRAM_PLANES
    r60_pktb_payload_words = r60_pktb_words;
#endif

    /* THE PALETTE, 64 words at offset 688 of B -> CRAM 0-63: every pen's colour read live
     * from its owning (set, pixel) so fades track; a free pen and pen 0 are black. A TILE
     * colour set is EIGHT entries (cset * 8 + pixel; MAME segaic16: color = (data >> 6) &
     * 0x7F). MD CRAM is 0000BBB0GGG0RRR0 (bake_tilecram.py:114-125). */
    for (l = 0; l < R60_LINES; l++)
        for (p = 0; p < 16u; p++) {
            uint16_t q = 0u;
            if (p && r60_lc[l * 16u + p] != 0xFFFFu)
                q = r60_quant(PAL_SH[r60_pown_s[l * 16u + p] * 8u + r60_pown_p[l * 16u + p]]);
            pb[688u + l * 16u + p] = (uint16_t)(((q >> 6) << 9) | (((q >> 3) & 7u) << 5) | ((q & 7u) << 1));
        }
    /* THE COMPARE BELOW RUNS ONCE, AFTER THE WHOLE BLOCK IS WRITTEN. Until 2026-10-17 it sat
     * inside the per-pen loop above (a missing brace): palprev was refreshed every pen, so
     * by the last pen "same" could only see pen 63, and the EMPTY bit, ORed and never
     * cleared, was set on every packet B. Under R60_EMPTYPKT the 68K then skipped every B
     * and the MD palette never moved after boot (sw151/sw152: the boot-card fade and the
     * title fade-in did not render, MD CRAM constant from frame 150). R60_PALGATE failed
     * the same way in sw12x ("gating broke MD colours, cause unknown") -- same brace. */
    {   /* SHIP THE PALETTE ONLY WHEN IT CHANGED (or every 32 windows): the 68K's CRAM DMA and
         * the publish's 64 longs are otherwise spent on identical words every pass */
        static uint16_t palprev[64]; static unsigned palwin;
        unsigned k, same = 1;
        for (k = 0; k < 64u; k++) if (pb[688u + k] != palprev[k]) { same = 0; break; }
#ifdef R60_PALGATE
        {   /* sw232: after a palette change the block rides the next 8 windows too. The 68K skips a
             * stale-sequence packet whole (sw173), and on the MiSTer a palette that rode only the
             * window of its change was lost until the 32-window resend: a green eye for a second. */
            static unsigned pal_hold;
            if (!same) { pal_hold = 8u; r60_pal_changes++; }
            else if (pal_hold) pal_hold--;
            if (same && !pal_hold && ((++palwin) & 31u)) pb[1] = (uint16_t)(pb[1] & ~0x8000u);   /* no palette this window */
        }
        else
#else
        (void)same; (void)palwin;
#endif
        { for (k = 0; k < 64u; k++) palprev[k] = pb[688u + k]; r60_pktb_words = 752u; }
        {   /* EMPTY B: no changed cells, no art beyond the blank record, palette and scroll words as last window */
            static uint16_t scr_prev[4]; static unsigned scr_init;
            unsigned rows_empty = (unsigned)(eb - pb) == 8u + 14u, pal_same = same, scr_same;
            scr_same = scr_init && scr_prev[0] == pb[3] && scr_prev[1] == pb[7] && scr_prev[2] == pb[4] && scr_prev[3] == pb[6];
            scr_prev[0] = pb[3]; scr_prev[1] = pb[7]; scr_prev[2] = pb[4]; scr_prev[3] = pb[6]; scr_init = 1;
            if (!fat && rows_empty && nb == 0u && pal_same && scr_same) pb[1] |= 0x1000u;
        }
    }
    { extern volatile uint16_t r60_census[8]; r60_census[5] = (uint16_t)(r60_frt_p() - r60_census[5]); }
    return nart;
}

/* THE SHADOW IS A PROMISE THE 68K CAN BREAK (2026-11-05, the transformation seam). The walk
 * diffs every cell against r60_nt_shadow and sends only what changed, and the shadow is
 * written as the packet is BUILT, not when its DMA lands. When the master closes the 68K's
 * FM=0 span on the timeout (r60_main.c R60_DIAG[15]) the rows the 68K had not yet DMA'd read
 * the framebuffer at FM=1 and land nothing, and the shadow says they did: a static scene
 * then never re-sends them. Measured on the level-1 transformation (PORTFORM=3, ares):
 * plane B's world columns 54-63, all 32 rows, held level tiles through the whole cut
 * (shadow != VRAM in 250 cells, plane A 0) after the one timeout close of the run at the
 * page switch's 32-row strip packet. So a timeout close FLUSHES both shadows: every cell
 * re-sends over the next rotation and the picture heals even where the span was cut short
 * (the FPGA's slower 68K). The pins the old cells held are released as the adoption flush
 * does; the re-sent cells re-pin their slots. Cart-resident: once per timeout. */
/* This timeout recovery is cold cart code.  The probe gap has room while the
 * launcher's low-cart image does not; it runs only after a timed-out FM span. */
__attribute__((noinline, section(".r60workerprobe"))) void r60_nt_flush(void)
{
    unsigned i;
    for (i = 0; i < 2u * 2048u; i++) {
        uint16_t sv = r60_nt_shadow[i >> 11][i & 2047u];
        if (sv != 0xFFFFu && sv != R60_NT_RELEASED) MD_UNPIN(sv & 0x3FFu);
        r60_nt_shadow[i >> 11][i & 2047u] = 0xFFFFu;
    }
}
void r60_planes_reset(void)
{
    unsigned i;
    for (i = 0; i < MD_SLOTS; i++) { md_tag[i] = 0xFFFFFFFFu; md_ref[i] = 0; md_pin[i] = 0; }
    md_tag[MD_BLANK_SLOT] = 0xFFFFFFFEu;        /* never matches a key, never free */
    r60_solid_reset();
    r60_pf_cut_phase = 0u; r60_pf_cut_ready = 0u;
    for (i = 0; i < 4096u; i++) r60_nt_shadow[i >> 11][i & 2047u] = 0xFFFFu;   /* both planes: everything differs */
    for (i = 0; i < 32u; i++) md_dirty[i] = 0;
    for (i = 0; i < NSETS; i++) { r60_set_line[i] = 0; r60_set_bg[i] = 0; r60_mapid[i] = (uint8_t)i; }
    for (i = 0; i < R60_LINES * 16u; i++) r60_lc[i] = 0xFFFFu;
    for (i = 0; i < NSETS * 8u; i++) r60_smap[i] = 0;
    for (i = 0; i < NSETS; i++) { r60_row_baked[i] = 0; r60_set_degraded[i] = 0; }   /* every row zero, every tag free */
    for (i = 0; i < NSETS; i++) r60_set_id[i] = 0;
    r60_id_open = 0; r60_id_openwin = 0;
}

/* THE LINE PLAN, per scene: pack the sets by cell count (the BG page weighted double),
 * largest first, so the lines go to what covers the screen and not to whatever the first
 * window's rows held (sw13: 395,198 cells with content, 7,617 with a line). Costs 4,096
 * reads, run by the master every 32 windows. The new pack is built in a scratch copy and
 * adopted only if a resident set would change line or map; adoption flushes the slot
 * cache (a wiped tag leaves cells naming the next claimant's art, so the shadow is
 * invalidated with it: m_main.c:3664-3687). */
__attribute__((noinline)) static void r60_remap_id(unsigned s)   /* cart-resident (sw283: .ramtext is full) */
{   /* the map id: the first set with this line and map (as r60_pack_set derives it) */
    unsigned t, p;
    r60_mapid[s] = (uint8_t)s;
    for (t = 0; t < s; t++) {
        if (!r60_set_line[t] || r60_set_line[t] != r60_set_line[s]) continue;
        for (p = 0; p < 8u; p++) if (r60_smap[t * 8u + p] != r60_smap[s * 8u + p]) break;
        if (p == 8u) { r60_mapid[s] = r60_mapid[t]; break; }
    }
}
/* A SLOT'S ART IS A FUNCTION OF ITS MAP ID'S ROW (2026-10-25, the green sky). r60_art bakes a slot
 * keyed on map id m through r60_smap[m], so a slot is correct exactly while that row is the row it
 * was baked with. Every path that rewrote a row used to carry its own re-mark, and three did not:
 * a set unlined (the recolour's many-owner split, an identity family drop-out) re-packs with
 * r60_mapid = itself and a NEW row, and its key then hit its own old slots. Level 1's sky (BG set
 * 92) re-packed as an identity family on pens 8-15 while its 14 resident slots (tags
 * 0x5c9700-0x5c970e) held art baked on pens 1-5: CRAM right, VRAM stale, a green sky at the round
 * clear on the tapeLR run for ~1000 frames (f39140-40160). So the rule is enforced in one place: the
 * row each map id's slots were baked with is kept, and any id whose row differs has its slots
 * re-marked; a resident set whose map id no longer carries its row re-derives one. Called after
 * every path that packs or moves pens (r60_line_for's slow path, the recolour pass, the plan). */
static uint32_t r60_row(unsigned s)
{
    const uint8_t *m = r60_smap + s * 8u;
    return ((uint32_t)m[0] << 28) | ((uint32_t)m[1] << 24) | ((uint32_t)m[2] << 20) | ((uint32_t)m[3] << 16)
         | ((uint32_t)m[4] << 12) | ((uint32_t)m[5] << 8) | ((uint32_t)m[6] << 4) | (uint32_t)m[7];
}
volatile unsigned r60_sync_stats[2];             /* [0] map ids whose row moved [1] slots re-marked (probe, read by symbol) */
__attribute__((noinline)) void r60_map_sync(void)
{
    uint8_t hit[NSETS];
    unsigned s, i, any = 0;
    for (s = 0; s < NSETS; s++) {
        uint32_t r = r60_row(s);
        hit[s] = 0;
        if (r != r60_row_baked[s]) { r60_row_baked[s] = r; hit[s] = 1; any = 1; r60_sync_stats[0]++; }
    }
    for (s = 0; s < NSETS; s++)
        if (r60_set_line[s] && r60_mapid[s] != s && r60_row(s) != r60_row(r60_mapid[s])) r60_remap_id(s);
    if (!any) return;
    for (i = 1; i < MD_SLOTS; i++) {
        uint32_t tg = md_tag[i];
        if (i >= R60_SOLID0) break;              /* solids carry their pen, not a map */
        if (tg >= 0xFFFFFFFEu) continue;
        if (hit[(tg >> 16) & 0x7Fu]) { MD_MARK(i); r60_sync_stats[1]++; }
    }
}
/* RECOLOUR IN PLACE, every 4th window. A pen whose owners all moved to one colour takes it (the
 * title logo's white->red: a CRAM write). Owners that DISAGREE are split only once the keeper,
 * the steadiest of them, has held its colour R60_PIX_SETTLE windows: a fade-in starts every set
 * as one flat colour (the logo shared the water's pens, sw124), and splitting mid-fade re-keyed
 * sets every window (sw126: the eye scene went black). After the split the pixels that left the
 * keeper's colour own new pens and their sets' slots are re-marked (r60_map_sync); their tiles
 * re-bake over five windows. */
#define R60_OWNCAP 4u                                   /* owners tracked per pen; more = the full scan below */
__attribute__((noinline)) void r60_recolour_pens(void)   /* cart-resident, once a window (sw283); noinline or LTO folds it back into .ramtext */
{
    uint8_t (*own_s)[R60_OWNCAP] = (uint8_t (*)[R60_OWNCAP])0x06029000u, (*own_p)[R60_OWNCAP] = (uint8_t (*)[R60_OWNCAP])0x06029100u, *own_n = (uint8_t *)0x06029380u;   /* 256 + 256 + 64 B in the 0x29000 scratch */
    unsigned l, i, s, p, k;
    r60_pen_stats[0]++;
    /* 1. stability: per (set, pixel), r60_pix_track, every window */
    /* 2. who uses each pen */
    for (i = 0; i < R60_LINES * 16u; i++) own_n[i] = 0;
    for (s = 0; s < NSETS; s++) {
        if (!r60_set_line[s]) continue;
        l = r60_set_line[s] - 1u;
        for (p = 0; p < 8u; p++) {
            unsigned pen = r60_smap[s * 8u + p];
            if (!pen || (!p && !r60_set_bg[s])) continue;
            i = l * 16u + pen;
            if (own_n[i] < R60_OWNCAP) { own_s[i][own_n[i]] = (uint8_t)s; own_p[i][own_n[i]] = (uint8_t)p; own_n[i]++; }
            else { own_n[i] = 0xFFu; r60_pen_stats[4]++; }   /* too many: the full scan below */
        }
    }
    /* 3. agree -> recolour; disagree with a settled keeper -> split. STABILITY IS PER (SET, PIXEL)
     * (r60_pix_track): the keeper is the recorded owner while it is settled, else the owner whose
     * colour has held longest, and the pen takes the keeper's colour and source at once, so a steady pixel stops
     * showing a cycling one's colour on the first pass that sees them disagree. Nobody settled =
     * a fade: wait (sw126). Movers go to a free pen, or a settled pixel to a settled owner's pen
     * of its colour (r60_claim_split); with neither they stay. */
    for (i = 0; i < R60_LINES * 16u; i++) {
        unsigned n = own_n[i], q0, ok = 1, kk, qk;
        if (i == 20u) { r60_pen_dbg[0] = n; r60_pen_dbg[1] = r60_lc[i]; }
        if (!n || r60_lc[i] == 0xFFFFu) continue;
        l = i >> 4;
        if (n == 0xFFu) {
            /* MORE OWNERS THAN THE TABLE HOLDS (sw283): scan every (set, index) on this pen in full.
             * All agreeing -> the pen takes their colour (the title's water, many sets one pen).
             * Disagreeing -> every set that differs from the keeper is UNLINED, so its cells
             * go unlined and the walk re-packs it with its real colours, once its differing pixels
             * have settled or the keeper has (2026-10-25: per pixel; the per-set rule never split a
             * set that cycles one pixel and holds another). A cycling recorded owner first hands
             * the pen to the steadiest user. The crystal-ball picture (Mike's sw282.bs3): sets
             * 73-76, 28 pairs on one pen, seven distinct purples each, never split because the old
             * 12-owner cap gave up. */
            unsigned ks = r60_pown_s[i], kp = r60_pown_p[i], pen = i & 15u, qk2, agree = 1, ksettled;
            if (!R60_PIX_SETTLED(ks, kp)) {
                unsigned bage = R60_PIX_AGE(ks, kp);
                for (s = 0; s < NSETS; s++) {
                    if (!r60_set_line[s] || r60_set_line[s] - 1u != l) continue;
                    for (p = 0; p < 8u; p++)
                        if (r60_smap[s * 8u + p] == pen && (p || r60_set_bg[s]) && R60_PIX_AGE(s, p) > bage) { bage = R60_PIX_AGE(s, p); ks = s; kp = p; }
                }
                r60_pown_s[i] = (uint8_t)ks; r60_pown_p[i] = (uint8_t)kp;
            }
            qk2 = r60_quant(PAL_SH[ks * 8u + kp]); ksettled = R60_PIX_SETTLED(ks, kp);
            for (s = 0; s < NSETS && agree; s++) {
                if (!r60_set_line[s] || r60_set_line[s] - 1u != l) continue;
                for (p = 0; p < 8u; p++) if (r60_smap[s * 8u + p] == pen && (p || r60_set_bg[s]) && r60_quant(PAL_SH[s * 8u + p]) != qk2) { agree = 0; break; }
            }
            if (qk2 != r60_lc[i]) { r60_lc[i] = (uint16_t)qk2; r60_pen_stats[1]++; }
            if (agree) continue;
            for (s = 0; s < NSETS; s++) {
                unsigned dis = 0, dset = 1;
                if (!r60_set_line[s] || r60_set_line[s] - 1u != l) continue;
                for (p = 0; p < 8u; p++)
                    if (r60_smap[s * 8u + p] == pen && (p || r60_set_bg[s]) && r60_quant(PAL_SH[s * 8u + p]) != qk2) { dis = 1; if (!R60_PIX_SETTLED(s, p)) dset = 0; }
                if (dis && (dset || ksettled)) { r60_set_line[s] = 0; r60_set_bg[s] = 0; r60_mapid[s] = (uint8_t)s; R60_DIAG2[13]++; }
            }
            continue;
        }
        q0 = r60_quant(PAL_SH[own_s[i][0] * 8u + own_p[i][0]]);
        for (k = 1; k < n; k++) if (r60_quant(PAL_SH[own_s[i][k] * 8u + own_p[i][k]]) != q0) { ok = 0; break; }
        kk = n;
        for (k = 0; k < n; k++) if (own_s[i][k] == r60_pown_s[i] && own_p[i][k] == r60_pown_p[i]) { kk = k; break; }
        if (kk == n || !R60_PIX_SETTLED(own_s[i][kk], own_p[i][kk])) {   /* a settled recorded owner keeps the pen (a nearest arrival never takes it) */
            if (kk == n) kk = 0;
            for (k = 0; k < n; k++) if (R60_PIX_AGE(own_s[i][k], own_p[i][k]) > R60_PIX_AGE(own_s[i][kk], own_p[i][kk])) kk = k;
        }
        r60_pown_s[i] = own_s[i][kk]; r60_pown_p[i] = own_p[i][kk];   /* the live colour source: the steadiest user */
        if (i == 20u) { r60_pen_dbg[2] = q0; r60_pen_dbg[3] = ok; r60_pen_dbg[4] = own_s[i][0]; r60_pen_dbg[5] = own_p[i][0]; r60_pen_dbg[6] = n > 1u ? own_s[i][1] : 0xFFu; r60_pen_dbg[7] = n > 1u ? own_p[i][1] : 0xFFu; r60_pen_dbg[8] = n > 1u ? r60_quant(PAL_SH[own_s[i][1] * 8u + own_p[i][1]]) : 0xFFFFu; r60_pen_dbg[9] = R60_PIX_AGE(own_s[i][kk], own_p[i][kk]); }
        if (ok) { if (q0 != r60_lc[i]) { r60_lc[i] = (uint16_t)q0; r60_pen_stats[1]++; } continue; }
        qk = r60_quant(PAL_SH[own_s[i][kk] * 8u + own_p[i][kk]]);
        if (!R60_PIX_SETTLED(own_s[i][kk], own_p[i][kk])) { r60_pen_stats[5]++; continue; }
        r60_lc[i] = (uint16_t)qk; r60_pen_stats[2]++;
        for (k = 0; k < n; k++) {
            unsigned t = own_s[i][k], tp = own_p[i][k], qn = r60_quant(PAL_SH[t * 8u + tp]), np;
            if (qn == qk) continue;
            np = r60_claim_split(l, (uint16_t)qn, t, tp);
            if (np && np != (i & 15u)) { r60_smap[t * 8u + tp] = (uint8_t)np; r60_pen_stats[3]++; }
        }
    }
    /* 4. PEN GARBAGE (2026-10-25): a pen no resident set's map names (its sets were unlined by the
     * split above, a family drop-out or the degraded repair, and re-packed elsewhere) stayed taken
     * until the next adopted plan. Freed after four idle passes (16 windows, three walk rotations),
     * by which time every visible cell of a re-packed set names its new pens. */
    {
        static uint8_t idle[R60_LINES * 16u];
        for (i = 0; i < R60_LINES * 16u; i++) {
            if (!(i & 15u) || r60_lc[i] == 0xFFFFu || own_n[i]) { idle[i] = 0; continue; }
            if (++idle[i] >= 4u) { r60_lc[i] = 0xFFFFu; idle[i] = 0; r60_pen_stats[7]++; }
        }
    }
#ifdef R60_DROPSTALE
    /* 5. THE DEGRADED REPAIR (2026-10-25, the eye's pink skin). A set that packed while stale sets
     * held the lines took nearest pens (the eye skin onto demo 1's pinks and greens). The eviction
     * in r60_line_for fires only when a set packs AFTER a plan marked the stale sets; when the
     * skin packed first, nothing ever re-packed it. Once stale sets are known they are dropped,
     * and every degraded resident set is unlined, so the walk re-packs it on its next visit with
     * the freed pens; its old pens go to the garbage pass above. */
    if (r60_stale_any) {
        unsigned deg = 0;
        for (s = 0; s < NSETS; s++) if (r60_set_degraded[s] && r60_set_line[s] && !r60_set_stale[s]) deg = 1;
        if (deg) {
            r60_drop_stale();
            for (s = 0; s < NSETS; s++)
                if (r60_set_degraded[s] && r60_set_line[s]) {
                    r60_set_line[s] = 0; r60_set_bg[s] = 0; r60_mapid[s] = (uint8_t)s; r60_set_degraded[s] = 0;
                    r60_set_id[s] = 0;
                    r60_pen_stats[6]++;
                }
        }
    }
#endif
    /* a moved pixel's set changed its map: r60_map_sync re-marks the slots baked with it */
    r60_map_sync();
}

/* DROP THE SETS OFF EVERY PAGE (2026-10-24, the attract's eye). A plan that adopts nothing kept
 * the whole old pack, so a set that left every page kept its pens for good: demo 1's sets 74-86
 * and 92-101 still filled all four lines at the eye (arcade f1186), and the eye's skin (sets
 * 22-32, browns 0x16E..0x04B) fell to the nearest pens -- pink and level greens. The plan marks
 * those sets STALE; a set that then packs on demand and does not fit drops them all. Only under
 * pressure: dropping at every plan threw away set 20's cached art, and the face (f1054) re-shipped
 * it for ten frames of solid blocks. Dropping a set moves no resident set, so it flushes nothing: its pens go free unless a resident set shares
 * them (the owner then passes to that set, the live colour source), and its slots are freed or
 * re-keyed to the resident representative of their map. */
volatile unsigned r60_stale_dropped;             /* sets dropped (probe, read by symbol) */
static void r60_drop_stale(void)
{
    uint8_t oldid[NSETS], trans[NSETS], drop[NSETS];
    uint8_t us[R60_LINES * 16], up[R60_LINES * 16], used[R60_LINES * 16];
    unsigned s, p, i, any = 0;
    for (s = 0; s < NSETS; s++) {
        drop[s] = (uint8_t)(r60_set_line[s] && r60_set_line[s] <= R60_LINES && r60_set_stale[s]);
        r60_set_stale[s] = 0;
        any |= drop[s];
        oldid[s] = r60_mapid[s];
        trans[s] = 0xFFu;
    }
    r60_stale_any = 0;
    if (!any) return;
    for (s = 0; s < NSETS; s++) {
        if (!drop[s]) continue;
        r60_set_line[s] = 0; r60_set_bg[s] = 0; r60_mapid[s] = (uint8_t)s;
        for (p = 0; p < 8u; p++) r60_smap[s * 8u + p] = 0;
        r60_set_id[s] = 0;
        if (r60_id_open == s + 1u) { r60_id_open = 0; r60_id_openwin = 0; }
        r60_stale_dropped++;
    }
    /* pens: free the ones no resident set names; a shared pen passes to a resident user,
     * preferring one whose colour is the pen's */
    for (i = 0; i < R60_LINES * 16u; i++) used[i] = 0;
    for (s = 0; s < NSETS; s++) {
        unsigned l;
        if (!r60_set_line[s] || r60_set_line[s] > R60_LINES) continue;
        l = r60_set_line[s] - 1u;
        for (p = 0; p < 8u; p++) {
            unsigned pen = r60_smap[s * 8u + p];
            if (!pen || (!p && !r60_set_bg[s])) continue;
            i = l * 16u + pen;
            if (!used[i] || (r60_quant(PAL_SH[s * 8u + p]) == r60_lc[i] && r60_quant(PAL_SH[us[i] * 8u + up[i]]) != r60_lc[i])) {
                us[i] = (uint8_t)s; up[i] = (uint8_t)p;
            }
            used[i] = 1;
        }
    }
    for (i = 0; i < R60_LINES * 16u; i++) {
        if (r60_lc[i] == 0xFFFFu || !(i & 15u)) continue;
        if (!used[i]) { r60_lc[i] = 0xFFFFu; continue; }
        if (drop[r60_pown_s[i]]) { r60_pown_s[i] = us[i]; r60_pown_p[i] = up[i]; }
    }
    /* map ids: a resident set whose representative was dropped takes a resident one; a slot
     * keyed on a map id no resident set carries is freed (its pins keep the art until its
     * cells move, as the plan's re-mark does) */
    for (s = 0; s < NSETS; s++) if (r60_set_line[s]) { r60_remap_id(s); trans[oldid[s]] = r60_mapid[s]; }
    for (i = 1; i < MD_SLOTS; i++) {
        uint32_t tg = md_tag[i];
        unsigned mid;
        if (i >= R60_SOLID0) break;
        if (tg >= 0xFFFFFFFEu) continue;
        mid = (tg >> 16) & 0x7Fu;
        if (trans[mid] == 0xFFu) {
            md_tag[i] = 0xFFFFFFFFu;
            md_reused[i >> 5] |= 1u << (i & 31u);   /* a stale cell naming it must not show the next claimant */
        } else if (trans[mid] != mid) md_tag[i] = (tg & 0x0000FFFFu) | ((uint32_t)trans[mid] << 16);
    }
}

unsigned r60_plan_soft, r60_plan_refused;        /* sw183: 1 = refuse a plan that moves resident lines; the count refused */
unsigned r60_unlined;                            /* sw276: visible cells the walk skipped because their colour set has no line (counted per window, read by the plan scheduler) */
unsigned r60_plan_adopted, r60_pal_changes;   /* r60_pal_changes: palette blocks that differed from the last (probe, read by symbol) */                       /* sw246: 1 after a plan re-slotted (every cell re-sends); the display gate reads and clears it */
__attribute__((noinline, section(".r60worker")))
void r60_line_plan(void)   /* ROM: runs every 32 windows (sw165: .ramtext is full) */
{
    static uint16_t hist[NSETS];
    { unsigned z; for (z = 0; z < MD_SLOTS / 32u + 1u; z++) md_reused[z] = 0; }   /* a plan period: reuse marks start afresh */
    static uint8_t  bgu[NSETS];
    static uint16_t lc0[R60_LINES * 16];
    static uint8_t  ps0[R60_LINES * 16], pp0[R60_LINES * 16], map0[NSETS * 8], line0[NSETS], bg0[NSETS], mid0[NSETS], deg0[NSETS];
    unsigned i, pg, changed = 0;
    for (i = 0; i < NSETS; i++) { hist[i] = 0; bgu[i] = 0; }
    /* THE SAME CENSUS, EACH PAGE READ ONCE (R60PLANFAST, 2026-10-24): a page named by k FG quadrants and
     * j BG quadrants adds k + 2j per cell, and marks bgu when j > 0; longword reads, a zero pair skipped.
     * The 8 x 2048-word census was most of the every-32-window soft plan, a 400-line master stall in
     * the fight (sw313+ timeline, 655). Same hist, same bgu. */
    {   uint8_t kfg[16], kbg[16];
        unsigned q;
        for (q = 0; q < 16u; q++) { kfg[q] = 0; kbg[q] = 0; }
        for (pg = 0; pg < 2u; pg++) {
            uint16_t psel = TEXT_U[0x740u + pg];
            for (q = 0; q < 4u; q++) {
                unsigned page = (psel >> (q * 4u)) & 0xFu;
                if (page > 12u) continue;
                if (pg) kbg[page]++; else kfg[page]++;
            }
        }
        for (q = 0; q < 16u; q++) {
            unsigned inc = (unsigned)kfg[q] + 2u * (unsigned)kbg[q], bg = kbg[q] != 0u;
            const volatile uint32_t *pw;
            if (!inc) continue;
            pw = (const volatile uint32_t *)(TILEMAP_U + q * 0x800u);
            for (i = 0; i < 1024u; i++) {
                uint32_t v = pw[i];
                if (!v) continue;
                if (v >> 16) { unsigned k = (v >> 22) & 0x7Fu; hist[k] = (uint16_t)(hist[k] + inc); if (bg) bgu[k] = 1u; }
                if (v & 0xFFFFu) { unsigned k = (v >> 6) & 0x7Fu; hist[k] = (uint16_t)(hist[k] + inc); if (bg) bgu[k] = 1u; }
            }
        }
    }
    if (0)
    for (pg = 0; pg < 2u; pg++) {                /* pg 0 = FG (0x740), 1 = BG (0x741) */
        uint16_t psel = TEXT_U[0x740u + pg];
        unsigned q;
        for (q = 0; q < 4u; q++) {               /* all four quadrant pages of the plane */
            unsigned page = (psel >> (q * 4u)) & 0xFu;
            const volatile uint16_t *pp;
            if (page > 12u) continue;
            pp = TILEMAP_U + page * 0x800u;
            for (i = 0; i < 2048u; i++) {
                uint16_t w = pp[i];
                if (w) { hist[((unsigned)w >> 6) & 0x7Fu] += pg ? 2u : 1u; if (pg) bgu[((unsigned)w >> 6) & 0x7Fu] = 1u; }
            }
        }
    }
    /* keep the current pack aside, pack afresh */
    for (i = 0; i < R60_LINES * 16u; i++) { lc0[i] = r60_lc[i]; ps0[i] = r60_pown_s[i]; pp0[i] = r60_pown_p[i]; r60_lc[i] = 0xFFFFu; }
    for (i = 0; i < NSETS * 8u; i++) { map0[i] = r60_smap[i]; r60_smap[i] = 0; }
    for (i = 0; i < NSETS; i++) { line0[i] = r60_set_line[i]; bg0[i] = r60_set_bg[i]; mid0[i] = r60_mapid[i]; deg0[i] = r60_set_degraded[i]; r60_set_line[i] = 0; r60_set_bg[i] = 0; r60_mapid[i] = (uint8_t)i; }
    for (i = 0; i < NSETS; i++) {                /* identity sets keep their pens exactly: their art must not re-bake */
        unsigned p, l;
        if (!r60_set_id[i]) continue;
        if (!line0[i] || !hist[i]) { r60_set_id[i] = 0; continue; }
        l = line0[i] - 1u;
        for (p = 0; p < 8u; p++) {
            unsigned pen = map0[i * 8u + p];
            if (!pen) continue;
            r60_lc[l * 16u + pen] = lc0[l * 16u + pen]; r60_pown_s[l * 16u + pen] = ps0[l * 16u + pen]; r60_pown_p[l * 16u + pen] = pp0[l * 16u + pen];
            r60_smap[i * 8u + p] = (uint8_t)pen;
        }
        r60_set_line[i] = line0[i]; r60_set_bg[i] = bg0[i]; r60_mapid[i] = mid0[i];
    }
    for (;;) {
        unsigned best = 0, bi = 0xFFu;
        for (i = 0; i < NSETS; i++) if (!r60_set_line[i] && hist[i] > best) { best = hist[i]; bi = i; }
        if (bi == 0xFFu) break;
        r60_pack_set(bi, bgu[bi]);
    }
    /* a resident set that moved line or map changes its art: flush. A set the old pack
     * held and this one does not (off every page now) is no change. */
    for (i = 0; i < NSETS && !changed; i++) {
        unsigned p;
        /* A NEW SCENE UNDER THE HOLD IS A CHANGE (R60PLANNEW, 2026-10-24, the green eye). The test
         * below sees only sets resident in BOTH packs, so a cut whose pages and palette land before
         * the walk has packed any of the new sets reads "no change": the old pack is restored, the
         * new sets pack on demand into the dead scene's free pens, sharing pens by colour with sets
         * the game is still cycling, and with the display up every later plan is soft and refused.
         * Whether the walk got there first was a race against the master's speed: PORTHOT2 ran the
         * face->eye plans at f1166/1167 before any eye set was resident (both restored, green skin
         * for the whole scene); the slower line packed eleven eye sets between its plans and the
         * since==1 plan adopted. Behind the blank a fresh pack costs nothing visible. */
        if (!line0[i] && r60_set_line[i] && R60_DISPHOLD_W && !r60_plan_soft) { changed = 1; break; }
        if (!line0[i] || !r60_set_line[i]) continue;
        if (line0[i] != r60_set_line[i] || (bg0[i] && !r60_set_bg[i])) { changed = 1; break; }
        for (p = 0; p < 8u; p++) if (map0[i * 8u + p] != r60_smap[i * 8u + p]) { changed = 1; break; }
    }
    if (changed && r60_plan_soft) { r60_plan_refused++; changed = 0; }   /* SOFT PLAN (sw183): the display is up, and adopting means every cell re-sent with new line
                                                                          * bits over a rotation while CRAM still holds the old lines -- sw182 eye pan f1392-1401,
                                                                          * 29,364 pixels changed in one frame, blue iris. New sets still pack on demand; the
                                                                          * re-balance waits for the next hold, where the plan runs blanked. */
    if (!changed) {                              /* keep the old pack: its maps are what the slots were baked with */
        for (i = 0; i < R60_LINES * 16u; i++) { r60_lc[i] = lc0[i]; r60_pown_s[i] = ps0[i]; r60_pown_p[i] = pp0[i]; }
        for (i = 0; i < NSETS * 8u; i++) r60_smap[i] = map0[i];
        for (i = 0; i < NSETS; i++) { r60_set_line[i] = line0[i]; r60_set_bg[i] = bg0[i]; r60_mapid[i] = mid0[i]; r60_set_degraded[i] = deg0[i]; }
#ifdef R60_DROPSTALE
        for (i = 0; i < NSETS; i++) {            /* mark, do not drop: the next set that does not fit evicts them */
            r60_set_stale[i] = (uint8_t)(r60_set_line[i] && !hist[i]);
            r60_stale_any |= r60_set_stale[i];
        }
#endif
        R60_MAP_SYNC();
        return;
    }
    r60_plan_adopted = 1;                      /* past the no-change exit: this plan re-slots */
#ifdef R60_DROPSTALE
    { unsigned z; for (z = 0; z < NSETS; z++) r60_set_stale[z] = 0; r60_stale_any = 0; }   /* the fresh pack holds no stale set */
#endif
    R60_DIAG[10] += 0x10000u;                    /* plans adopted (high 16) */
    for (i = 0; i < MD_SLOTS; i++) { md_tag[i] = 0xFFFFFFFFu; md_ref[i] = 0; md_pin[i] = 0; }
    md_tag[MD_BLANK_SLOT] = 0xFFFFFFFEu;
    r60_solid_reset();
    for (i = 0; i < 32u; i++) md_dirty[i] = 0;
    for (i = 0; i < 4096u; i++) r60_nt_shadow[i >> 11][i & 2047u] = 0xFFFFu;   /* every cell re-sent with its new slot */
    R60_MAP_SYNC();
}

/* STEP B: THE 32X PAINTS THE PLANES UNDER OUR HOLD. The canvas is world-anchored: canvas
 * x = world x - (anchor - 64), screen x = canvas x - k with k = xs_now - anchor + 64, so a
 * tile at world column wc sits at canvas x = wc * 8 - anchor + 64 for the life of the
 * anchor and the line table does the scrolling. r60_fill_cells paints every tile of
 * both planes whose canvas x-range meets [cx0, cx1) for screen rows [row0, row1): the
 * band of a first paint, the column that scrolls in, the cells under a cleared sprite
 * box. BG opaque through the direct image, FG through the overwrite image. Colours: the
 * four MD lines in 32X CRAM sets 7, 11, 15, 10 (no sampled frame's sprites used them),
 * loaded from the packet's palette block by r60_fill_cram. A full-screen paint is dead
 * at 2+ vints (sw87); a band of 7 rows is ~0.4 vint, a column ~0.03. */
#define FB_W           320u
#define FB_H           224u
#define UNC(p)         ((const volatile uint8_t *)((uint32_t)(p) | 0x20000000u))
static const uint8_t r60_fill_set[4] = { 7u, 11u, 15u, 10u };
R60CODE void r60_fill_cram(const volatile uint16_t *palblk)
{
    volatile uint16_t *cram = (volatile uint16_t *)0x20004200u;
    unsigned l, p;
    for (l = 0; l < 4u; l++)
        for (p = 0; p < 16u; p++) {
            unsigned w = palblk[l * 16u + p], r3 = (w >> 1) & 7u, g3 = (w >> 5) & 7u, b3 = (w >> 9) & 7u;
            cram[r60_fill_set[l] * 16u + p] = (uint16_t)(((b3 << 2 | b3 >> 1) << 10) | ((g3 << 2 | g3 >> 1) << 5) | (r3 << 2 | r3 >> 1));
        }
}
R60COLD void r60_fill_cells(volatile uint8_t *fbdir, volatile uint8_t *fbovr,
                            unsigned anchor, unsigned cx0, unsigned cx1, unsigned row0, unsigned row1)
{
    unsigned bank1 = r60_tile_bank1();
    const volatile uint8_t *smap = UNC(r60_smap), *sline = UNC(r60_set_line), *mid = UNC(r60_mapid);
    unsigned which;
    if (cx1 <= cx0 || row1 <= row0) return;
    for (which = 1u; which + 1u >= 1u && which < 2u; which--) {   /* 1 = BG (scr2), then 0 = FG (scr1) */
        uint16_t psel = TEXT_U[0x740u + which];
        unsigned ys = TEXT_U[0x748u + which] & 0x1FFu;
        unsigned wr0 = ys >> 3, fy = ys & 7u;
        int wbase = (int)anchor - 64;                /* world x of canvas x 0 */
        int wc_lo = ((int)cx0 + wbase) >> 3, wc_hi = ((int)cx1 - 1 + wbase) >> 3;
        unsigned r;
        int wc;
        for (r = row0; r < row1 + 1u && r < 29u; r++) {   /* +1: the fine scroll shows a 29th row */
            int y0 = (int)(r * 8u) - (int)fy;
            unsigned wr = wr0 + r;
            for (wc = wc_lo; wc <= wc_hi; wc++) {
                int cx = wc * 8 - wbase;             /* canvas x of this tile */
                unsigned q = (((unsigned)wc >> 6) & 1u) | (((wr >> 5) & 1u) << 1);
                unsigned page = (psel >> (q * 4u)) & 0xFu;
                uint16_t w = page > 12u ? 0u : TILEMAP_U[page * 0x800u + (wr & 31u) * 64u + ((unsigned)wc & 63u)];
                unsigned code = r60_tile_index(w, bank1), cset = ((unsigned)w >> 6) & 0x7Fu, line, base, yy, k8;
                const uint8_t *px;
                const volatile uint8_t *map;
                unsigned pen8[8];
                if (!w) continue;
                line = sline[cset];
                if (!line) continue;
                if (cx < 0) continue;
                map = smap + (unsigned)mid[cset] * 8u;
                base = r60_fill_set[line - 1u] * 16u;
                px = r60_tile_pixels(code);
                for (k8 = 0; k8 < 8u; k8++) { unsigned m = map[k8]; pen8[k8] = which ? (m ? base + m : r60_fill_set[0] * 16u) : (k8 ? base + m : 0u); }   /* BG pixel 0 with no pen: opaque black (set 7 entry 0 = line 0 pen 0 = black), never through to the MD */
                for (yy = 0; yy < 8u; yy++) {
                    int y = y0 + (int)yy;
                    const uint8_t *rw = px + yy * 8u;
                    uint32_t a, b, v0, v1;
                    unsigned off;
                    if (y < 0 || y >= (int)FB_H) continue;
#ifdef R60_TILES4
                    a = r60_tile_row(code, yy); b = 0; (void)rw; (void)b;
                    v0 = (pen8[R60_TPEN(a, 0)] << 24) | (pen8[R60_TPEN(a, 1)] << 16) | (pen8[R60_TPEN(a, 2)] << 8) | pen8[R60_TPEN(a, 3)];
                    v1 = (pen8[R60_TPEN(a, 4)] << 24) | (pen8[R60_TPEN(a, 5)] << 16) | (pen8[R60_TPEN(a, 6)] << 8) | pen8[R60_TPEN(a, 7)];
#else
                    a = ((const uint32_t *)rw)[0]; b = ((const uint32_t *)rw)[1];
                    v0 = (pen8[(a >> 24) & 7u] << 24) | (pen8[(a >> 16) & 7u] << 16) | (pen8[(a >> 8) & 7u] << 8) | pen8[a & 7u];
                    v1 = (pen8[(b >> 24) & 7u] << 24) | (pen8[(b >> 16) & 7u] << 16) | (pen8[(b >> 8) & 7u] << 8) | pen8[b & 7u];
#endif
                    off = (unsigned)y * FB_W + (unsigned)cx;
                    if (!(cx & 3)) {
                        volatile uint32_t *d = (volatile uint32_t *)((which ? fbdir : fbovr) + off);
                        d[0] = v0; d[1] = v1;
                    } else if (!(cx & 1)) {
                        volatile uint16_t *d = (volatile uint16_t *)((which ? fbdir : fbovr) + off);
                        d[0] = (uint16_t)(v0 >> 16); d[1] = (uint16_t)v0; d[2] = (uint16_t)(v1 >> 16); d[3] = (uint16_t)v1;
                    } else {
                        volatile uint8_t *d = (which ? fbdir : fbovr) + off;
                        d[0] = (uint8_t)(v0 >> 24); d[1] = (uint8_t)(v0 >> 16); d[2] = (uint8_t)(v0 >> 8); d[3] = (uint8_t)v0;
                        d[4] = (uint8_t)(v1 >> 24); d[5] = (uint8_t)(v1 >> 16); d[6] = (uint8_t)(v1 >> 8); d[7] = (uint8_t)v1;
                    }
                }
            }
        }
    }
}

/* the MD CRAM word of line l pen p as the palette block carries it (the commit paints the
 * 32X fill sets from this under mode 2) */
R60CODE uint16_t r60_fill_mdword(unsigned l, unsigned p)
{
    /* through the uncached alias: the commit may run on the other CPU, whose cached copy
     * of these tables is stale (sw96: entry 177 read 29,27,5 for a pen whose colour was
     * 29,21,17; the same class as r60_frame in the slave) */
    const volatile uint16_t *lc = (const volatile uint16_t *)((uint32_t)r60_lc | 0x20000000u);
    const volatile uint8_t *ps = UNC(r60_pown_s), *pp = UNC(r60_pown_p);
    uint16_t q = 0u;
    if (p && l < R60_LINES && lc[l * 16u + p] != 0xFFFFu)
        q = r60_quant(PAL_SH[ps[l * 16u + p] * 8u + pp[l * 16u + p]]);
    return (uint16_t)(((q >> 6) << 9) | (((q >> 3) & 7u) << 5) | ((q & 7u) << 1));
}
