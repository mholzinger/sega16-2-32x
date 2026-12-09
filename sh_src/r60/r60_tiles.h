#ifndef R60_TILES_H
#define R60_TILES_H

/* S16B's 13-bit tile number selects a fixed 4K bank or the MCU's bank 1.
 * Cache and sample the physical art index, not the unbanked tile number.
 * See segaic16.cpp:tilemap_16b_tile_info and m_main.c's PORT_VIDEO path. */
static inline unsigned r60_tile_bank1(void)
{
    return *(const volatile unsigned char *)SDRAM_WRAM_AT(GAME_WRAM_TILE_BANKREQ) & 7u;
}

static inline unsigned r60_tile_index(unsigned code, unsigned bank1)
{
    code &= 0x1FFFu;
    if (code & 0x1000u) code = (code & 0xFFFu) + bank1 * 0x1000u;
#ifdef GAME_ALTBEASTJ
    if (code >= 0x4000u) code -= 0x2000u;
    else if (code >= 0x2000u) code = 0;
#endif
    return code & 0x3FFFu; /* the decoded ROM has 16K tiles */
}

/* THE TILE ART. game_tiles holds R60_TILE_BYTES per tile: 64 (one byte a pixel) or, under
 * R60TILES4, 32 (four bits a pixel). Under R60TILEDEDUP each distinct tile is stored once
 * and game_tile_index maps the 16K logical codes to it (tools/gen_tiles.py); pixels and
 * codes are unchanged, a draw pays one extra cart read. */
extern const uint8_t game_tiles[];
#ifdef R60_TILES4
#define R60_TILE_BYTES 32u
#else
#define R60_TILE_BYTES 64u
#endif
#ifdef R60_TILE_DEDUP
extern const uint16_t game_tile_index[];
static inline const uint8_t *r60_tile_pixels(unsigned code)
{
    return game_tiles + (unsigned)game_tile_index[code & 0x3FFFu] * R60_TILE_BYTES;
}
#else
static inline const uint8_t *r60_tile_pixels(unsigned code)
{
    return game_tiles + (code & 0x3FFFu) * R60_TILE_BYTES;
}
#endif

#ifdef R60_TILES4
/* R60TILES4: a row is one 32-bit word, eight pens 0-7, the leftmost in the top nibble.
 * R60_TPEN picks pixel x out of a row. */
static inline uint32_t r60_tile_row(unsigned code, unsigned y)
{
    return ((const uint32_t *)r60_tile_pixels(code))[y];
}
#define R60_TPEN(row, x) (((row) >> (28u - 4u * (x))) & 7u)
#endif
#endif
