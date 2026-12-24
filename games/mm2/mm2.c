/* Mega Man 2 (USA), MMC1 with CHR RAM: wide-view map program for PocketWIDE NES packages.
 *
 * Stage data, one 16 KB bank for each pair of stages (stage & 7): blocks of 2 x 2 metatiles ($8000, 4 bytes each:
 * upper left, lower left, upper right, lower right; metatile m is tiles 4m, 4m+1 below it, 4m+2, 4m+3), an attribute
 * byte a block ($8400), and pages of 8 x 8 blocks, column by column ($8500; the NES shows 7 1/2 of the 8 rows).
 * Rooms ($B400): pages - 1 in bits 0-4, and how the next room joins on: $40 below, $80 above, $20 to the right. That
 * puts every page of a stage at one place on a plane, with 240 lines from a room to the one above or below (the game
 * scrolls exactly that), so the view can show the rooms around as the game would.
 * The view widens to both sides and stops at the ends of a row of rooms; a room one screen wide keeps its width and
 * shows more above and below. What the NES shows now (its nametables) is copied over every frame.
 * Title, stage select, passwords, weapon screens, the ending, and the Wily bosses drawn with a moving background
 * use the normal picture.
 *
 * Facts used, all checked against the ROM and the running game (games/mm2/README.md). */
#include "pk.h"

/* the PRG copy: $8000 up of each stage bank, and the eight room tables */
static const u16 bank_at[8] = { 0x0000, 0x1040, 0x1FC0, 0x2F40, 0x3E80, 0x4EC0, 0x5C40, 0x6740 };
static const u8 bank_pages[8] = { 45, 42, 42, 41, 45, 34, 24, 22 };
/* Wily's stages use the same banks from a later room on: that room and its page (each bank's checkpoint tables, $BB33 and $BB09) */
static const u8 wily_room[6] = { 7, 5, 14, 8, 18, 10 }, wily_page[6] = { 24, 22, 24, 22, 40, 22 };
#define ROOMS(b) (ROMP + 0x7200 + ((b) << 5))
#define BLANK 0u
#define NP 64

/* captures: 0 $2A stage, 1/2 $1F/$20 camera in the page and page, 3 $22 vertical scroll, 4 $37 room change,
 * 5/6 $1FE/$1FF the return address of the main loop's call, 7 $B1 boss, 8 $AE, 9 $B9, 10 $B6, 11 $B8 */

static short wx[NP]; static signed char wy[NP];     /* where each page is, in pages */
static u32 tag[8][8];                               /* what each place of the tile map holds: x and y of the page there */
static const u8 *bank;
static u32 npages, stage, ready;

static void stage_start(u32 st)
{
    u32 b = st & 7, pg = 0;
    const u8 *r = ROOMS(b);
    int x = 0, y = 0;
    bank = ROMP + bank_at[b]; npages = bank_pages[b]; stage = st;
    for (u32 i = 0; i < NP; i++) { wx[i] = (short)(200 + (i << 3) + i); wy[i] = 0; }      /* any page no room holds: on its own */
    for (u32 i = 0; i < 32 && r[i] != 0xFF; i++) {
        if (st >= 8 && i == wily_room[st - 8]) pg = wily_page[st - 8];
        u32 f = r[i], n = (f & 31) + 1;
        while (n-- && pg < NP) { wx[pg] = (short)x++; wy[pg++] = (signed char)y; }
        x--;
        if (f & 0x40) y++; else if (f & 0x80) y--; else if (f & 0x20) x++; else { x += 9; y = 0; }
    }
    for (u32 i = 0; i < 8; i++) for (u32 j = 0; j < 8; j++) tag[i][j] = 0;
    ready = 1;
}

static int find(int x, int y)
{
    for (u32 p = 0; p < npages; p++) if (wx[p] == x && wy[p] == y) return (int)p;
    return -1;
}

#define TAG(x, y) (((u32)(x) & 0xFFFF) << 8 | ((u32)(y) & 255) | 0x80000000u)

