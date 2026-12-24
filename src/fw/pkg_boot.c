/* 3.0: the game package loader, part of the built-in map program. For a game without a built-in profile
 * (IO_GAME 0) it looks for a package (data slot 13, kept in SDRAM at 0x1E00000), checks it, copies its
 * program and the ROM windows it asks for into the copies over DMA, sets the capture and camera registers,
 * turns package mode on and runs the package's program, which never returns. If anything is wrong it returns
 * and the game runs with the plain picture. The hardware watchdog stops a package that hangs. */
#include <stdint.h>
#include "fw_hw.h"
#include "pwp.h"

volatile uint32_t pkg_status;

static uint32_t c_addr = 0xFFFFFFFFu, c_lo, c_hi;     /* the last 8 bytes read */

static void dm_read8(uint32_t a)                      /* SDRAM byte address, 8-aligned */
{
    HW_IO[IO_DMA_SRC] = a;
    HW_IO[IO_DMA_GO] = 1;
    while (HW_IO[IO_PKG] & PKG_DM_BUSY)
        ;
    c_lo = HW_IO[IO_DMA_LO];
    c_hi = HW_IO[IO_DMA_HI];
    c_addr = a;
}
static uint32_t pk_word(uint32_t off)                 /* a word of the package, 4-aligned */
{
    uint32_t a = PWP_SDRAM + (off & ~7u);
    if (a != c_addr)
        dm_read8(a);
    return (off & 4) ? c_hi : c_lo;
}
static uint8_t pk_byte(uint32_t off) { return (uint8_t)(pk_word(off & ~3u) >> (8 * (off & 3))); }

static int check(struct pwp_header *h)
{
    uint32_t *w = (uint32_t *)h;
    for (int i = 0; i < 16; i++)
        w[i] = pk_word(4u * (uint32_t)i);
    if (h->magic != PWP_MAGIC) return PWP_BADMAGIC;
    if (h->format != PWP_FORMAT || h->header_size != PWP_HDR_SIZE) return PWP_BADVER;
    if (h->total_len < PWP_HDR_SIZE + sizeof(struct pwp_config) || h->total_len > PWP_MAX_SIZE) return PWP_BADLEN;
    /* identity first: a package left in SDRAM by the previous game must not cost a CRC pass */
    uint32_t hdr = HW_IO[IO_HDR];
    if (h->fp != HW_IO[IO_FP] || h->prg_bytes != HW_IO[IO_FPN] || h->chr_bytes != ((hdr >> 8) & 0xFF) * 8192u)
        return PWP_NOTTHISROM;
    uint32_t t = h->total_len;
    if ((h->code_off | h->cfg_off | h->dma_off) & 7) return PWP_BADRANGE;
    if (h->code_len & 3 || h->code_load & 3) return PWP_BADRANGE;
    if (h->code_off > t || h->code_len > t - h->code_off) return PWP_BADRANGE;
    if (h->code_load >= PWP_COPY_PRG || h->code_len > PWP_COPY_PRG - h->code_load) return PWP_BADRANGE;
    if (h->entry < h->code_load || h->entry >= h->code_load + h->code_len || h->entry & 3) return PWP_BADRANGE;
    if (h->cfg_off > t - sizeof(struct pwp_config)) return PWP_BADRANGE;
    if (h->dma_count > 256 || h->dma_off > t || h->dma_count * 12u > t - h->dma_off) return PWP_BADRANGE;
    /* CRC-32 of everything after the header, bit by bit (no table: program RAM is nearly full) */
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = PWP_HDR_SIZE; i < t; i++) {
        crc ^= pk_byte(i);
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    if ((crc ^ 0xFFFFFFFFu) != h->crc32) return PWP_BADCRC;
    /* every DMA entry inside its copy and inside the 32 MB SDRAM */
    for (uint32_t i = 0; i < h->dma_count; i++) {
        uint32_t e = h->dma_off + 12 * i;
        uint32_t src = pk_word(e), dst = pk_word(e + 4), len = pk_word(e + 8);
        uint32_t lim = (dst & PWP_DMA_CHR) ? PWP_COPY_CHR : PWP_COPY_PRG;
        dst &= ~PWP_DMA_CHR;
        if (src & 7 || dst & 3 || len & 3 || src >= 0x2000000u || len > 0x2000000u - src || dst > lim || len > lim - dst)
            return PWP_BADRANGE;
    }
    return PWP_NONE;
}

