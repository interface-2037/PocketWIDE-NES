/* Castlevania (USA), UNROM with CHR RAM: wide-view map program for PocketWIDE NES packages.
 *
 * Level: 19 stages of one or two areas. An area is a list of columns of six blocks (32 x 32 pixels each, tile rows 4-27; the
 * first two rows are under the status bar), a block is an attribute byte and 4 x 4 tiles (all in bank 4). The longest
 * area is six screens, so an area is painted whole, once; what the NES shows now (its nametables) is copied over it every
 * frame, so opened walls and moving blocks are as in the game.
 * Two maps are kept, one above the other in the tile map: the area being played and the one behind the next door, so the
 * view stays wide while the game walks through a door.
 * Status bar: where the NES has it. The tile map scrolls as one, so its letters are redrawn shifted by the view's
 * sub-tile position into background tiles that no area with the same graphics uses.
 * Shown in play, through doors and at the end of a level; else the normal picture.
 *
 * Facts used, all checked against the ROM and the running game (games/cv1/README.md). */
#include "pk.h"

/* the PRG copy: bank 4 at 0, $F9D0-$FC4F at 0x4000, $C9B8-$C9E7 at 0x4280, the font (tiles $D0-$FF) at 0x4300 */
#define BANK4(a) (ROMP + ((a) & 0x3FFF))
#define TAB(a)   (ROMP + 0x4000 + ((a) - 0xF9D0))
#define START(s) (ROMP + 0x4280 + 5 + ((s) << 1))
#define FONT     ((const u32 *)(0x10000000 + 0x4300))
#define STAGES 19u

/* The NES picture stays where the core shows the plain picture, so going between the two never moves it */
#define ABOVE   60
#define TOP(h)  (8 + ((h) << 7))                 /* the tile map row of the NES picture's row 0, for each of the two maps */
#define ROWS    22u                              /* tile rows 6-27 are the level */
#define BLANK   0u

/* captures: 0 $28 stage, 1/2 $2E/$2F camera and page, 3 $46 area in the stage, 4 $1F screen off for so many frames,
 * 5 $18 game state (5 play, 8 a door, 10 the castle's gate, 12 the end of a level), 6 $19 step in it */

static u32 key[2], pos[2];                       /* stage << 1 | area of each map; next column of blocks to paint, 64: done */
static u32 cur, group, busy;                     /* busy: the other map may still be on screen */
static u8 used[256], freet[128];
static u32 nfree, old_hc[2], hud_valid[2];

static u32 rd16(const u8 *p) { return p[0] | (u32)p[1] << 8; }
static u32 group_of(u32 s) { return TAB(0xFB77)[s]; }
static u32 blocks_of(u32 s) { return rd16(TAB(0xF9D6) + (s << 1)); }
static u32 nib(const u8 *t, u32 k) { u32 v = t[k >> 1]; return k & 1 ? v & 15 : v >> 4; }
static u32 last_page(u32 k)                      /* the last screen the camera can stop at */
{
    u32 m = nib(TAB(0xFB8C), k), b = TAB(0xFC3A)[k >> 1];
    if (b != 0xFF && b >> 4 == (k & 1) && (b & 15) && (b & 15) < m) m = b & 15;     /* a boss stops it earlier */
    return m;
}
static u32 first_page(u32 k) { return (nib(TAB(0xFB9F), k) + 1) & 15; }
static const u8 *columns(u32 k) { return BANK4(rd16(BANK4(rd16(TAB(0xFAFF) + (k & ~1u))) + ((k & 1) << 1)) + 24); }
static u32 has_area(u32 k)                       /* a stage with one area has only one pointer: the next is out of the bank or not used */
{
    u32 a = rd16(BANK4(rd16(TAB(0xFAFF) + (k & ~1u))) + ((k & 1) << 1));
    return (k >> 1) < STAGES && a >= 0x7F00 && a < 0xBF00;
}

