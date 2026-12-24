/* Package program for the synthetic test game PWTEST-VSCROLL (tests/synth/make_synth.py). It runs on the frozen
 * 3.0 core from the PRG copy. Its map: run-length rows of {count, tile, palette} at PRG $9000 (copied by the DMA
 * table to the PRG copy at 0x1000), 64 x 120 tiles. Camera: x linear (RAM $30/$31), y in rows of 240 lines
 * ($33 row, $32 fine), both captured by the hardware, which also places the NES picture (sprites) from them. */
#include <stdint.h>
#include "fw_hw.h"

#define MAP ((volatile uint8_t *)0x10001000)
#define WT 64
#define HT 120

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int paint_all(void)
{
    if (MAP[0] != 'P' || MAP[1] != 'W' || MAP[2] != 'T' || MAP[3] != 'M' || MAP[4] != WT || MAP[5] != HT)
        return 0;
    uint32_t p = 6;
    for (int y = 0; y < HT; y++) {
        int x = 0;
        for (;;) {
            int n = MAP[p];
            if (n == 0) { p++; break; }
            int t = MAP[p + 1], pal = MAP[p + 2] & 3;
            p += 3;
            for (int k = 0; k < n && x < WT; k++, x++)
                HW_TMAP[(y & 255) * 256 + (x & 255)] = (uint32_t)(pal << 8 | t);
            if (p > 0x6000) return 0;           /* bounded: a broken map can't run away */
        }
        if (x != WT) return 0;
    }
    return 1;
}

void pkg_main(void)
{
    int ok = paint_all();
    uint32_t frame = HW_IO[IO_FRAME];
    for (;;) {
        while (HW_IO[IO_FRAME] == frame)
            ;
        frame = HW_IO[IO_FRAME];
        uint32_t snap = HW_IO[IO_SNAPCNT];
        for (;;) {
            uint32_t line = HW_IO[IO_LINE];
            if (HW_IO[IO_SNAPCNT] != snap || line < 241 || line >= 260)
                break;
        }
        uint32_t st = HW_IO[IO_STATUS];
        if (!ok || HW_IO[IO_SNAPCNT] == 0 || !(st & 4)) {
            HW_IO[IO_COMMIT] = 0;               /* written every frame, so the watchdog knows we're alive */
            continue;
        }
        uint32_t a = HW_IO[IO_CAMX], b = HW_IO[IO_CAMY];
        int cx = (int)(a & 0xFFFF);
        int cy = (int)(b >> 8 & 0xFF) * 240 + (int)(b & 0xFF);
        int w = (st & 16) ? FW_W : FW_W_HH;
        int vx = WT * 8 <= w ? (WT * 8 - w) / 2 : clamp(cx + 128 - w / 2, 0, WT * 8 - w);
        int vy = clamp(cy + 120 - FW_H / 2, 0, HT * 8 - FW_H);
        HW_IO[IO_VX] = (uint32_t)vx;
        HW_IO[IO_VY] = (uint32_t)vy;
        HW_IO[IO_REG_LO] = 0xFFFFFFFFu;
        HW_IO[IO_REG_HI] = 0xFFFFFFFFu;
        HW_IO[IO_COMMIT] = 1;
    }
}
