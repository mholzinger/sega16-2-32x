#ifndef R60_TILE_GENERATED_H
#define R60_TILE_GENERATED_H

/* TGM2: an exact sparse map from the renderer's live eight-pen row, plane rule and
 * physical tile code to one already-converted 32-byte Mega Drive pattern.  Unknown
 * rows and codes deliberately return NULL; r60_art_pixels then uses its scalar
 * converter, so an incomplete observed corpus changes cost, never content. */
#include <stdint.h>

#ifndef R60_TILES4
#error R60_TILE_GENERATED requires R60_TILES4 for its compact fallback source
#endif

#define R60_TGM2_MAGIC 0x54474D32u
#define R60_TGM2_MISS  0xFFFFu

struct r60_tgm2_header {
    uint32_t magic;
    uint16_t version;
    uint16_t map_count;
    uint16_t block_count;
    uint16_t pattern_count;
    uint32_t flags;
    uint32_t maps_offset;
    uint32_t index_offset;
    uint32_t entries_offset;
};

extern const uint8_t r60_tile_generated_lookup[];
extern const uint8_t r60_tile_generated_lookup_end[];
extern const uint8_t r60_tile_generated_patterns[];
extern const uint8_t r60_tile_generated_patterns_end[];

/* hits, identity misses, pen-map misses, malformed-table guards */
volatile unsigned r60_tg_stats[4];

/* A map id is only a live alias for an eight-byte row.  Cache both: palette planning
 * may reuse the id with a different row, and comparing the packed row makes that safe
 * without coupling this accelerator to the planner's invalidation paths. */
struct r60_tg_map_cache {
    uint32_t raw0, raw1;
    uint16_t live_id, generated_id;
};
static struct r60_tg_map_cache r60_tg_cached[64];
static uint32_t r60_tg_cached_valid[2];

static uint32_t r60_tg_pack_row(const uint8_t *row)
{
    uint32_t word = 0;
    unsigned i;
    for (i = 0; i < 8u; i++) word = (word << 4) | (row[i] & 15u);
    return word;
}

static unsigned r60_tg_map_id(unsigned live_id, const struct r60_tgm2_header *header)
{
    const uint32_t *maps;
    const uint32_t *raw;
    struct r60_tg_map_cache *cached;
    uint32_t raw0, raw1, row;
    unsigned i, ci;
    live_id &= 127u;
    raw = (const uint32_t *)(r60_smap + live_id * 8u);
    raw0 = raw[0]; raw1 = raw[1];
    ci = live_id & 63u;
    cached = r60_tg_cached + ci;
    if ((r60_tg_cached_valid[ci >> 5] & (1u << (ci & 31u))) &&
        cached->live_id == live_id && cached->raw0 == raw0 && cached->raw1 == raw1)
        return cached->generated_id;

    row = r60_tg_pack_row((const uint8_t *)raw);
    maps = (const uint32_t *)(r60_tile_generated_lookup + header->maps_offset);
    for (i = 0; i < header->map_count; i++) if (maps[i] == row) break;
    cached->raw0 = raw0; cached->raw1 = raw1;
    cached->live_id = (uint16_t)live_id;
    cached->generated_id = (uint16_t)(i < header->map_count ? i : R60_TGM2_MISS);
    r60_tg_cached_valid[ci >> 5] |= 1u << (ci & 31u);
    return cached->generated_id;
}

static const uint16_t *r60_tg_pattern(uint32_t tag)
{
    const struct r60_tgm2_header *header =
        (const struct r60_tgm2_header *)r60_tile_generated_lookup;
    const uint16_t *index, *entries;
    unsigned map_id, code, background, block, pattern;
    if (header->magic != R60_TGM2_MAGIC || header->version != 1u ||
        !header->map_count || header->map_count > 128u) {
        r60_tg_stats[3]++;
        return 0;
    }
    map_id = r60_tg_map_id((tag >> 16) & 127u, header);
    if (map_id == R60_TGM2_MISS) {
        r60_tg_stats[2]++;
        return 0;
    }
    code = tag & 0x3FFFu;
    background = (tag >> 15) & 1u;
    index = (const uint16_t *)(r60_tile_generated_lookup + header->index_offset);
    block = index[(map_id * 2u + background) * 256u + (code >> 6)];
    if (block == R60_TGM2_MISS || block >= header->block_count) {
        r60_tg_stats[1]++;
        return 0;
    }
    entries = (const uint16_t *)(r60_tile_generated_lookup + header->entries_offset);
    pattern = entries[block * 64u + (code & 63u)];
    if (pattern == R60_TGM2_MISS || pattern >= header->pattern_count ||
        (uintptr_t)r60_tile_generated_patterns + pattern * 32u + 32u >
            (uintptr_t)r60_tile_generated_patterns_end) {
        r60_tg_stats[1]++;
        return 0;
    }
    r60_tg_stats[0]++;
    return (const uint16_t *)(r60_tile_generated_patterns + pattern * 32u);
}

#endif
