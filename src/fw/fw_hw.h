/* wide view controller: the hardware it talks to (memory map), or a host model of it */
#ifndef FW_HW_H
#define FW_HW_H
#include <stdint.h>

#define FW_W 640     /* the view in NES pixels, docked: 640x360, 16:9 */
#define FW_W_HH 400  /* handheld: 400x360, 10:9 (the camera keeps this narrower view inside the rooms itself) */
#define FW_H 360

#ifdef FW_HOST
/* host build: the test harness supplies these */
uint8_t hw_prg(int bank, uint32_t a);       /* banks 0-2 at $8000-$BFFF (the only ones the maps use), bank 7 only $C9F4-$CA13 */
uint8_t hw_nt(int i);                       /* physical nametable RAM, 2 KB */
void hw_tmap(int idx, int val);             /* tile map entry {palette, tile} at ty * 256 + tx */
#else
#define HW_PRG   ((volatile uint8_t *)0x10000000)   /* bank * 0x4000 + offset, banks 0-2 */
#define HW_TBL   ((volatile uint8_t *)0x10020000)   /* bank 7 $C9F4-$CA13 */
#define HW_NT    ((volatile uint8_t *)0x20000000)
#define HW_IO    ((volatile uint32_t *)0x30000000)
#define HW_TMAP  ((volatile uint32_t *)0x40000000)
#define HW_CHR   ((volatile uint32_t *)0x50000000)   /* 3.0: CHR copy, one byte per word (package mode loader) */
static inline uint8_t hw_prg(int bank, uint32_t a)
{
    if (bank < 3)
        return HW_PRG[(uint32_t)bank * 0x4000 + (a & 0x3FFF)];
    if (bank == 7 && a >= 0xC9F4 && a < 0xCA14)
        return HW_TBL[a - 0xC9F4];
    return 0;
}
static inline uint8_t hw_nt(int i) { return HW_NT[i]; }
static inline void hw_tmap(int idx, int val) { HW_TMAP[idx] = (uint32_t)val; }
/* IO registers (word index) */
#define IO_SNAPCNT 0    /* r: counts the game's scroll writes ($2005), each one takes a snapshot */
#define IO_AREA    1    /* r: snapshot of RAM $14 */
#define IO_CAMX    2    /* r: $1C | $1D << 8 */
#define IO_CAMY    3    /* r: $1E | $1F << 8 */
#define IO_PLX     4    /* r: $402 | $403 << 8 */
#define IO_PLY     5    /* r: $404 | $405 << 8 */
#define IO_SCROLL  6    /* r: $FD | $FC << 8 | $F1 << 16 */
#define IO_STATUS  7    /* r: mirroring (bits 0-1), background on (2), ROM loaded (3), docked (4) */
#define IO_FRAME   8    /* r: counts NES frames, one more at the start of each vertical blank (line 241) */
#define IO_LINE    9    /* r: the NES scanline now (0-261) */
#define IO_LOADS   10   /* r: counts finished save-state loads (and wakes from sleep) */
#define IO_NTAREA  11   /* r: nametable writes since the game last wrote $14, saturating at 65535 */
#define IO_GAME    12   /* r: the game, from the ROM's fingerprint: 1 Blaster Master, 2 Metroid, 0 another game */
/* 3.0: game packages */
#define IO_FP      13   /* r: device fingerprint of the whole PRG (rotate left 5, xor each byte) */
#define IO_FPN     15   /* r: PRG bytes in it */
#define IO_HDR     14   /* r: iNES header bytes 4 (PRG 16 KB units), 5 (CHR 8 KB units), 6, 7 (bits 7-0, 15-8, 23-16, 31-24) */
#define IO_PKG     24   /* r: bit 0 packages supported, 1 DMA busy, 2 copies writable, 3 package mode, 4 watchdog
                           fault, 5 the Pocket has finished loading the data slots */
#define PKG_PRESENT 1u
#define PKG_DM_BUSY 2u
#define PKG_FAULT   16u
#define PKG_SLOTS_DONE 32u
#define PKG_SESSION 64u   /* candidate: the core reports slot 13 per load */
#define PKG_FRESH   128u  /* candidate: slot 13 was written in this load */
#define PKG_HELD    256u  /* candidate: the core holds the game until the program lets it go (PKG_CTL_GO) */
#define PKG_HOLDS   512u  /* candidate: this core holds games for their package */
#define PKG_SSBUSY  1024u /* candidate: a save state, a load or a wake is running (nes.v savestate_busy) */
#define PKG_CTL_GO  8u    /* candidate: IO_PKG_CTL bit 3: let the held game go */
#define IO_CAPSET   31    /* candidate: w: set a captured byte: {slot[11:8], value[7:0]} */
#define NES_CPU_RAM 0x380000u   /* SDRAM byte addresses of the NES's own RAM and of its CHR RAM */
#define NES_CHR_RAM 0x200000u
#define IO_PKG_SIZE 16    /* candidate: r: slot 13's size in this load */
#define IO_PKG_COUNT 17   /* candidate: r: its bytes written in this load */
#define IO_DMA_LO  25   /* r: the 8 bytes the last DMA read, 0-3 */
#define IO_DMA_HI  26   /* r: ... 4-7 */
#define IO_VX      16   /* w: the view (16-bit signed) */
#define IO_VY      17
#define IO_CX      18
#define IO_CY      19
#define IO_REG_LO  20
#define IO_REG_HI  21
#define IO_COMMIT  22   /* w: bit 0 = show the wide view, bit 1 = one solid colour (Metroid's short blanks);
                         the values go live at the next video frame. In package mode it must be written every
                         frame: 180 frames without it and the watchdog switches the package off. */
#define IO_PKG_CTL 23   /* w: bit 0 copies writable, bit 1 package mode (game 0 only) */
#define IO_CAP     24   /* w: {slot[15:12], RAM address[10:0]} captured at each $2005 write in package mode */
#define IO_CAMCFG  25   /* w: camera: xsh[2:0], ysh[6:4], rows of 240[8], program camera (IO_CX/IO_CY)[9] */
#define IO_CHRCFG  26   /* w: CHR: base bank[4:0], CHR RAM[8] */
#define IO_HUD     27   /* w: HUD box x[15:0], y[31:16] */
#define IO_DMA_SRC 28   /* w: SDRAM byte address, 8-aligned */
#define IO_DMA_GO  29   /* w: read those 8 bytes (poll IO_PKG bit 1) */
#define IO_WFLAGS  30   /* w: bit 0 no room grid */
#endif
#endif
