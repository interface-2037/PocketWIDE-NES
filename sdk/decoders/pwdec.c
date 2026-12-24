/* Generic map decoder for PocketWIDE NES packages (SDK, Phase 2). One precompiled program for every game whose
 * map is in a supported family (pwdec.h); `pwnes make` appends the game's parameters to it. It runs on the frozen
 * 3.0 core (beta2) from the PRG copy like any package program. Every read is bounded: a bad parameter or map paints
 * nothing and leaves the plain picture. */
#include <stdint.h>
#include "fw_hw.h"
#include "pwdec.h"

extern const struct pwdp _params;
#define P (&_params)
#define COPY ((volatile uint8_t *)0x10000000)
#define COPY_SIZE 0xC000u

static uint8_t rd(uint32_t off) { return off < COPY_SIZE ? COPY[off] : 0; }
static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void put(int x, int y, uint32_t tile, uint32_t pal) { HW_TMAP[(y & 255) * 256 + (x & 255)] = (pal & 3) << 8 | (tile & 255); }

static uint32_t pal_of(uint32_t lv, int x, int y, uint32_t idx)
{
    if (P->pal_mode == 1) {
        for (uint32_t i = 0; i < P->nbands && i < PWDP_BANDS; i++)
            if ((uint32_t)y < P->band_end[i]) return P->band_pal[i];
        return 0;
    }
    if (P->pal_mode == 2) return rd(P->level_off[lv] + P->pal_off + idx);
    (void)x;
    return P->pal_fixed;
}

static int paint_level(uint32_t lv, int W, int H)
{
    uint32_t base = P->level_off[lv];
    if (P->format == FMT_TILEMAP) {
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                uint32_t idx = P->tm_order ? (uint32_t)x * P->tm_line + (uint32_t)y : (uint32_t)y * P->tm_line + (uint32_t)x;
                put(x, y, rd(base + idx), pal_of(lv, x, y, idx));
            }
        return 1;
    }
    if (P->format == FMT_RLE_ROWS) {
        uint32_t p = base + P->rle_skip;
        for (int y = 0; y < H; y++) {
            int x = 0;
            for (;;) {
                if (p + 3 > COPY_SIZE) return 0;
                int n = rd(p);
                if (n == 0) { p++; break; }
                uint32_t t = rd(p + 1), pal = rd(p + 2);
                p += 3;
                for (int k = 0; k < n && x < W; k++, x++) put(x, y, t, pal);
            }
            if (x != W) return 0;
        }
        return 1;
    }
    if (P->format == FMT_METATILE_ROOMS) {
        int rw = (int)P->room_w * 2, rh = (int)P->room_h * 2;
        uint32_t gw = 0, gh = 0;                      /* this level's grid, from its size in tiles */
        for (int t = rw; t <= W; t += rw) gw++;
        for (int t = rh; t <= H; t += rh) gh++;
        for (uint32_t gy = 0; gy < gh; gy++)
            for (uint32_t gx = 0; gx < gw; gx++) {
                uint32_t room = rd(base + gy * gw + gx);
                for (int my = 0; my < (int)P->room_h; my++)
                    for (int mx = 0; mx < (int)P->room_w; mx++) {
                        int x = (int)gx * rw + mx * 2, y = (int)gy * rh + my * 2;
                        if (room == 0xFF) {
                            put(x, y, P->empty_tile, P->empty_pal); put(x + 1, y, P->empty_tile, P->empty_pal);
                            put(x, y + 1, P->empty_tile, P->empty_pal); put(x + 1, y + 1, P->empty_tile, P->empty_pal);
                            continue;
                        }
                        uint32_t m = rd(P->rooms_off + room * P->room_stride + (uint32_t)(my * (int)P->room_w + mx));
                        uint32_t d = P->mt_defs + m * P->mt_stride;
                        uint32_t pal = rd(d + 4);
                        put(x, y, rd(d), pal); put(x + 1, y, rd(d + 1), pal);
                        put(x, y + 1, rd(d + 2), pal); put(x + 1, y + 1, rd(d + 3), pal);
                    }
            }
        return 1;
    }
    return 0;
}

