#ifndef R60_WRAM_PLANES_H
#define R60_WRAM_PLANES_H

/* FB descriptor at 0x16ffc belongs to the same bank as packets A and B.
 * The B word count covers its NT payload. Its palette has a fixed offset. */
/* Leave the cabinet smoke and audio code its own work RAM. */
#if defined(CART_FLAT) && !defined(LAUNCHER)
#define R60_WRAM_PLANES_A_MAX 1280u
#elif defined(LAUNCHER) && defined(R60_WRAM_DMA)
/* Reserve 256 bytes for DMA staging and code below the cabinet at
 * 0xFF4980. Larger packets use the direct path with WRAM staging. */
#define R60_WRAM_PLANES_A_MAX 704u
#else
#define R60_WRAM_PLANES_A_MAX 832u
#endif
#define R60_WRAM_PLANES_B_MAX 752u
#define R60_WRAM_PLANES_PALETTE 688u
#define R60_WRAM_PLANES_FLAG  0x0200u
#define R60_WRAM_PLANES_ACK   0x0400u
#define R60_WRAM_PLANES_DESC_68K 0x856ffcuL
#define R60_WRAM_PLANES_DESC_SH2 0x24016ffcuL

#endif
