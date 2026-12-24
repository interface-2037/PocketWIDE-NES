/* Mega Man (World, Mega Man Legacy Collection), UxROM with CHR RAM: wide-view map program for PocketWIDE NES packages.
 *
 * Stage data, one 16 KB bank for each of the six robot stages; Wily's four use the first four banks again, from a later
 * room on. Blocks of 2 x 2 metatiles ($8000, 4 bytes each: upper left, lower left, upper right, lower right; metatile m
 * is tiles 4m, 4m+1 below it, 4m+2, 4m+3), an attribute byte a block ($8300), rooms -> screens ($8C00), pointers to the
 * screens ($8C30), and screens of 8 x 8 blocks, column by column (the NES shows 7 1/2 of the 8 rows).
 * Runs of rooms ($8C71): rooms - 1 in bits 0-4, and how the next run joins on: $40 below, $80 above, $20 to the right.
 * That puts every room of a stage at one place on a plane, with 240 lines from a room to the one above or below (the game
 * scrolls exactly that), so the view can show the rooms around as the game would.
 * The view widens to both sides and stops at the ends of a row of rooms; a room one screen wide keeps its width and
 * shows more above and below. What the NES shows now (its nametables) is copied over every frame.
 * Blocks the player takes away (the zones of type 2 at $8E01, $8EA1) stay away: seen gone on the screen, remembered.
 * Title, stage select, the scene before Wily's stages, the ending, and the Wily Machine's room (tiles of its own, and a
 * moving background) use the normal picture.
 *
 * Facts used, all checked against the ROM and the running game (games/mm1/README.md). */
#include "pk.h"

/* the PRG copy: $8000-$8EFF of each stage bank, then $CE30-$CE57: what the game puts where a block was taken away */
#define BANKLEN 0xF00u
#define GONE (ROMP + 0x5A00)
/* Wily's stages: their first room and first run of rooms (the game's tables at $C2EB and $93A0) */
static const u8 wily_room[4] = { 24, 24, 24, 20 }, wily_run[4] = { 14, 7, 9, 9 };
#define LASTROOM 0x23u                               /* the Wily Machine's: its tiles overwrite those of the rooms before it */
#define READY 0x9141u                                /* the main loop's place while READY shows */
#define STAGEBANK 5u
#define BLANK 0u
#define NP 48

/* captures: 0 $31 stage, 1/2 $1A/$1B camera in the room and room, 3 $1E vertical scroll, 4 $26 room change,
 * 5/6 $1FE/$1FF the return address of the main loop's call, 7 $47 quake, 8 $B4 the Wily Machine moves the background,
 * 9 $42 the PRG bank the game is in */

static short wx[NP]; static signed char wy[NP];     /* where each room is, in rooms */
static u32 tag[8][8];                               /* what each place of the tile map holds: x and y of the room there */
static u8 gone[32];                                 /* blocks taken away */
static const u8 *bank, *zone;
static u32 npages, stage, ready, zones;

static u32 mul15(u32 b) { return (b << 4) - b; }

