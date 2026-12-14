/* wide view controller logic: Blaster Master's area map, the camera and the room mask for the
 * 16:9 view. A hardware port of port/fullmap.c's fm_update (same rules, same numbers), for a small
 * RISC-V core inside the Pocket's FPGA. Built for the host too, so a test can hold it against the port. */
#include "fw_core.h"

#define WORLD 2048
#ifndef FW_PUBLISH
#define FW_PUBLISH(o) ((void)0)   /* the hardware build sends the view out here, before the slow map test */
#endif

static int grid_area = -1;
#define FW_REDRAW 900   /* nametable writes that make a full new screen (32 x 28 visible tiles) */
static int stale_x = -1, stale_y, stale_frames;
static int live, cur_vx, cur_vy, map_ok;
static int bank;
static uint16_t ptr[6];               /* palette, metatile attributes, metatiles, chunks, blocks, map */
static uint32_t mt_tiles[256];        /* the area's metatiles: 4 tiles, top-left in the low byte */
static uint8_t mt_pal[256];
static uint8_t mask[16];              /* scroll mask: 8 rows of top walls, 8 of left walls */

/* blocks the game changed (opened doors, destroyed blocks): key = block row * 128 + block column */
#define MODS 256
static uint16_t mod_key[MODS];        /* 0xFFFF = empty */
static uint32_t mod_tiles[MODS];
static uint8_t mod_pal[MODS];

static int pos(int raw) { return (raw & 0x7FFF) >> 4; }
static int wrap(int v) { return v & (WORLD - 1); }

static uint8_t rom(int b, uint32_t a) { return b < 8 ? hw_prg(b, a) : 0; }
static uint8_t data(int b, uint32_t a) { return a >= 0x8000 && a < 0xC000 ? rom(b, a) : 0; }
static uint16_t word(int b, uint32_t a) { return (uint16_t)(rom(b, a) | rom(b, a + 1) << 8); }
static int resource(uint8_t r, uint16_t *p) { *p = word(r >> 4, 0x8000 + (r & 0x0F) * 2); return r >> 4; }

/* the metatile at block (by, bx) of the area map (by, bx: 0-127). A map cell is 4 x 4 blocks and a
 * chunk 2 x 2, so the last cell and chunk read are kept: painting a row reads each about once. */
static int cell_key = -1, cell_val, chunk_key = -1, chunk_val;
#ifdef FW_HOST
#define mbyte(a) data(bank, (a))
#else
/* the map tables' bank, read directly ($8000-$BFFF; anything else reads 0, as data() does) */
static const volatile uint8_t *mbase;
static inline uint8_t mbyte(uint32_t a) { return a - 0x8000u < 0x4000u && mbase ? mbase[a - 0x8000u] : 0; }
#endif
static inline __attribute__((always_inline)) int map_mt(int by, int bx)
{
    int ck = (by >> 2) << 5 | bx >> 2;
    if (ck != cell_key) {
        cell_key = ck;
        cell_val = mbyte(ptr[5] + (uint32_t)ck);
    }
    int hk = ck << 2 | (by & 2) | (bx >> 1 & 1);
    if (hk != chunk_key) {
        chunk_key = hk;
        chunk_val = mbyte(ptr[4] + ((uint32_t)cell_val << 2) + ((by & 2) | (bx >> 1 & 1)));
    }
    return mbyte(ptr[3] + ((uint32_t)chunk_val << 2) + ((by & 1) << 1) + (bx & 1));
}

/* no multiply: rv32i has none, and the software one cost more than the rest of a block's paint */
static int nmods;
static int mod_find(int key)
{
    int h = (key ^ key >> 8 ^ key >> 4) & (MODS - 1);
    for (int n = 0; n < MODS; n++, h = (h + 1) & (MODS - 1))
        if (mod_key[h] == key || mod_key[h] == 0xFFFF)
            return h;
    return -1;
}

