/* Contra (USA), UNROM with CHR RAM: wide-view map program for PocketWIDE NES packages.
 *
 * Level: header (32 bytes a level, bank 2 $B319), a table of screens (run-length coded supertile numbers, 8 x 7 for the
 * side-scrolling levels, 8 x 8 with 30 tile rows shown for the climb), supertiles of 4 x 4 tiles and one attribute
 * byte each (bank 3). Screens are decoded ahead of the camera; what the NES shows now (its nametables) is copied over
 * every frame, so blown bridges and opened walls are as in the game.
 * The tiles' graphics follow the game's CHR RAM.
 * Side-scrolling levels (1, 5, 6, 7, 8): the view widens to both sides and stops at the level's ends. The climb
 * (level 3) is one screen wide: the view shows more above and below. The two bases (levels 2 and 4) are 3D rooms: the
 * normal picture. So are the title, the stage cards, demos and the game over screen.
 *
 * Facts used, all checked against the ROM and the running game (games/contra/README.md). */
#include "pk.h"

/* the PRG copy: bank 3 at 0, bank 2 $8000-$97FF at 0x4000, bank 2 $B300-$B4FF at 0x5800 */
#define BANK3(a) (ROMP + ((a) & 0x3FFF))
#define BANK2(a) (ROMP + 0x4000 + ((a) & 0x1FFF))
#define HEAD(l)  (ROMP + 0x5800 + 0x19 + ((l) << 5))

#define ROW0   40                         /* side-scrolling: the tile map row of the NES picture's row 0 */
#define ABOVE  60
#define BLANK  0u

/* captures: 0 $30 level, 1/2 $65/$64 camera in the screen and screen, 3 $FC vertical scroll, 4 $41, 5 $18 game routine,
 * 6 $2C level routine, 7 $40 kind of level, 9 $71 boss tiles loading, 10 $48 the screen that switches the graphics ($FF: done) */

static u8 scr[2][64]; static int scr_no[2];                    /* two decoded screens */
static const u8 *scr_tab, *sup, *att;
static u32 lev, vert, nscr, ready, sw;
static int lim;                                                /* how far the view may go: pixels from the level's start */
static int lead;                                               /* next supertile column (across) or tile row (up) */

static const u8 *screen(int s)
{
    u32 k = (u32)s & 1;
    if (scr_no[k] == s) return scr[k];
    u8 *d = scr[k];
    u32 a = scr_tab[s << 1] | (u32)scr_tab[(s << 1) + 1] << 8, n = vert ? 64 : 56, i = 0;
    const u8 *p = BANK2(a);
    while (i < n) {
        u32 b = *p++;
        if (b < 0x80) d[i++] = (u8)b;
        else if (b < 0xF0) { u32 v = *p++; for (b &= 0x7F; b && i < n; b--) d[i++] = (u8)v; }
        else { const u8 *q = d + ((b & 15) << 3); for (b = 8; b && i < n; b--) d[i++] = *q++; }
    }
    scr_no[k] = s;
    return d;
}

static void level_start(u32 l)
{
    const u8 *h = HEAD(l);
    lev = l; vert = h[1]; sw = h[8];
    nscr = h[0x18] + (vert ? 3u : 2u);      /* the stop screen, the one it scrolls on to, and in the climb a bit of one more */
    lim = 0;
    scr_tab = BANK2(h[2] | (u32)h[3] << 8);
    sup = BANK3(h[4] | (u32)h[5] << 8);
    att = BANK3(h[6] | (u32)h[7] << 8);
    scr_no[0] = scr_no[1] = -1;
    lead = 0; ready = 1;
}

/* one column of supertiles (7 of them) of a side-scrolling level; past the end, blank */
static void paint_supercol(int c)
{
    u32 col = (u32)c << 2 & 255;
    volatile u32 *t = &TMAP[(ROW0 + 2) << 8 | col];
    if (c < 0 || c >= (int)(nscr << 3)) {
        for (int i = 0; i < 28; i++, t += 256) t[0] = t[1] = t[2] = t[3] = BLANK;
        return;
    }
    const u8 *s = screen(c >> 3) + (c & 7);
    for (int r = 0; r < 7; r++, s += 8) {
        const u8 *d = sup + ((u32)*s << 4);
        u32 a = att[*s];
        for (int y = 0; y < 4; y++) {
            u32 p0 = (a & 3) << 8, p1 = (a >> 2 & 3) << 8;
            t[0] = p0 | d[0]; t[1] = p0 | d[1]; t[2] = p1 | d[2]; t[3] = p1 | d[3];
            d += 4; t += 256;
            if (y == 1) a >>= 4;
        }
    }
}

