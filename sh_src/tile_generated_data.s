! Exact MD-ready tile patterns generated from observed live renderer maps.
! The blobs are build inputs, not source: tools/tile_generation_map.py emits them and
! R60TILEGENLOOKUP/R60TILEGENPATTERNS copy them beside this file in the shadow tree.
        .ifdef R60_TILE_GENERATED
        .section .rodata.tile_generated,"a"
        .align  4
        .global _r60_tile_generated_lookup
_r60_tile_generated_lookup:
        .incbin "tile_generated_lookup.bin"
        .global _r60_tile_generated_lookup_end
_r60_tile_generated_lookup_end:
        .align  4
        .global _r60_tile_generated_patterns
_r60_tile_generated_patterns:
        .incbin "tile_generated_patterns.bin"
        .global _r60_tile_generated_patterns_end
_r60_tile_generated_patterns_end:
        .endif