static int paint(uint32_t lv, int W, int H)
{
    int f = (int)P->fill_rows;
    for (int x = 0; x < 256; x++) {
        for (int y = -f; y < 0; y++) put(x, y, P->above_tile, P->above_pal);
        for (int y = H; y < H + f; y++) put(x, y, P->below_tile, P->below_pal);
        if (x >= W)
            for (int y = 0; y < H; y++) put(x, y, P->side_tile, P->side_pal);
    }
    if (!paint_level(lv, W, H)) return 0;
    if (P->banner_len && P->banner_repeat)
        for (int x0 = 0; x0 < 256; x0 += (int)P->banner_repeat)
            for (uint32_t i = 0; i < P->banner_len && i < PWDP_BANNER && x0 + (int)i < 256; i++)   /* no wrap */
                if (P->banner[i] != 0xFFFF) put(x0 + (int)i, P->banner_row, P->banner[i], P->banner_pal);
    return 1;
}

static uint32_t slot(uint32_t s)
{
    switch (s) {
    case 0: return HW_IO[IO_AREA] & 0xFF;
    case 1: return HW_IO[IO_CAMX] & 0xFF;      case 2: return HW_IO[IO_CAMX] >> 8 & 0xFF;
    case 3: return HW_IO[IO_CAMY] & 0xFF;      case 4: return HW_IO[IO_CAMY] >> 8 & 0xFF;
    case 5: return HW_IO[IO_PLX] & 0xFF;       case 6: return HW_IO[IO_PLX] >> 8 & 0xFF;
    case 7: return HW_IO[IO_PLY] & 0xFF;       case 8: return HW_IO[IO_PLY] >> 8 & 0xFF;
    case 9: return HW_IO[IO_SCROLL] >> 16 & 0xFF; case 10: return HW_IO[IO_SCROLL] >> 8 & 0xFF;
    case 11: return HW_IO[IO_SCROLL] & 0xFF;
    default: return 0;
    }
}

static int level_for(uint32_t area)
{
    for (uint32_t i = 0; i < P->nlevels && i < PWDP_LEVELS; i++)
        if (P->level_area[i] == 0xFFFFFFFFu || P->level_area[i] == area) return (int)i;
    return -1;
}

void pkg_main(void)
{
    int ok = P->magic == PWDP_MAGIC && P->version == PWDP_VERSION && P->nlevels >= 1 && P->nlevels <= PWDP_LEVELS;
    int shown = -1, W = 0, H = 0, good = 0;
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
        int lv = ok && HW_IO[IO_SNAPCNT] != 0 ? level_for(slot(0)) : -1;
        if (lv >= 0 && lv != shown) {                 /* a new level: paint it (the view stays off meanwhile) */
            HW_IO[IO_COMMIT] = 0;
            W = (int)(P->level_w[lv] ? P->level_w[lv] : 0);
            H = (int)(P->level_h[lv] ? P->level_h[lv] : 0);
            good = W > 0 && W <= 256 && H > 0 && H <= 256 && paint((uint32_t)lv, W, H);
            shown = lv;
            continue;
        }
        if (lv < 0 || !good || !(st & 4)) {
            HW_IO[IO_COMMIT] = 0;                     /* every frame, so the watchdog knows we're alive */
            continue;
        }
        uint32_t a = HW_IO[IO_CAMX], b = HW_IO[IO_CAMY];
        int cx = (int)((a & 0xFFFF) >> P->xsh) & (int)(P->xmask ? P->xmask : 0x7FF);
        int cy = P->yrows == 2 ? 0 : P->yrows ? (int)(b >> 8 & 0xFF) * 240 + (int)(b & 0xFF) : (int)((b & 0xFFFF) >> P->ysh) & (int)(P->ymask ? P->ymask : 0x7FF);
        if (P->cam_mode == CAM_ROOMS) {
            cx += (int)(slot(P->roomx_src) * P->room_px_w);
            cy += (int)(slot(P->roomy_src) * P->room_px_h);
            HW_IO[IO_CX] = (uint32_t)cx;
            HW_IO[IO_CY] = (uint32_t)cy;
        }
        int w = (st & 16) ? FW_W : FW_W_HH, wpx = W * 8, hpx = H * 8;
        int vx = wpx <= w ? (wpx - w) / 2 : clamp(cx + 128 - w / 2, 0, wpx - w);
        int vy = (P->view_y_mode == 1 || hpx <= FW_H) ? (hpx - FW_H) / 2 : clamp(cy + 120 - FW_H / 2, 0, hpx - FW_H);
        HW_IO[IO_VX] = (uint32_t)vx;
        HW_IO[IO_VY] = (uint32_t)vy;
        HW_IO[IO_REG_LO] = 0xFFFFFFFFu;
        HW_IO[IO_REG_HI] = 0xFFFFFFFFu;
        HW_IO[IO_COMMIT] = 1;
    }
}