/* the background tiles no area with this stage's graphics uses, for the status bar */
static void find_free(u32 s)
{
    u32 g = group_of(s);
    for (u32 i = 0; i < 256; i++) used[i] = i == 0 || i >= 0xD0 || i >> 3 == 12;   /* $60-$67: the doors */
    for (u32 k = 0; k < STAGES * 2; k++) {
        if (group_of(k >> 1) != g || !has_area(k)) continue;
        const u8 *b = BANK4(blocks_of(k >> 1)), *c = columns(k);
        u32 first = first_page(k), n = last_page(k) + 1;
        c += (first << 5) + (first << 4);
        for (n = ((n - first) << 5) + ((n - first) << 4); n; n--, c++) {
            const u8 *d = b + ((u32)*c << 4) + *c + 1;
            for (int i = 0; i < 16; i++) used[d[i]] = 1;
        }
    }
    nfree = 0;
    for (u32 i = 1; i < 0xD0 && nfree < 128; i++) if (!used[i]) freet[nfree++] = (u8)i;
    group = g;
}

/* one column of six blocks of map h, or blank where the area doesn't reach */
static void paint(u32 h)
{
    u32 c = pos[h]++, k = key[h], col = c << 2, page = c >> 3;
    volatile u32 *t = &TMAP[(TOP(h) + 6) << 8 | col];
    if (page < first_page(k) || page > last_page(k)) {
        for (u32 i = 0; i < ROWS; i++, t += 256) t[0] = t[1] = t[2] = t[3] = BLANK;
        return;
    }
    const u8 *m = columns(k) + (c << 2) + (c << 1), *b = BANK4(blocks_of(k >> 1));
    for (u32 r = 0; r < 6; r++) {
        const u8 *d = b + ((u32)m[r] << 4) + m[r];
        u32 a = *d++;
        for (u32 y = 0; y < 4; y++, d += 4) {
            if (y == 2) a >>= 4;
            if (r == 0 && y < 2) continue;
            u32 p0 = (a & 3) << 8, p1 = (a >> 2 & 3) << 8;
            t[0] = p0 | d[0]; t[1] = p0 | d[1]; t[2] = p1 | d[2]; t[3] = p1 | d[3];
            t += 256;
        }
    }
}

/* what the NES shows: the columns of 2 x 2 tile blocks in its picture (17, or 16 when it stands on a block's edge: the next one
 * can lie past the room's end), tile rows 6-27 */
static void overlay(u32 h, int cam)
{
    u32 par = TAB(0xFBB2)[key[h] >> 1];
    int c = cam >> 4;
    for (int n = cam & 15 ? 17 : 16; n; n--, c++) {
        u32 nt = (((u32)c >> 4 ^ par) & 1) << 10, x = ((u32)c & 15) << 1, sh = x & 2;
        volatile u8 *s = NT8 + nt + (6 << 5) + x, *at = NT8 + nt + 0x3C8 + (x >> 2);
        volatile u32 *t = &TMAP[(TOP(h) + 6) << 8 | ((u32)c << 1 & 255)];
        u32 a = (u32)*at >> 4;
        for (u32 i = 0; i < 11; i++) {
            u32 p = (a >> sh & 3) << 8, w0 = *(volatile u16 *)s, w1 = *(volatile u16 *)(s + 32);
            t[0] = p | (w0 & 255); t[1] = p | w0 >> 8; t[256] = p | (w1 & 255); t[257] = p | w1 >> 8;
            s += 64; t += 512;
            if (i & 1) a >>= 4; else { at += 8; a = *at; }
        }
    }
}