/* one tile row of the climb: up = rows above the bottom of the level (0 is the bottom one) */
static void paint_row(int up)
{
    volatile u32 *t = &TMAP[((u32)(29 - up) & 255) << 8];
    int s = 0, r = up;
    while (r >= 30) { r -= 30; s++; }
    if (s >= (int)nscr) { for (int i = 0; i < 32; i++) t[i] = BLANK; return; }
    r = 29 - r;
    const u8 *q = screen(s) + ((r >> 2) << 3);
    for (int c = 0; c < 8; c++, q++) {
        const u8 *d = sup + ((u32)*q << 4) + ((r & 3) << 2);
        u32 a = att[*q] >> ((r & 2) << 1), p0 = (a & 3) << 8, p1 = (a >> 2 & 3) << 8;
        t[0] = p0 | d[0]; t[1] = p0 | d[1]; t[2] = p1 | d[2]; t[3] = p1 | d[3];
        t += 4;
    }
}

/* what the NES shows, side-scrolling: 17 columns of 2 x 2 tile blocks from the screen's left edge, tile rows 0-27 */
static void overlay_h(int cam)
{
    int c = cam >> 4;
    for (int n = 17; n; n--, c++) {
        u32 nt = ((u32)c & 16) << 6, x = ((u32)c & 15) << 1, sh = x & 2;
        volatile u8 *s = NT8 + nt + x, *at = NT8 + nt + 0x3C0 + (x >> 2);
        volatile u32 *t = &TMAP[(ROW0 + 2) << 8 | ((u32)c << 1 & 255)];
        for (int i = 0; i < 7; i++) {
            u32 a = *at; at += 8;
            u32 p = (a >> sh & 3) << 8, w0 = *(volatile u16 *)s, w1 = *(volatile u16 *)(s + 32);
            t[0] = p | (w0 & 255); t[1] = p | w0 >> 8; t[256] = p | (w1 & 255); t[257] = p | w1 >> 8;
            p = (a >> (4 + sh) & 3) << 8; w0 = *(volatile u16 *)(s + 64); w1 = *(volatile u16 *)(s + 96);
            t[512] = p | (w0 & 255); t[513] = p | w0 >> 8; t[768] = p | (w1 & 255); t[769] = p | w1 >> 8;
            s += 128; t += 1024;
        }
    }
}

/* the climb: the nametable is one ring of 30 tile rows. The game writes the row above only once the screen has moved a
 * whole tile, so the partly shown top row still holds the old bottom one (a real NES shows it there), and the attributes of the
 * lowest row change with those of the new one; the ones near it now and then; the 26 rows between are right. */
