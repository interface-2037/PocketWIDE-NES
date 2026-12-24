/* PocketWIDE NES game package (.pwp), format 1: the layout shared by the core's loader (pkg_boot.c),
 * package programs and the host tools (tools/pwpkg). Little-endian. Full spec: docs/PACKAGE-SPEC.md. */
#ifndef PWP_H
#define PWP_H
#include <stdint.h>

#define PWP_MAGIC      0x504E5750u   /* "PWNP" */
#define PWP_FORMAT     1u
#define PWP_HDR_SIZE   64u
#define PWP_MAX_SIZE   0x10000u      /* data slot 13 size_maximum */
#define PWP_SDRAM      0x1E00000u    /* where the core keeps it */
#define PWP_COPY_PRG   0xC000u       /* PRG copy bytes (code, ROM windows, scratch) */
#define PWP_COPY_CHR   0x10000u      /* CHR copy bytes (16 x 4 KB banks shown in the wide view) */
#define PWP_DMA_CHR    0x80000000u   /* dma.dst bit 31: the CHR copy, else the PRG copy */

struct pwp_header {             /* 64 bytes */
    uint32_t magic;             /*  0 */
    uint16_t format;            /*  4 */
    uint16_t header_size;       /*  6 */
    uint32_t total_len;         /*  8 the whole file */
    uint32_t crc32;             /* 12 CRC-32 (IEEE) of bytes 64 .. total_len-1 */
    uint32_t flags;             /* 16 reserved, 0 */
    uint32_t fp;                /* 20 device fingerprint: rotate-left-5 xor over every PRG byte */
    uint32_t prg_bytes;         /* 24 */
    uint32_t chr_bytes;         /* 28 CHR ROM bytes (0 = CHR RAM) */
    uint16_t mapper;            /* 32 */
    uint16_t submapper;         /* 34 */
    uint32_t code_off;          /* 36 file offset of the program image, 8-aligned */
    uint32_t code_len;          /* 40 bytes, multiple of 4 */
    uint32_t code_load;         /* 44 where it goes in the PRG copy (CPU address 0x1000_0000 + code_load), 4-aligned */
    uint32_t entry;             /* 48 entry point, an offset in the PRG copy inside the program */
    uint32_t cfg_off;           /* 52 file offset of the config block, 8-aligned */
    uint32_t dma_off;           /* 56 file offset of the DMA table, 8-aligned */
    uint32_t dma_count;         /* 60 entries */
};

struct pwp_config {             /* 64 bytes */
    uint16_t cap[12];           /*  0 RAM addresses ($0000-$07FF) captured at each $2005 write: area, cam x lo/hi,
                                      cam y lo/hi, 4 player bytes, 3 scroll bytes */
    uint32_t camera;            /* 24 IO 25: xsh[2:0], ysh[6:4], rows of 240[8], program camera[9] */
    uint32_t chr;               /* 28 IO 26: base bank[4:0], CHR RAM[8] */
    uint32_t hud;               /* 32 IO 27: HUD box x[15:0], y[31:16] (signed, view pixels) */
    uint32_t wflags;            /* 36 IO 30: bit 0 no room grid */
    uint32_t reserved[6];       /* 40 0 */
};

struct pwp_dma {                /* 12 bytes: copy ROM bytes out of SDRAM into a copy at start */
    uint32_t src;               /* SDRAM byte address, 8-aligned: PRG at 0, CHR ROM at 0x200000 */
    uint32_t dst;               /* offset in the copy, 4-aligned; bit 31 = CHR copy */
    uint32_t len;               /* bytes, multiple of 4 */
};

/* the loader's verdicts, kept in a word the package program and a debugger can read (fw RAM, pkg_status) */
enum { PWP_NONE = 0, PWP_BADMAGIC, PWP_BADVER, PWP_BADLEN, PWP_BADCRC, PWP_NOTTHISROM, PWP_BADRANGE, PWP_RUNNING,
       PWP_FAULT, PWP_NOTYET };   /* PWP_NOTYET (candidate): this load's slots aren't all in yet */
#endif
