/* Package program for the PWIDE DEMO (tests/demo). Runs on the frozen 3.0 core from the PRG copy.
 * Map: "PWDM", width 128, height 30, then 30 tile numbers per column (column by column), copied by the DMA table
 * from PRG $C000 to the PRG copy at 0x1000. Palette per tile row as the game's attribute table sets it.
 * Camera: x linear (RAM $30/$31, hardware capture); the world is one screen tall.
 * Above the world (the wide view is 360 lines tall, the NES picture 240) it writes a banner that is only there
 * when this package runs: "PACKAGE LOADED" in white between red stars, across the whole width. */
#include <stdint.h>
#include "fw_hw.h"

#define MAP ((volatile uint8_t *)0x10001000)
#define WT 128
#define HT 30
#define T_SKY 0x00
#define T_DIRT 0x09
#define T_STAR 0x12

static int band(int y) { return y < 8 ? 0 : y < 16 ? 3 : y < 20 ? 1 : 2; }
static void put(int x, int y, int t, int pal) { HW_TMAP[(y & 255) * 256 + (x & 255)] = (uint32_t)(pal << 8 | t); }

static int paint(void)
{
    if (MAP[0] != 'P' || MAP[1] != 'W' || MAP[2] != 'D' || MAP[3] != 'M' || MAP[4] != WT || MAP[5] != HT)
        return 0;
    for (int x = 0; x < 256; x++) {
        for (int y = -40; y < 0; y++) put(x, y, T_SKY, 0);           /* sky above the world */
        for (int y = HT; y < HT + 40; y++) put(x, y, T_DIRT, 2);    /* ground below it */
        for (int y = 0; y < HT; y++)
            put(x, y, x < WT ? MAP[6 + x * HT + y] : T_SKY, band(y));
    }
    static const char msg[] = "PACKAGE LOADED";
    for (int x = 0; x < 256; x += 20) {
        put(x, -5, T_STAR, 3);
        for (int i = 0; msg[i]; i++) put(x + 2 + i, -5, msg[i], 3);
        put(x + 17, -5, T_STAR, 3);
    }
    return 1;
}

void pkg_main(void)
{
    int ok = paint();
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
            HW_IO[IO_COMMIT] = 0;               /* every frame, so the watchdog knows we're alive */
            continue;
        }
        int cx = (int)(HW_IO[IO_CAMX] & 0xFFFF);
        int w = (st & 16) ? FW_W : FW_W_HH;
        int vx = cx + 128 - w / 2;
        if (vx < 0) vx = 0;
        if (vx > WT * 8 - w) vx = WT * 8 - w;
        HW_IO[IO_VX] = (uint32_t)vx;
        HW_IO[IO_VY] = (uint32_t)((HT * 8 - FW_H) / 2);   /* -60: the world centred, banner above */
        HW_IO[IO_REG_LO] = 0xFFFFFFFFu;
        HW_IO[IO_REG_HI] = 0xFFFFFFFFu;
        HW_IO[IO_COMMIT] = 1;
    }
}