static void overlay_v(int top)                       /* world pixel row of the NES picture's top (0 or less) */
{
    int w = (top >> 3) + 1, r = w;
    while (r < 0) r += 30;
    for (int n = 26; n; n--, w++) {
        volatile u32 *t = &TMAP[((u32)w & 255) << 8];
        volatile u8 *s = NT8 + (r << 5), *at = NT8 + 0x3C0 + ((r >> 2) << 3);
        if (w < 30)
            for (int c = 0; c < 8; c++) {
                u32 a = (u32)*at++ >> ((r & 2) << 1), p0 = (a & 3) << 8, p1 = (a >> 2 & 3) << 8;
                u32 q = *(volatile u32 *)s; s += 4;
                t[0] = p0 | (q & 255); t[1] = p0 | (q >> 8 & 255); t[2] = p1 | (q >> 16 & 255); t[3] = p1 | q >> 24;
                t += 4;
            }
        if (++r == 30) r = 0;
    }
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void pkg_main(void)
{
    u32 frame = HW_IO[IO_FRAME], loads = HW_IO[IO_LOADS], prev = 99, box = 0;
    ready = 0;
    for (u32 i = 0; i < 65536; i++) TMAP[i] = BLANK;
    for (;;) {
        while (HW_IO[IO_FRAME] == frame) ;
        frame = HW_IO[IO_FRAME];
        u32 snap = HW_IO[IO_SNAPCNT];
        for (;;) {
            u32 line = HW_IO[IO_LINE];
            /* a slow frame may set the scroll after the picture has started: across it still counts for that picture, up
             * and down only for the next one */
            if (HW_IO[IO_SNAPCNT] != snap || (line < 241 ? vert || line >= 20 : vert && line >= 260)) break;
        }
        u32 st = HW_IO[IO_STATUS], l = cap_area(), xy = cap_12(), game = cap_56() & 255, rout = cap_56() >> 8, kind = cap_78() & 255;
        int cam = (int)(xy & 255), sn = (int)(xy >> 8 & 255), show = 0;
        if (HW_IO[IO_LOADS] != loads) { loads = HW_IO[IO_LOADS]; ready = 0; HW_IO[IO_COMMIT] = 0; }
        /* 4 play, 8 and 9 the end of a level, 10 both players out; 5-7 wipe the screen and show the next card */
        u32 play = game == 5 && (rout == 4 || (rout >= 8 && rout <= 10));
        /* routine 2 of a level draws the stage card; the header is in RAM by then, and the map can be read ahead */
        if (l < 8 && game == 5 && (play || rout == 2 || rout == 3) && !HEAD(l)[0] && kind == 0) {
            if (!ready || lev != l || (prev < 2 || prev > rout)) {
                level_start(l);
                if (!vert) lead = ((sn << 3) + (cam >> 5)) - 8; else { lead = (sn << 5) - (sn << 1) + (cam >> 3) - 20; }
                if (vert && lead < 0) lead = 0;
                for (u32 i = 0; i < 65536; i++) TMAP[i] = BLANK;
                frame = HW_IO[IO_FRAME];
            }
        } else ready = 0;
        prev = rout;
        /* on reaching the screen before the boss the game replaces part of the tiles and the palettes ($DC80, $CCB8). What
         * comes after that screen needs the new ones: the view stops there until they are in, then opens up */
        int size = vert ? 240 : 256, pos = vert ? (sn << 8) - (sn << 4) + cam : (sn << 8) + cam;
        if (ready) {
            int pre = vert ? (int)((sw + 1) << 8) - (int)((sw + 1) << 4) : (int)((sw + 1) << 8);
            int full = vert ? pre + 240 + 16 : (int)(nscr << 8);
            u32 more = cap_9ab(), in = (more >> 8 & 255) == 0xFF && !(more >> 16 & 255);
            if (!lim) lim = in ? full : pre;
            else if (in && lim < full) lim += 2;
            if (lim < pos + size) lim = pos + size;      /* never cut the NES picture */
        }
        int w = st & 16 ? FW_W : FW_W_HH, vx, vy, cx, cy, need, target;
        if (!vert) {
            cx = (sn << 8) + cam; cy = ROW0 * 8;
            vx = clamp(cx + 128 - (w >> 1), 0, lim - w);
            vy = ROW0 * 8 - ABOVE;
            need = (vx + w + 31) >> 5; target = need + 6;
        } else {
            int up = (sn << 8) - (sn << 4) + cam;                       /* screens of 240 lines, upwards */
            cx = 0; cy = -up;
            vx = 128 - (w >> 1);
            vy = clamp(cy - ABOVE, 240 - lim, 240 - FW_H);
            need = (240 - vy + 7) >> 3; target = need + 24;
        }
        if (ready && play && (st & 4) && lead >= need) {
            show = 1;
            view_commit(vx, vy, cx, cy, 1);
            box = hudbox(cx - vx, cy - vy);
        } else HW_IO[IO_COMMIT] = 0;
        u32 done = !show;
        while (HW_IO[IO_FRAME] == frame) {
            u32 line = HW_IO[IO_LINE];
            if (!done && line >= 84 && line < 240) {
                HW_IO[IO_HUD] = box;
                if (!vert) overlay_h(cx); else overlay_v(cy);
                done = 1;
            } else if (ready && lead < target) {
                if (!vert) paint_supercol(lead); else paint_row(lead);
                lead++;
            }
        }
    }
}