/* the block's four tiles and palette as the map stands now */
static inline __attribute__((always_inline)) uint32_t block_now(int by, int bx, int *pal)
{
    if (nmods) {
        int h = mod_find(by * 128 + bx);
        if (h >= 0 && mod_key[h] == by * 128 + bx) {
            *pal = mod_pal[h];
            return mod_tiles[h];
        }
    }
    int mt = map_mt(by, bx);
    *pal = mt_pal[mt];
    return mt_tiles[mt];
}

static void put_block(int by, int bx, uint32_t t, int pal)
{
    int i = (by * 2) * 256 + bx * 2;
    hw_tmap(i, pal << 8 | (t & 0xFF));
    hw_tmap(i + 1, pal << 8 | (t >> 8 & 0xFF));
    hw_tmap(i + 256, pal << 8 | (t >> 16 & 0xFF));
    hw_tmap(i + 257, pal << 8 | (t >> 24));
}

/* painting the area's tile map: the view's blocks just before it shows (paint_view), the rest a few
 * at a time while the program waits for the next frame (fw_idle), outward from where the area began */
static int fill_k = 128, fill_j, fill_cx, fill_cy, vw_ok, vw_x0, vw_y0, vw_x1, vw_y1;

static void paint(int by, int bx)
{
    int pal;
    uint32_t t = block_now(by & 127, bx & 127, &pal);
    put_block(by & 127, bx & 127, t, pal);
}

static int fan(int k) { return (k & 1) ? (k + 1) >> 1 : -(k >> 1); }   /* 0, 1, -1, 2, -2 ... 64 */

/* the view expected next frame (set while the map waits to show), painted first by fw_idle */
static int pr_on, pr_x0, pr_y0, pr_x1, pr_y1, pr_x, pr_y;

/* paints up to n more blocks of the area; returns 1 while blocks are left */
int fw_idle(int n)
{
    while (pr_on && n > 0) {
        if (!(vw_ok && pr_x >= vw_x0 && pr_x <= vw_x1 && pr_y >= vw_y0 && pr_y <= vw_y1)) {
            paint(pr_y, pr_x);           /* blocks already painted for the view are skipped */
            n--;
        }
        if (++pr_x > pr_x1) {
            pr_x = pr_x0;
            if (++pr_y > pr_y1) {
                pr_on = 0;                /* the expected view is painted: paint_view starts from it */
                vw_ok = 1;
                vw_x0 = pr_x0; vw_y0 = pr_y0; vw_x1 = pr_x1; vw_y1 = pr_y1;
            }
        }
    }
    while (fill_k < 128 && n-- > 0) {
        paint(fill_cy + fan(fill_k), fill_cx + fan(fill_j));
        if (++fill_j == 128) {
            fill_j = 0;
            fill_k++;
        }
    }
    return fill_k < 128;
}

/* the blocks under the view (one block of margin), painted before it shows; once the view has been
 * painted, only the strips it moves onto */
#define AHEAD 4   /* blocks of margin painted ahead of the view, so a moving view rarely needs painting */

static int has(int x0, int y0, int x1, int y1, int bx, int by) { return bx >= x0 && bx <= x1 && by >= y0 && by <= y1; }

/* the view to paint ahead: queued for fw_idle unless it is already painted or queued */
static void expect_view(int vx, int vy, int w, int h)
{
    int x0 = (vx >> 4) - AHEAD, y0 = (vy >> 4) - AHEAD, x1 = ((vx + w - 1) >> 4) + AHEAD, y1 = ((vy + h - 1) >> 4) + AHEAD;
    if (vw_ok && x0 + 2 >= vw_x0 && x1 - 2 <= vw_x1 && y0 + 2 >= vw_y0 && y1 - 2 <= vw_y1)
        return;                           /* still two blocks of painted margin all round */
    if (pr_on && x0 == pr_x0 && y0 == pr_y0 && x1 == pr_x1 && y1 == pr_y1)
        return;
    pr_on = 1;
    pr_x0 = pr_x = x0; pr_y0 = pr_y = y0; pr_x1 = x1; pr_y1 = y1;
}