static void dma_copy(uint32_t src, uint32_t dst, uint32_t len)   /* src: SDRAM; dst: copy offset (bit 31 CHR) */
{
    int chr = (dst & PWP_DMA_CHR) != 0;
    dst &= ~PWP_DMA_CHR;
    for (uint32_t i = 0; i < len; i += 4) {
        uint32_t a = src + i;
        if ((a & ~7u) != c_addr)
            dm_read8(a & ~7u);
        uint32_t w = (a & 4) ? c_hi : c_lo;
        if (chr) {
            for (int k = 0; k < 4; k++)
                HW_CHR[dst + i + (uint32_t)k] = (w >> (8 * k)) & 0xFF;
        } else
            *(volatile uint32_t *)((volatile uint8_t *)HW_PRG + dst + i) = w;
    }
}

/* Tries the package once. Returns its verdict if it doesn't run it. */
int pkg_try(void)
{
    struct pwp_header h;
    uint32_t st = HW_IO[IO_PKG];
    if (!(st & PKG_PRESENT)) return PWP_NONE;          /* an older core */
    if (st & PKG_FAULT) return (int)(pkg_status = PWP_FAULT);
    /* candidate: with a core that reports slot 13 per load, only a package written in this load counts, and only
     * once the Pocket has finished the load; a shorter file than its header says is refused */
    if (st & PKG_SESSION) {
        if (!(st & PKG_SLOTS_DONE)) return PWP_NOTYET;
        if (!(st & PKG_FRESH)) return (int)(pkg_status = PWP_NONE);
    }
    c_addr = 0xFFFFFFFFu;
    int r = check(&h);
    if (r == PWP_NONE && (st & PKG_SESSION) && (HW_IO[IO_PKG_SIZE] < h.total_len || HW_IO[IO_PKG_COUNT] < h.total_len))
        r = PWP_BADLEN;
    pkg_status = (uint32_t)r;
    if (r != PWP_NONE)
        return r;
    HW_IO[IO_PKG_CTL] = 1;                              /* the copies are ours to fill */
    for (uint32_t i = 0; i < h.dma_count; i++) {
        uint32_t e = h.dma_off + 12 * i;
        dma_copy(pk_word(e), pk_word(e + 4), pk_word(e + 8));
    }
    dma_copy(PWP_SDRAM + h.code_off, h.code_load, h.code_len);
    for (int i = 0; i < 12; i++) {
        uint32_t a = pk_word(h.cfg_off + 2u * (uint32_t)(i & ~1)) >> ((i & 1) * 16);
        HW_IO[IO_CAP] = ((uint32_t)i << 12) | (a & 0x7FF);
    }
    HW_IO[IO_CAMCFG] = pk_word(h.cfg_off + 24);
    HW_IO[IO_CHRCFG] = pk_word(h.cfg_off + 28);
    HW_IO[IO_HUD] = pk_word(h.cfg_off + 32);
    HW_IO[IO_WFLAGS] = pk_word(h.cfg_off + 36);
    /* candidate: a CHR RAM game's CHR copy and the captured bytes start from the game's memory as it is now (empty
     * at a fresh start; what a wake or an early state load put there otherwise), then follow the game. Package mode
     * goes on first, so a state load from then on is followed by the core itself; a load that ran during a copy
     * (review R2) may have been overwritten by it, so both are made again until none did. */
    uint32_t chrcfg = pk_word(h.cfg_off + 28);
    pkg_status = PWP_RUNNING;
    HW_IO[IO_COMMIT] = 0;
    HW_IO[IO_PKG_CTL] = 3;                              /* package mode: its captures, camera, CHR, HUD */
    if (st & PKG_HOLDS) {
        for (int pass = 0; pass < 16; pass++) {
            while (HW_IO[IO_PKG] & PKG_SSBUSY)
                ;
            uint32_t loads = HW_IO[IO_LOADS];
            c_addr = 0xFFFFFFFFu;                       /* read the game's memory afresh each pass */
            if (chrcfg & 0x100)
                dma_copy(NES_CHR_RAM, PWP_DMA_CHR, 0x2000);
            c_addr = 0xFFFFFFFFu;
            for (int i = 0; i < 12; i++) {
                uint32_t a = (pk_word(h.cfg_off + 2u * (uint32_t)(i & ~1)) >> ((i & 1) * 16)) & 0x7FF;
                uint32_t s = NES_CPU_RAM + a;
                if ((s & ~7u) != c_addr)
                    dm_read8(s & ~7u);
                uint32_t w = (s & 4) ? c_hi : c_lo;
                HW_IO[IO_CAPSET] = ((uint32_t)i << 8) | ((w >> (8 * (s & 3))) & 0xFF);
            }
            if (!(HW_IO[IO_PKG] & PKG_SSBUSY) && HW_IO[IO_LOADS] == loads)
                break;
        }
        HW_IO[IO_PKG_CTL] = 3 | PKG_CTL_GO;
    }
    ((void (*)(void))(0x10000000u + h.entry))();
    for (;;)                                            /* a package never returns; if it does, it stops here */
        ;
}