static void stage_start(u32 st)
{
    u32 b = st < 6 ? st : st - 6, pg = st < 6 ? 0 : wily_room[b];
    const u8 *r;
    int x = 0, y = 0;
    bank = ROMP + (mul15(b) << 8); npages = NP; stage = st;
    r = bank + 0xC71 + (st < 6 ? 0 : wily_run[b]);
    zone = bank + (st < 6 ? 0xE01 : 0xEA1); zones = zone[-1];
    for (u32 i = 0; i < 32; i++) gone[i] = 0;
    for (u32 i = 0; i < NP; i++) { wx[i] = (short)(200 + (i << 3) + i); wy[i] = 0; }      /* any room no run holds: on its own */
    for (;; r++) {
        u32 f = *r, n = (f & 31) + 1;
        if (f == 0xFF) break;
        while (n-- && pg < NP) { wx[pg] = (short)x++; wy[pg++] = (signed char)y; }
        x--;
        if (f & 0x40) y++; else if (f & 0x80) y--; else if (f & 0x20) x++; else break;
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

/* a room's screen: 64 blocks, column by column */
static const u8 *screen(u32 p) { u32 k = (u32)bank[0xC00 + p] << 1; return bank + ((bank[0xC30 + k] | (u32)bank[0xC31 + k] << 8) - 0x8000); }
/* a zone's block in its room */
static u32 place(const u8 *z) { return (z[2] >> 5) << 3 | z[3] >> 5; }
/* the block the game draws where one was taken away ($CE1F) */
static u32 left_there(u32 room, u32 q)
{
    u32 g = GONE[1 + stage];
    if (room != GONE[0x19 + stage] || !g) g = GONE[0xD + stage];
    return g ? g : q;
}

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
    const u8 *s = screen((u32)p);
    u32 away[2] = { 0, 0 };                      /* blocks of this room taken away: a bit each */
    for (u32 i = 0, z = 0; i < zones; i++, z += 6) if (gone[i] && zone[z + 1] == p) { u32 k = place(zone + z); away[k >> 5] |= 1u << (k & 31); }
    for (u32 c = 0, k = 0; c < 8; c++, col += 4)
        for (u32 r = 0; r < 8; r++, k++) {
            u32 q = *s++;
            if (away[k >> 5] >> (k & 31) & 1) q = left_there((u32)p, q);
            u32 a = bank[0x300 + q], y0 = row + (r << 2);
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

/* blocks taken away or back: look at those that are wholly on the screen */
static void look(u32 page, u32 fine)
{
    const u8 *z = zone;
    for (u32 i = 0; i < zones; i++, z += 6) {
        u32 rm = z[1], x = z[2];
        if (z[0] != 2 || !(rm == page ? x >= fine : rm == page + 1 && wy[rm] == wy[page] && x + 32 <= fine)) continue;
        u32 was = screen(rm)[place(z)], now = left_there(rm, was);
        u32 t = NT8[(rm & 1) << 10 | (u32)(z[3] >> 3) << 5 | x >> 3], a = ((u32)bank[was << 2] << 2) & 255, b = ((u32)bank[now << 2] << 2) & 255;
        if (t == a) gone[i] = 0; else if (t == b) gone[i] = 1;
    }
}

/* the quake (Guts Man lands): every other frame the background is 8 pixels off, up, right, down, left in turn */
static const signed char qx[4] = { 0, 8, 0, -8 }, qy[4] = { -8, 0, 8, 0 };

void pkg_main(void)
{
    u32 frame = HW_IO[IO_FRAME], loads = HW_IO[IO_LOADS], box = 0, quake = 0, last = 0, fresh = 0, was = 1;
    ready = 0;
    for (;;) {
        while (HW_IO[IO_FRAME] == frame) ;
        frame = HW_IO[IO_FRAME];
        u32 snap = HW_IO[IO_SNAPCNT];
        for (;;) {
            u32 line = HW_IO[IO_LINE];
            if (HW_IO[IO_SNAPCNT] != snap || (line >= 20 && line < 241)) break;    /* room changes: long NMIs */
        }
        u32 stat = HW_IO[IO_STATUS], st = cap_area(), xy = cap_12(), v = cap_34(), top = cap_56(), q = cap_78(), off = q >> 8 & 255;
        u32 pg = xy >> 8 & 255, fine = xy & 255, sy = v & 255, dir = v >> 8 & 255;
        int dx = 0, dy = 0;
        q &= 255;                                    /* already counted down for this frame */
        if ((q || quake == 1) && !(q & 1)) { dx = qx[q >> 1 & 3]; dy = qy[q >> 1 & 3]; }
        quake = q;
        if (HW_IO[IO_LOADS] != loads) { loads = HW_IO[IO_LOADS]; ready = fresh = 0; was = 1; last = top; }
        /* stages run in bank 5; title, stage select, game over and ending are in bank 6. In a stage the game also waits in bank 6
         * at times (the weapon menu): then its place on the stack still tells, but not after a game over, which leaves an old one there */
        u32 play = st < 10 && pg < NP && (cap_9ab() >> 16 == STAGEBANK || (was && top >= READY && top < 0x9380));
        /* a new READY sign: a new stage, or the same one again after a life is lost, with its doors shut and its blocks back */
        if (play && (!was || (top == READY && last != READY))) { ready = 0; fresh = 2; }
        was = play; last = top;
        if (!play) ready = 0; else if (!ready || stage != st) stage_start(st);
        int show = 0, w = stat & 16 ? FW_W : FW_W_HH, vx = 0, vy = 0, moving = 0, x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        if (ready) {
            int cx = (wx[pg] << 8) + (int)fine, cy = ((int)wy[pg] << 8) - ((int)wy[pg] << 4), t = (int)sy;
            vx = view_x((int)pg, cx, w);
            if (dir & 1) moving = 1;
            if (t) {                                 /* going to the room above (from line 239 up) or below */
                int to; moving = 1;
                if (dir == 1) { cy += t - 240; t = 240 - t; to = find(wx[pg], wy[pg] - 1); }
                else { cy += t; to = find(wx[pg], wy[pg] + 1); }
                if (to >= 0) { int d = view_x(to, cx, w) - vx; vx += (d * t * 273) >> 16; }
            }
            vy = cy - 60; vx += dx; vy += dy; cx += dx; cy += dy;
            x0 = vx >> 8; x1 = (vx + w - 1) >> 8; y0 = band(vy); y1 = band(vy + FW_H - 1);
            show = ((stat & 4) || fresh) && !off && !(st == 9 && pg >= LASTROOM && !dir);
            for (int x = x0; x <= x1 && show == 1; x++) for (int y = y0; y <= y1; y++) if (tag[x & 7][y & 7] != TAG(x, y)) show = fresh ? 3 : 0;
            if (fresh) fresh--;                      /* 3: the backdrop alone, for the frame it takes to paint the first rooms */
            if (show) { view_commit(vx, vy, cx, cy, (u32)show); box = hudbox(cx - vx, cy - vy); }
        }
        if (!show) HW_IO[IO_COMMIT] = 0;
        u32 done = !show;
        int px = x0 - 1, py = y0, pass = 0;          /* what shows first, then one page around it */
        px = x0;
        while (HW_IO[IO_FRAME] == frame) {
            u32 line = HW_IO[IO_LINE];
            if (!done && line >= 84 && line < 240) {
                HW_IO[IO_HUD] = box;
                if (!moving) { overlay(pg, fine, wx[pg], wy[pg]); look(pg, fine); }
                done = 1;
            } else if (ready && pass < 2) {
                if (tag[px & 7][py & 7] != TAG(px, py)) paint(px, py);
                if (++py > y1 + pass) { py = y0 - pass; if (++px > x1 + pass) { pass++; px = x0 - 1; py = y0 - 1; } }
            }
        }
    }
}