/* the blocks under the view (one block of margin), painted before it shows. Usually they already are
 * (painted ahead while waiting), and the test costs nothing: the view has to be committed early in the
 * vertical blank to go live this frame. */
static void paint_view(int vx, int vy, int w, int h)
{
    int x0 = (vx >> 4) - 1, y0 = (vy >> 4) - 1, x1 = ((vx + w - 1) >> 4) + 1, y1 = ((vy + h - 1) >> 4) + 1;
    if (vw_ok && x0 >= vw_x0 && x1 <= vw_x1 && y0 >= vw_y0 && y1 <= vw_y1)
        return;
    for (int by = y0; by <= y1; by++)
        for (int bx = x0; bx <= x1; bx++)
            if (!(vw_ok && has(vw_x0, vw_y0, vw_x1, vw_y1, bx, by))
                && !(pr_on && (by < pr_y || (by == pr_y && bx < pr_x)) && has(pr_x0, pr_y0, pr_x1, pr_y1, bx, by)))
                paint(by, bx);
    vw_ok = 1;
    vw_x0 = x0; vw_y0 = y0; vw_x1 = x1; vw_y1 = y1;
}

static void load_area(int area, int cam_x, int cam_y)
{
    uint16_t hdr, mp;
    bank = resource(rom(7, 0xC9F4 + area), &hdr);
#ifndef FW_HOST
    mbase = bank < 3 ? HW_PRG + ((uint32_t)bank << 14) : 0;
#endif
    for (int k = 0; k < 6; k++)
        ptr[k] = word(bank, hdr + 2 * k);
    for (int mt = 0; mt < 256; mt++) {
        mt_tiles[mt] = 0;
        for (int k = 0; k < 4; k++)
            mt_tiles[mt] |= (uint32_t)data(bank, ptr[2] + (uint32_t)mt * 4 + k) << (8 * k);
        mt_pal[mt] = data(bank, ptr[1] + (uint32_t)mt) & 3;
    }
    for (int i = 0; i < MODS; i++)
        mod_key[i] = 0xFFFF;
    nmods = 0;
    cell_key = chunk_key = -1;
    /* the tile map is painted later: the view's part just before the view first shows (paint_view),
     * the rest a few blocks at a time while the program waits for the next frame (fw_idle). Painting
     * all 16,384 blocks here took about half a second with the view off. */
    fill_cx = (cam_x + 128) >> 4;
    fill_cy = (cam_y + 120) >> 4;
    fill_k = 0;
    fill_j = 0;
    vw_ok = 0;
    pr_on = 0;
    int mb = resource(rom(7, 0xCA04 + area), &mp);
    for (int i = 0; i < 16; i++)
        mask[i] = data(mb, mp + i);
    grid_area = area;
}

static int wall_left(int x, int y) { return mask[8 + y] >> (7 - x) & 1; }
static int wall_top(int x, int y) { return mask[y] >> (7 - x) & 1; }

static uint64_t region(int rx, int ry)
{
    uint64_t seen = 1ull << (ry * 8 + rx);
    uint8_t stack[64];
    int n = 0;
    stack[n++] = (uint8_t)(ry * 8 + rx);
    while (n) {
        int r = stack[--n], x = r & 7, y = r >> 3;
        int next[4], k = 0;
        if (x < 7 && !wall_left(x + 1, y)) next[k++] = r + 1;
        if (x > 0 && !wall_left(x, y)) next[k++] = r - 1;
        if (y < 7 && !wall_top(x, y + 1)) next[k++] = r + 8;
        if (y > 0 && !wall_top(x, y)) next[k++] = r - 8;
        for (int i = 0; i < k; i++)
            if (!(seen >> next[i] & 1)) {
                seen |= 1ull << next[i];
                stack[n++] = (uint8_t)next[i];
            }
    }
    return seen;
}

