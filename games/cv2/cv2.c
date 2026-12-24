/* Castlevania II: Simon's Quest (USA), MMC1 with CHR ROM: wide-view map program for PocketWIDE NES packages.
 *
 * Places: six sets of maps; a map is up to 4 x 4 screens of 8 x 7 blocks (32 x 32 pixels each), so a whole map is painted into
 * the tile map when it is entered. What the NES shows now (its nametables) is copied over it every frame, so text
 * windows, opened blocks and the like are as in the game. There is no status bar: the energy marks are sprites.
 * The view stops at the map's edges; a map smaller than the view stands in its middle.
 *
 * Facts used, all checked against the ROM and the running game (games/cv2/README.md). */
#include "pk.h"

/* the PRG copy: bank 2 at 0, bank 4 at 0x4000, $F7C0-$FBFF at 0x8000 */
#define BANK4(a) (ROMP + 0x4000 + ((a) & 0x3FFF))
#define FIX(a)   (ROMP + 0x8000 + ((a) - 0xF7C0))
#define ROW0 72                                  /* the tile map row of the map's row 0 */
#define BLANK 0u

/* captures: 0 $30 set, 1/2 $53/$54 camera across, 3/4 $56/$57 camera down (screens of 224 lines), 5/6 $70/$71 the map's header,
 * 7 $18 game state (5: in a map), 8 $2C its step (3: running, 4 to 7: day turns to night or back; 1 can be the GAME START text), 9 $21 screen off for so many frames, 10/11 $FC/$FD scroll */

static u32 mset, mhead, pos, W, H;               /* the map painted; its next column of blocks, 0xFF: done */
static const u8 *scr_tab, *attr, *tiles;

static u32 rd16(const u8 *p) { return p[0] | (u32)p[1] << 8; }
static const u8 *bank2(u32 a) { return a >= 0xF7C0 && a < 0xFC00 ? FIX(a) : ROMP + (a & 0x3FFF); }

static u32 map_start(u32 set, u32 head)
{
    if (set > 5 || !((head >= 0x8000 && head < 0xC000) || (head >= 0xF7C0 && head < 0xFC00))) return 0;
    const u8 *h = bank2(head), *b = BANK4(rd16(FIX(0xF7D1) + (set << 2)));
    W = h[0]; H = h[1]; scr_tab = h + 2; attr = b + 1; tiles = b + b[0];
    if (!W || W > 4 || !H || H > 4) return 0;
    mset = set; mhead = head; pos = 0;
    return 1;
}

/* one column of blocks of the whole map */
static void paint(void)
{
    u32 c = pos++, s = c >> 3;
    volatile u32 *t = &TMAP[ROW0 << 8 | (c << 2 & 255)];
    if (c == (W << 3) - 1) pos = 0xFF;
    const u8 *p = scr_tab + (s << 1);
    for (u32 y = 0; y < H; y++, p += W << 1) {
        const u8 *q = bank2(rd16(p)) + (c & 7);
        for (u32 r = 0; r < 7; r++, q += 8) {
            const u8 *d = tiles + ((u32)*q << 4);
            u32 a = attr[*q];
            for (u32 i = 0; i < 4; i++, d += 4, t += 256) {
                if (i == 2) a >>= 4;
                u32 p0 = (a & 3) << 8, p1 = (a >> 2 & 3) << 8;
                t[0] = p0 | d[0]; t[1] = p0 | d[1]; t[2] = p1 | d[2]; t[3] = p1 | d[3];
            }
        }
    }
}
static void clear(void) { for (u32 i = 0; i < 65536; i++) TMAP[i] = BLANK; }

/* what the NES shows. The nametables are a ring of 30 rows, and map row R is in ring row R mod 30. The rows at the picture's
 * edges share their attributes, and the top one is stale, so the ones between are copied: 26 rows from the third on. */