/* the status bar: nametable 0, rows 2-4, at view x X0; all of it in palette 3 */
static void hud(u32 h, int vx, int x0)
{
    u32 s = (u32)vx & 7, hc = ((u32)vx >> 3) + ((u32)x0 >> 3), nf = 0;
    if (!hud_valid[h] || hc != old_hc[h])
        for (u32 r = 2; r < 5; r++) for (u32 i = 0; i < 34; i++) tput(old_hc[h] + i, TOP(h) + r, BLANK);
    old_hc[h] = hc; hud_valid[h] = 1;
    u32 ls = 8 - s, mA = 0xFFu << ls & 0xFF; mA |= mA << 8; mA |= mA << 16;
    for (u32 r = 2; r < 5; r++) {
        volatile u8 *row = NT8 + (r << 5);
        u32 prev = 0;
        for (u32 i = 0; i < 33; i++) {
            u32 c = i < 32 ? row[i] : 0, v = 0;
            if (c < 0xD0) c = 0;
            if (s == 0) v = c;
            else if (prev | c) {
                if (nf < nfree) {
                    v = freet[nf++];
                    volatile u32 *d = &HW_CHR[0x1000 + (v << 4)];
                    const u32 *A = &FONT[(prev - 0xD0) << 2], *B = &FONT[(c - 0xD0) << 2];
                    for (u32 k = 0; k < 4; k++, d += 4) {
                        u32 w = (prev ? A[k] << ls & mA : 0) | (c ? B[k] >> s & ~mA : 0);
                        d[0] = w & 255; d[1] = w >> 8 & 255; d[2] = w >> 16 & 255; d[3] = w >> 24;
                    }
                }
            }
            tput(hc + i, TOP(h) + r, v ? 0x300 | v : BLANK);
            prev = c;
        }
    }
}

void pkg_main(void)
{
    u32 frame = HW_IO[IO_FRAME], loads = HW_IO[IO_LOADS], box = 0;
    key[0] = key[1] = 0xFF; pos[0] = pos[1] = 64; cur = 0; group = 0xFF; busy = 0; hud_valid[0] = hud_valid[1] = 0;
    for (u32 i = 0; i < 65536; i++) TMAP[i] = BLANK;
    for (;;) {
        while (HW_IO[IO_FRAME] == frame) ;
        frame = HW_IO[IO_FRAME];
        u32 snap = HW_IO[IO_SNAPCNT];
        for (;;) {
            u32 line = HW_IO[IO_LINE];
            if (HW_IO[IO_SNAPCNT] != snap || line < 241 || line >= 260) break;
        }
        u32 st = HW_IO[IO_STATUS], s = cap_area(), ys = cap_34(), state = cap_56() & 255, k = s << 1 | (ys & 1);
        int cam = (int)cap_12(), show = 0, vx = 0;
        if (HW_IO[IO_LOADS] != loads) { loads = HW_IO[IO_LOADS]; key[0] = key[1] = 0xFF; group = 0xFF; HW_IO[IO_COMMIT] = 0; }
        u32 w = st & 16 ? FW_W : FW_W_HH;
        int x0 = (int)(w >> 1) - 128;
        if (s < STAGES && has_area(k)) {
            if (group != group_of(s)) { HW_IO[IO_COMMIT] = 0; find_free(s); frame = HW_IO[IO_FRAME]; }
            if (key[cur] != k) {
                cur ^= 1; busy = 1;
                if (key[cur] != k) { key[cur] = k; pos[cur] = 0; }
            }
            if (pos[cur] == 64 && (state == 5 || state == 8 || state == 10 || state == 12) && !(ys >> 8) && (st & 4)) {
                show = 1;
                vx = cam - x0;
                int vy = (int)(TOP(cur) << 3) - ABOVE;
                view_commit(vx, vy, cam, vy + ABOVE, 1);
                box = hudbox(x0, ABOVE);
            }
            /* the area behind the next door */
            u32 o = cur ^ 1, n = (s + 1) << 1 | (START(s + 1)[1] & 1);
            if (pos[cur] == 64 && s + 1 < STAGES && has_area(n) && key[o] != n) { key[o] = n; pos[o] = 0; }
        }
        if (!show) HW_IO[IO_COMMIT] = 0;
        /* after the game's vertical blank: the status bar (this view frame shows it at NES lines 203-215); then, once the last
         * view frame is out (line 83), the nametables and the HUD box */
        u32 done = show ? 0 : 2;
        while (HW_IO[IO_FRAME] == frame) {
            u32 line = HW_IO[IO_LINE];
            if (line >= 84 && line < 240) busy = 0;
            if (done == 0 && line < 200) { hud(cur, vx, x0); done = 1; }
            else if (done == 1 && line >= 84 && line < 240) { HW_IO[IO_HUD] = box; overlay(cur, cam); done = 2; }
            else if (pos[cur] < 64) paint(cur);
            else if (!busy && pos[cur ^ 1] < 64 && key[cur ^ 1] != 0xFF) paint(cur ^ 1);
        }
    }
}