/* v mod m for 0 <= v < 4 m, without a division (rv32i has none) */
static int mod_small(int v, int m) { while (v >= m) v -= m; return v; }

static int nt_tile(int mir, int c, int r)
{
    int table, row;
    if (mir == 2) {
        table = (c >> 5) & 1;
        row = r;                      /* r < 30 here */
    } else {
        table = r >= 30;
        row = table ? r - 30 : r;
    }
    return hw_nt(table * 0x400 + row * 32 + (c & 31));
}

static uint32_t find_count;

/* Is the picture the area map at the camera? If so, bring the map up to date with blocks the game
 * changed. Same test and same rules as fm_sync_screen. */
static int sync_screen(const struct fw_in *in)
{
    int mir = in->mirroring;
    if (mir < 2 || !in->bg_on)
        return 0;
    int sx = in->scroll_x >> 3, sy = in->scroll_y >> 3;
    if (mir == 2)
        sx += (in->nt_sel & 1) * 32;
    else
        sy += (in->nt_sel & 1) * 30;
    int ring_w = mir == 2 ? 64 : 32, ring_h = mir == 2 ? 30 : 60;
    int tx0 = pos(in->cam_x) >> 3, ty0 = pos(in->cam_y) >> 3, same = 0;

    /* the screen's tiles, rows 1-28 and columns 1-30 past the camera's tile */
    static uint8_t tile[28][30];
    for (int dy = 1; dy <= 28; dy++) {
        int r = mod_small(sy + dy, ring_h);
        int rowoff = (mir != 2 && r >= 30) ? 0x400 + (r - 30) * 32 : r * 32, cmask = ring_w - 1, side = mir == 2 ? 32 : 0;
        uint8_t *dst = tile[dy - 1];
        for (int dx = 1, c = sx + 1; dx <= 30; dx++, c++) {   /* = nt_tile(mir, c & cmask, r) */
            int cc = c & cmask;
            dst[dx - 1] = (uint8_t)hw_nt(rowoff + (cc & 31) + ((cc & side) << 5));
        }
    }
    /* compare, a block at a time */
    for (int ty = (ty0 + 1) & ~1; ty <= ty0 + 28; ty += 2)
        for (int tx = (tx0 + 1) & ~1; tx <= tx0 + 30; tx += 2) {
            int pal;
            uint32_t t = block_now((ty >> 1) & 127, (tx >> 1) & 127, &pal);
            int dy = ty - ty0, dx = tx - tx0;
            if (dy >= 1 && dx >= 1 && dy + 1 <= 28 && dx + 1 <= 30) {   /* the whole block is on screen */
                const uint8_t *a = &tile[dy - 1][dx - 1];
                same += (a[0] == (t & 0xFF)) + (a[1] == (t >> 8 & 0xFF)) + (a[30] == (t >> 16 & 0xFF)) + (a[31] == t >> 24);
            } else
                for (int k = 0; k < 4; k++) {
                    int ey = dy + (k >> 1), ex = dx + (k & 1);
                    if (ey >= 1 && ey <= 28 && ex >= 1 && ex <= 30)
                        same += tile[ey - 1][ex - 1] == (t >> (8 * k) & 0xFF);
                }
        }
    if (same * 100 < 28 * 30 * 85)
        return 0;
    /* whole blocks inside rows and columns 2-27 / 2-29, aligned to the map's 16 px grid */
    for (int dy = 2 + ((ty0 + 2) & 1); dy + 1 <= 27; dy += 2)
        for (int dx = 2 + ((tx0 + 2) & 1); dx + 1 <= 29; dx += 2) {
            int ty = (ty0 + dy) & 255, tx = (tx0 + dx) & 255, pal;
            uint32_t t = (uint32_t)tile[dy - 1][dx - 1] | tile[dy - 1][dx] << 8 | tile[dy][dx - 1] << 16 | (uint32_t)tile[dy][dx] << 24;
            uint32_t now = block_now(ty >> 1, tx >> 1, &pal);
            if (t == now)
                continue;
            int mt = -1;
            find_count++;
            for (int m = 0; m < 256; m++)
                if (mt_tiles[m] == t) { mt = m; break; }
            if (mt < 0 && t != 0x01010101)
                continue;
            int npal = mt >= 0 ? mt_pal[mt] : pal;
            put_block(ty >> 1, tx >> 1, t, npal);
            int mapmt = map_mt(ty >> 1, tx >> 1), key = (ty >> 1) * 128 + (tx >> 1);
            int h = mod_find(key);
            if (t == mt_tiles[mapmt] && npal == mt_pal[mapmt]) {
                /* back to the map's own block: forget the change (an empty slot ends no probe here,
                 * since slots are only ever marked empty when the area loads) */
                if (h >= 0 && mod_key[h] == key) { mod_tiles[h] = t; mod_pal[h] = (uint8_t)npal; }
            } else if (h >= 0) {
                if (mod_key[h] == 0xFFFF)
                    nmods++;
                mod_key[h] = (uint16_t)key;
                mod_tiles[h] = t;
                mod_pal[h] = (uint8_t)npal;
            }
        }
    return 1;
}

