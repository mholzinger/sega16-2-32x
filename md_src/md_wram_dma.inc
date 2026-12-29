/* Included by md_main.c. Keep 32X framebuffer reads on the 68000 even
 * during display holds, direct packets and the first pass after a cut.
 * The VDP sees only work RAM. The existing VInt/idle exclusion protects
 * this scratch row. A memory-to-VDP DMA stalls the CPU until completion. */
#define R60_DMA_WORDS 64u
static volatile uint16_t r60_dma_row[R60_DMA_WORDS] __attribute__((aligned(4)));

/* The 68000 permits longword reads on either word alignment. Use the
 * postincrement form for contiguous framebuffer reads. GCC otherwise
 * spills the volatile copy loop and stretches a level load across flips. */
static inline void r60_dma_copy(volatile uint16_t *dst, const volatile uint16_t *src,
                                unsigned words)
{
    while (words >= 8u) {
        __asm__ volatile ("move.l (%0)+,(%1)+\n\t"
                          "move.l (%0)+,(%1)+\n\t"
                          "move.l (%0)+,(%1)+\n\t"
                          "move.l (%0)+,(%1)+"
                          : "+a"(src), "+a"(dst) : : "cc", "memory");
        words -= 8u;
    }
    while (words--) *dst++ = *src++;
}

__attribute__((section(".data"), noinline))
static void r60_vram_upload(const volatile uint16_t *src, uint16_t words, uint16_t dest)
{
    /* A queued packet can go in one DMA, including a 16-tile run.
     * Direct packets use up to one name-table row per DMA. */
    const unsigned staged = ((uint32_t)src & 0xFF0000uL) == 0xFF0000uL;
    while (words) {
        uint16_t n = words;
        const volatile uint16_t *dma = src;
        if (!staged) {
            if (n > R60_DMA_WORDS) n = R60_DMA_WORDS;
            r60_dma_copy(r60_dma_row, src, n);
            dma = r60_dma_row;
        }
        uint32_t address = (uint32_t)dma >> 1;
        volatile uint16_t *ctrl = (volatile uint16_t *)VDP_CTRL_PORT;
        *ctrl = 0x8F02;
        *ctrl = (uint16_t)(0x9300u | (n & 255u));
        *ctrl = (uint16_t)(0x9400u | (n >> 8));
        *ctrl = (uint16_t)(0x9500u | (address & 255u));
        *ctrl = (uint16_t)(0x9600u | ((address >> 8) & 255u));
        *ctrl = (uint16_t)(0x9700u | ((address >> 16) & 127u));
        *vdp_ctrl_wide = ((uint32_t)(0x4000u | (dest & 0x3FFFu)) << 16)
                       | (dest >> 14) | 0x80u;
        src += n;
        dest += 2u * n;
        words -= n;
    }
}