static void overlay(int x, int y)
{
    int c0 = x >> 3, r = (y >> 3) + 2, n = 26;
    u32 k = (u32)(r + 30);
    while (k >= 30) k -= 30;
    if (H == 1) {                                    /* one screen high: it doesn't move up or down, and all 28 rows are right, */
        if (y <= 0) r = 0;                           /* but the upper way out of a tall wood leaves the camera up to 39 lines too */
        if (r > 28) r = 28;                          /* low, and then the rows above the picture aren't loaded */
        k = (u32)r; n = 28 - r;
    }
    for (; n; n--, r++) {
        volatile u32 *row = &TMAP[(u32)(ROW0 + r) << 8];
        for (u32 c = (u32)c0 & ~1u, m = 17; m && c < W << 5; m--, c += 2) {   /* not past the map's right end */
            volatile u8 *nt = NT8 + ((c & 32) << 5);
            u32 cc = c & 31, a = nt[0x3C0 + (k >> 2 << 3) + (cc >> 2)] >> ((k & 2) << 1 | (cc & 2));
            u32 v = *(volatile u16 *)(nt + (k << 5) + cc), p = (a & 3) << 8;
            row[c & 255] = p | (v & 255); row[(c + 1) & 255] = p | v >> 8;
        }
        if (++k == 30) k = 0;
    }
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void pkg_main(void)
{
    u32 frame = HW_IO[IO_FRAME], loads = HW_IO[IO_LOADS], box = 0;
    mset = 99; mhead = 0; pos = 0xFF; W = H = 0;
    clear();
    for (;;) {
        while (HW_IO[IO_FRAME] == frame) ;
        frame = HW_IO[IO_FRAME];
        u32 snap = HW_IO[IO_SNAPCNT];
        for (;;) {
            u32 line = HW_IO[IO_LINE];
            if (HW_IO[IO_SNAPCNT] != snap || line < 241 || line >= 260) break;
        }
        u32 st = HW_IO[IO_STATUS], set = cap_area(), head = cap_56(), state = cap_78() & 255, step = cap_78() >> 8 & 255, off = cap_9ab() >> 16;
        u32 yy = cap_34(), pg = yy >> 8 & 7, show = 0, scroll = cap_9ab();
        int x = (int)(int16_t)cap_12(), y = (int)((pg << 8) - (pg << 5)) + (int)(yy & 255) - 13, vx = 0, vy = 0, d;
        /* the camera says which screen, the scroll the NES was given ($FD, $FC: made from the camera at $D2BE) says the pixel */
        x += (int8_t)((scroll & 255) - (u32)x);
        d = (int)(scroll >> 8 & 255) - y;
        while (d >= 120) d -= 240;
        while (d < -120) d += 240;
        y += d;
        if (HW_IO[IO_LOADS] != loads) { loads = HW_IO[IO_LOADS]; mset = 99; HW_IO[IO_COMMIT] = 0; }
        if (state == 5) {
            if (set != mset || head != mhead) {
                mset = 99;
                if (map_start(set, head)) { HW_IO[IO_COMMIT] = 0; clear(); frame = HW_IO[IO_FRAME]; }
            }
            if (mset != 99 && pos == 0xFF && !off && step >= 3 && step <= 7 && (st & 4)) {
                int w = st & 16 ? FW_W : FW_W_HH, mw = (int)(W << 8), mh = (int)((H << 8) - (H << 5));
                show = 1;
                vx = mw <= w ? (mw - w) >> 1 : clamp(x + 128 - (w >> 1), 0, mw - w);
                vy = mh <= FW_H ? (mh - FW_H) >> 1 : clamp(y + 120 - (FW_H >> 1), 0, mh - FW_H);
                if (vx > x) vx = x;                       /* never cut the NES picture */
                if (vx < x + 256 - w) vx = x + 256 - w;
                if (vy > y) vy = y;
                if (vy < y + 240 - FW_H) vy = y + 240 - FW_H;
                view_commit(vx, vy + ROW0 * 8, x, y + ROW0 * 8, 1);
                box = hudbox(x - vx, y - vy);
            }
        } else mset = 99;
        if (!show) HW_IO[IO_COMMIT] = 0;
        u32 done = !show;
        while (HW_IO[IO_FRAME] == frame) {
            u32 line = HW_IO[IO_LINE];
            if (!done && line >= 84 && line < 240) { HW_IO[IO_HUD] = box; overlay(x, y); done = 1; }
            else if (mset != 99 && pos != 0xFF) paint();
        }
    }
}