static int near(int p, int view) { int d = wrap(p - view); return view + (d >= WORLD / 2 ? d - WORLD : d); }

static int clamp(int v, int size, int lo, int hi)
{
    if (size >= hi - lo)
        return lo - (size - (hi - lo)) / 2;
    return v < lo ? lo : v > hi - size ? hi - size : v;
}

static int ease(int cur, int target)
{
    int d = target - cur, a = d < 0 ? -d : d;
    if (a <= 8)
        return target;
    int step = a / 6 > 4 ? a / 6 : 4;
    return cur + (d > 0 ? step : -step);
}

/* the camera, from the frame's snapshot (fm_update past fm_sync_screen) */
/* the rooms the camera is in: x0-x1, y0-y1 (room = 256 px) */
static void rooms(int cam_x, int cam_y, int *rx, int *ry, int *x0, int *x1, int *y0, int *y1)
{
    *rx = ((cam_x + 96) >> 8) & 7;
    *ry = ((cam_y + 88) >> 8) & 7;
    *x0 = *x1 = *rx;
    *y0 = *y1 = *ry;
    while (*x0 > 0 && !wall_left(*x0, *ry)) (*x0)--;
    while (*x1 < 7 && !wall_left(*x1 + 1, *ry)) (*x1)++;
    while (*y0 > 0 && !wall_top(*rx, *y0)) (*y0)--;
    while (*y1 < 7 && !wall_top(*rx, *y1 + 1)) (*y1)++;
}

/* the view camera() picks when the map first shows (no easing): the player centred, kept in the rooms */
static void first_view(const struct fw_in *in, int *vx, int *vy)
{
    const int w = in->docked ? FW_W : FW_W_HH, h = FW_H;
    int rx, ry, x0, x1, y0, y1;
    rooms(pos(in->cam_x), pos(in->cam_y), &rx, &ry, &x0, &x1, &y0, &y1);
    *vx = clamp(pos(in->pl_x) - w / 2, w, x0 * 256 + 32, (x1 + 1) * 256 + 32);
    *vy = clamp(pos(in->pl_y) - h / 2, h, y0 * 256 + 32, (y1 + 1) * 256 + 32);
}