static void paint(int x, int y)
{
    int p = find(x, y);
    u32 row = ((u32)y << 5) - ((u32)y << 1), col = ((u32)x & 7) << 5;
    /* rows y+8 and y+9 share cells with this one */
    tag[x & 7][(y + 1) & 7] = tag[x & 7][(y + 1) & 7] == TAG(x, y - 7) || tag[x & 7][(y + 1) & 7] == TAG(x, y + 9) ? 0 : tag[x & 7][(y + 1) & 7];
    tag[x & 7][(y - 1) & 7] = tag[x & 7][(y - 1) & 7] == TAG(x, y - 9) || tag[x & 7][(y - 1) & 7] == TAG(x, y + 7) ? 0 : tag[x & 7][(y - 1) & 7];
    tag[x & 7][y & 7] = TAG(x, y);
    if (p < 0) {
        for (u32 r = 0; r < 30; r++) {
            volatile u32 *t = &TMAP[((row + r) & 255) << 8 | col];
            for (u32 i = 8; i; i--, t += 4) t[0] = t[1] = t[2] = t[3] = BLANK;
        }
        return;
    }
    const u8 *s = bank + 0x500 + ((u32)p << 6);
    for (u32 c = 0; c < 8; c++, col += 4)
        for (u32 r = 0; r < 8; r++) {
            u32 q = *s++, a = bank[0x400 + q], y0 = row + (r << 2);
            const u8 *d = bank + (q << 2);
            for (u32 h = 0; h < 2; h++, y0 += 2) {
                if (r == 7 && h) break;
                u32 p0 = (a & 3) << 8, p1 = (a & 12) << 6, m0 = p0 | (((u32)d[h] << 2) & 255), m1 = p1 | (((u32)d[h + 2] << 2) & 255);
                volatile u32 *t = &TMAP[(y0 & 255) << 8 | col], *w = &TMAP[((y0 + 1) & 255) << 8 | col];
                t[0] = m0; t[1] = m0 + 2; t[2] = m1; t[3] = m1 + 2;
                w[0] = m0 + 1; w[1] = m0 + 3; w[2] = m1 + 1; w[3] = m1 + 3;
                a >>= 4;
            }
        }
}

/* what the NES shows: the columns of 2 x 2 tile blocks in the picture (17 unless it starts on one, since the next one may
 * then belong to another room), 30 tile rows */
static void overlay(u32 page, u32 fine, int x, int y)
{
    u32 c = fine >> 4 | page << 4, col = (((u32)x & 7) << 5) + ((fine >> 4) << 1), row = ((u32)y << 5) - ((u32)y << 1);
    for (int n = fine & 15 ? 17 : 16; n; n--, c++, col += 2) {
        u32 nt = (c & 16) << 6, k = (c & 15) << 1, sh = k & 2, r = row;
        volatile u8 *s = NT8 + nt + k, *at = NT8 + nt + 0x3C0 + (k >> 2);
        for (int i = 0; i < 15; i++, r += 2, s += 64) {
            u32 a = *at >> sh; if (i & 1) { a >>= 4; at += 8; }
            u32 p = (a & 3) << 8, w0 = *(volatile u16 *)s, w1 = *(volatile u16 *)(s + 32);
            volatile u32 *t = &TMAP[(r & 255) << 8 | (col & 255)], *u = &TMAP[((r + 1) & 255) << 8 | (col & 255)];
            t[0] = p | (w0 & 255); t[1] = p | w0 >> 8; u[0] = p | (w1 & 255); u[1] = p | w1 >> 8;
        }
    }
}

/* the view's left edge for the row of rooms that page p is in; cx: the NES picture's left edge */
static int view_x(int p, int cx, int w)
{
    int l = p, r = p;
    while (l > 0 && wy[l - 1] == wy[p] && wx[l - 1] == wx[l] - 1) l--;
    while (r + 1 < NP && wy[r + 1] == wy[p] && wx[r + 1] == wx[r] + 1) r++;
    int a = wx[l] << 8, b = (wx[r] + 1) << 8, v = cx + 128 - (w >> 1);
    if (b - a <= w) return a - ((w - (b - a)) >> 1);
    return v < a ? a : v > b - w ? b - w : v;
}