static void camera(const struct fw_in *in, struct fw_out *out)
{
    const int w = in->docked ? FW_W : FW_W_HH, h = FW_H;
    int cam_x = pos(in->cam_x), cam_y = pos(in->cam_y), pl_x = pos(in->pl_x), pl_y = pos(in->pl_y);
    int rx, ry, x0, x1, y0, y1;
    rooms(cam_x, cam_y, &rx, &ry, &x0, &x1, &y0, &y1);
    int vx = cur_vx, vy = cur_vy;
    int px = near(pl_x, vx + w / 2), py = near(pl_y, vy + h / 2);
    if (!live || px < vx || px >= vx + w || py < vy || py >= vy + h) {
        live = 0;
        px = pl_x;
        py = pl_y;
        vx = px - w / 2;
        vy = py - h / 2;
    }
    if (px - vx >= w * 9 / 16) vx = px - w * 9 / 16;
    else if (px - vx < w * 7 / 16) vx = px - w * 7 / 16;
    if (py - vy >= h * 2 / 3) vy = py - h * 2 / 3;
    else if (py - vy < h / 3) vy = py - h / 3;
    vx = clamp(vx, w, x0 * 256 + 32, (x1 + 1) * 256 + 32);
    vy = clamp(vy, h, y0 * 256 + 32, (y1 + 1) * 256 + 32);
    if (live) {
        vx = ease(cur_vx, vx);
        vy = ease(cur_vy, vy);
    }
    cur_vx = vx;
    cur_vy = vy;
    live = 1;
    out->show = 1;
    out->vx = vx;
    out->vy = vy;
    out->cx = near(cam_x, vx + w / 2) - vx;
    out->cy = near(cam_y, vy + h / 2) - vy;
    out->region = region(rx, ry);
}

/* one frame. exact = 1: the port's order (the map test first, then the camera). exact = 0: the
 * hardware's order (the camera from last frame's map test, so the view is ready before the picture
 * starts, then the map test for the next frame); the two differ only on the frame the map appears or goes. */
void fw_frame(const struct fw_in *in, struct fw_out *out, int exact)
{
    out->show = 0;
    out->ready = 0;
    int area = in->area & 0x0F;
    if (area != grid_area) {
        if (grid_area >= 0) {
            stale_x = pos(in->cam_x);
            stale_y = pos(in->cam_y);
            stale_frames = 0;
        }
        FW_PUBLISH(out);                  /* the view goes off while the new area's map loads */
        load_area(area, pos(in->cam_x), pos(in->cam_y));
        live = 0;
        map_ok = 0;
    }
    /* after an area change, wait for the game's new camera before trusting it: the camera moving says
     * so, and so does the game having redrawn a screen's worth of nametable since it set the area
     * (an area can start at the same camera position as the last one; the map test still checks it) */
    if (stale_x >= 0) {
        if (pos(in->cam_x) == stale_x && pos(in->cam_y) == stale_y && in->nt_since_area < FW_REDRAW
            && ++stale_frames < 900) {
            live = 0;
            FW_PUBLISH(out);
            return;
        }
        stale_x = -1;
    }
    if (exact)
        map_ok = sync_screen(in);
    if (!map_ok) {
        live = 0;
        FW_PUBLISH(out);
        if (!exact)
            map_ok = sync_screen(in);
        if (fill_k < 128) {               /* the map may show next frame: paint its view while waiting */
            int vx, vy;
            first_view(in, &vx, &vy);
            expect_view(vx, vy, in->docked ? FW_W : FW_W_HH, FW_H);
        }
        return;
    }
    camera(in, out);
    if (fill_k < 128)
        paint_view(out->vx, out->vy, in->docked ? FW_W : FW_W_HH, FW_H);
    out->ready = 1;
    FW_PUBLISH(out);
    if (fill_k < 128)
        expect_view(out->vx, out->vy, in->docked ? FW_W : FW_W_HH, FW_H);
    if (!exact)
        map_ok = sync_screen(in);
}

void fw_reset(void) { fill_k = 128; vw_ok = 0; pr_on = 0; grid_area = -1; stale_x = -1; live = 0; map_ok = 0; cur_vx = cur_vy = 0; }