static int band(int py) { int b = 0; while (py < 0) { py += 240; b--; } while (py >= 240) { py -= 240; b++; } return b; }

void pkg_main(void)
{
    u32 frame = HW_IO[IO_FRAME], loads = HW_IO[IO_LOADS], box = 0;
    ready = 0;
    for (;;) {
        while (HW_IO[IO_FRAME] == frame) ;
        frame = HW_IO[IO_FRAME];
        u32 snap = HW_IO[IO_SNAPCNT];
        for (;;) {
            u32 line = HW_IO[IO_LINE];
            if (HW_IO[IO_SNAPCNT] != snap || (line >= 20 && line < 241)) break;    /* room changes: long NMIs */
        }
        u32 stat = HW_IO[IO_STATUS], st = cap_area(), xy = cap_12(), v = cap_34(), top = cap_56(), b1 = cap_78() & 255, off = cap_9ab();
        u32 pg = xy >> 8 & 255, fine = xy & 255, sy = v & 255, dir = v >> 8 & 255;
        if (HW_IO[IO_LOADS] != loads) { loads = HW_IO[IO_LOADS]; ready = 0; }
        /* Wily's fifth stage has a main loop of its own ($8223-$8267); there $2A is a robot stage's number for 48 frames
         * while a rematch's sprites load ($839A), but the map stays */
        if (top >= 0x8223 && top < 0x8268) st = 12;
        /* the main loop's place: in a stage from the READY sign on, and while a beaten boss's stage still shows */
        u32 play = st < 14 && pg < NP && ((top >= 0x8128 && top < 0x8268) || (top >= 0xC1F0 && top < 0xC214));
        if (!play) ready = 0; else if (!ready || stage != st) stage_start(st);
        int show = 0, w = stat & 16 ? FW_W : FW_W_HH, vx = 0, vy = 0, moving = 0, x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        if (ready) {
            int cx = (wx[pg] << 8) + (int)fine, cy = ((int)wy[pg] << 8) - ((int)wy[pg] << 4), t = (int)sy;
            vx = view_x((int)pg, cx, w);
            if (t) {                                 /* going to the room above (from line 239 up) or below */
                int to; moving = 1;
                if (dir == 1) { cy += t - 240; t = 240 - t; to = find(wx[pg], wy[pg] - 1); }
                else { cy += t; to = find(wx[pg], wy[pg] + 1); }
                if (to >= 0) { int d = view_x(to, cx, w) - vx; vx += (d * t * 273) >> 16; }
            }
            vy = cy - 60;
            x0 = vx >> 8; x1 = (vx + w - 1) >> 8; y0 = band(vy); y1 = band(vy + FW_H - 1);
            show = (stat & 4) && !(off & 0xFFFF) && !(st >= 8 && b1);
            for (int x = x0; x <= x1 && show; x++) for (int y = y0; y <= y1; y++) if (tag[x & 7][y & 7] != TAG(x, y)) show = 0;
            if (show) { view_commit(vx, vy, cx, cy, 1); box = hudbox(cx - vx, cy - vy); }
        }
        if (!show) HW_IO[IO_COMMIT] = 0;
        u32 done = !show;
        int px = x0 - 1, py = y0, pass = 0;          /* what shows first, then one page around it */
        px = x0;
        while (HW_IO[IO_FRAME] == frame) {
            u32 line = HW_IO[IO_LINE];
            if (!done && line >= 84 && line < 240) {
                HW_IO[IO_HUD] = box;
                if (!moving) overlay(pg, fine, wx[pg], wy[pg]);
                done = 1;
            } else if (ready && pass < 2) {
                if (tag[px & 7][py & 7] != TAG(px, py)) paint(px, py);
                if (++py > y1 + pass) { py = y0 - pass; if (++px > x1 + pass) { pass++; px = x0 - 1; py = y0 - 1; } }
            }
        }
    }
}
