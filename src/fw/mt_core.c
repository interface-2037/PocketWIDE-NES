/* Metroid's wide view, the map program's part for Metroid (USA). A hardware port of the Metroid port's
 * port/mapview.c (same rules): which cells belong to which area, the decoded rooms, the camera, the view
 * kept inside the area's box, and the gate that shows the view only when the screen is the decoded area.
 *
 * The map program paints the area into the core's tile map (a 256 x 256 tile ring that wraps every 2048
 * pixels), a 7 x 7 room window around the camera, nearest rooms first; the view never leaves it. The NES
 * screen's own tiles go into the ring as they are (opened doors, blasted blocks), like the Blaster Master
 * part does. The hardware works out the camera from the same RAM bytes at each frame start, so the game's
 * sprites always sit where the map says.
 *
 * Built for the host too (FW_HOST), so a test can run it against the emulator. */
#include "mt_core.h"
#include "fw_hw.h"

#ifdef FW_HOST
extern uint8_t mt_mem[MT_PRG_SIZE];
#define MEM mt_mem
#else
#define MEM ((uint8_t *)0x10000000)
#endif

#define NOWHERE 0xFFFF
#define WIN 3                 /* the room window: the camera's room and 3 more each way */
#define GATE_PERCENT 90
#define CACHE 4               /* decoded rooms kept for the screen test (the screen covers at most 2 x 2) */

struct room_edges { uint32_t l, r, t, b; uint8_t have, door; };
struct scratch {
    uint8_t cell[1024];        /* bit k: area k draws this cell (row * 32 + col) */
    uint8_t transit[1024];     /* elevator transit cells: the two areas' bits */
    uint8_t ride[1024];        /* bit 0: an elevator rides up from here, bit 1 down: no vertical join */
    uint8_t flood[1024];
    uint8_t dist[1024];
    uint16_t stack[1024];
    struct room_edges edge[64];
    int8_t ev_dir[5][32];
    uint8_t ev_row[5][32], ev_col[5][32], nev[5];
    uint8_t t[960] __attribute__((aligned(4))), p[240] __attribute__((aligned(4)));    /* a room being painted: tiles [30][32], 16 px palettes [15][16] */
    uint8_t ct[CACHE][960] __attribute__((aligned(4))), cp[CACHE][240] __attribute__((aligned(4)));   /* the rooms under the screen, as the ring shows them */
    uint8_t diff_j[28 * 30], diff_i[28 * 30];  /* the screen's tiles that differ from the ring */
};
#define S ((struct scratch *)(MEM + MT_SCRATCH))

static int built, area = -1, abank, box_x0, box_x1, box_y0, box_y1;
static int live, blank, map_ok, cur_vx, cur_vy;
static uint16_t ckey[CACHE];
static uint8_t cage[CACHE];
static uint16_t slot[64];      /* painted rooms: slot (row & 7) * 8 + (col & 7) holds row * 32 + col + 1 */
static uint8_t dirty[64];      /* ... and the screen's own tiles went into it */
static int win_r = -100, win_c = -100;
static int job = -1, job_step; /* the room being painted, a step at a time */

static int mul30(int v) { return (v << 5) - (v << 1); }
static int mul240(int v) { return (v << 8) - (v << 4); }

/* ---- the ROM, through the windows the hardware copied ---- */
static uint8_t rb(int b, uint32_t a)
{
    a &= 0xFFFF;
    if (b >= 1 && b <= 5) {
        if ((a & 0xF000) == 0xA000) return MEM[MT_SLOT(b) + 0x100 + (a & 0xFFF)];
        if ((a & 0xFF00) == 0x9500) return MEM[MT_SLOT(b) + (a & 0xFF)];
        return 0;
    }
    if (b == 0) return a - 0xA500u < 0x500u ? MEM[MT_B0 + a - 0xA500] : 0;
    if (b == 7 && (a & 0xFF00) == 0xCA00) return MEM[MT_B7 + (a & 0xFF)];
    return 0;
}
static uint16_t rw(int b, uint32_t a) { return (uint16_t)(rb(b, a) | rb(b, a + 1) << 8); }
static uint8_t world(int row, int col) { return MEM[MT_B0 + 0x3E + ((row & 31) << 5) + (col & 31)]; }   /* $A53E */
static int area_bank(int k) { return rb(7, 0xCA30 + (k > 4 ? 0 : k)) - 1; }

static void fill8(uint8_t *d, uint8_t v, int n)
{
    if (!((uintptr_t)d & 3)) {             /* a word at a time where it can */
        uint32_t w = v | (uint32_t)v << 8;
        w |= w << 16;
        uint32_t *q = (uint32_t *)d;
        for (; n >= 4; n -= 4)
            *q++ = w;
        d = (uint8_t *)q;
    }
    while (n--)
        *d++ = v;
}
static void copy8(uint8_t *d, const uint8_t *s, int n) { while (n--) *d++ = *s++; }

/* one room, like the game's room drawer ($EA2B): tiles t[30 * 32], 16 px palettes p[15 * 16] (p 0: tiles only).
 * The area's data sits in its $A000 window: read it there directly, the rest through rb */
static void decode_room(int bank, int n, uint8_t *t, uint8_t *p)
{
    const uint8_t *win = bank >= 1 && bank <= 5 ? MEM + MT_SLOT(bank) + 0x100 : 0;
#define RB(a) (win && ((a) & 0xF000) == 0xA000 ? win[(a) & 0xFFF] : rb(bank, (a)))
    uint16_t rooms = rw(bank, 0x959A), structs = rw(bank, 0x959C), macros = rw(bank, 0x959E);
    fill8(t, 0xFF, 960);
    uint32_t q = rw(bank, rooms + 2u * (uint32_t)n);
    uint8_t rpal = RB(q);
    if (p)
        fill8(p, rpal, 240);
    q++;
    for (int guard = 0; guard < 256; guard++) {
        uint8_t c = RB(q);
        if (c == 0xFF || c == 0xFD)
            break;
        if (c == 0xFE) {
            q++;
            continue;
        }
        int y0 = c >> 4, x0 = c & 0x0F;
        uint8_t s = RB(q + 1), opal = RB(q + 2);
        q += 3;
        uint32_t sp = rw(bank, structs + 2u * s);
        int row = 0, stop = 0;
        while (!stop && RB(sp) != 0xFF && row < 64) {
            uint8_t hdr = RB(sp);
            int cnt = (hdr & 0x0F) ? (hdr & 0x0F) : 16;
            int a = ((y0 + row) << 6) + 2 * x0 + 2 * (hdr >> 4);
            int r = a >> 5;
            if (!p && r > 0 && r < 28 && (r < 9 || r > 15)) {
                /* tiles only (the area table's room edges): on this row only the left and right edges get read,
                 * the blocks in tile columns 0 and 30 */
                int c0 = a & 31, n = (32 - c0) >> 1;
                if (n > cnt)
                    n = cnt;
                for (int k = c0 ? (30 - c0) >> 1 : 0; k < n; k += (c0 || n < 16) ? n : 15) {
                    uint32_t m = macros + 4u * RB(sp + 1 + k);
                    int b = a + 2 * k;
                    t[b] = RB(m);
                    t[b + 1] = RB(m + 1);
                    t[b + 32] = RB(m + 2);
                    t[b + 33] = RB(m + 3);
                }
                sp += 1 + cnt;
                row++;
                continue;
            }
            for (int k = 0; k < cnt; k++) {
                if (a >= 0x3A0) {
                    stop = 1;
                    break;
                }
                uint32_t m = macros + 4u * RB(sp + 1 + k);
                t[a] = RB(m);
                t[a + 1] = RB(m + 1);
                if (a + 32 < 960) t[a + 32] = RB(m + 2);
                if (a + 33 < 960) t[a + 33] = RB(m + 3);
                if (p && opal != rpal)
                    p[((a >> 6) << 4) + ((a & 31) >> 1)] = opal;
                a += 2;
                if ((a & 31) == 0)
                    break;
            }
            sp += 1 + cnt;
            row++;
        }
    }
    /* special objects after $FD: a door (type 2) draws its frame, tile $4E down column 2 or 29 */
    if (RB(q) == 0xFD) {
        q++;
        for (int guard = 0; guard < 64 && RB(q) != 0xFF; guard++) {
            int ty = RB(q) & 0x0F;
            if (ty == 2) {
                int col = (RB(q + 1) & 0x10) ? 2 : 29;
                for (int y = 10; y < 16; y++)
                    t[(y << 5) + col] = 0x4E;
            }
            q += ty == 1 ? 3 : ty == 2 ? 2 : ty == 4 ? 2 : ty == 6 ? 1 : 3;
        }
    }
}
#undef RB

static int door(const uint8_t *t, int col)
{
    for (int r = 10; r < 16; r++)
        if (t[(r << 5) + col] != 0x4E)
            return 0;
    return 1;
}

/* a room as the screen shows it: door frames stay blank on screen */
static void display_room(int bank, int n, uint8_t *t, uint8_t *p)
{
    decode_room(bank, n, t, p);
    for (int col = 2; col <= 29; col += 27)
        if (door(t, col))
            for (int y = 10; y < 16; y++)
                t[(y << 5) + col] = 0xFF;
}

/* ---- which cells belong to which area (the port's fm_build_cells) ---- */
static const uint8_t start_cell[5][2] = { { 14, 3 }, { 13, 22 }, { 20, 7 }, { 4, 3 }, { 24, 25 } };

static void elevators(int k)
{
    static const uint8_t len[16] = { 1, 3, 3, 1, 2, 2, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1 };
    int bank = area_bank(k), n = 0;
    uint32_t p = rw(bank, 0x9598);
    for (int rows = 0; rows < 64; rows++) {
        uint8_t row = rb(bank, p);
        uint16_t next = rw(bank, p + 1);
        uint32_t q = p + 3;
        for (int cols = 0; cols < 64; cols++) {
            uint8_t col = rb(bank, q), off = rb(bank, q + 1);
            uint32_t r = q + 2;
            for (int j = 0; j < 64 && rb(bank, r) != 0; j++) {
                int t = rb(bank, r) & 0x0F;
                if (t == 4 && n < 32) {
                    S->ev_dir[k][n] = (rb(bank, r + 1) & 0x80) ? -1 : 1;
                    S->ev_row[k][n] = row;
                    S->ev_col[k][n] = col;
                    n++;
                }
                r += len[t];
            }
            if (off == 0xFF)
                break;
            q += off;
        }
        if (next == 0xFFFF)
            break;
        p = next;
    }
    S->nev[k] = (uint8_t)n;
}

static struct room_edges *edges(int bank, int n)
{
    struct room_edges *e = &S->edge[n & 63];
    if (!e->have) {
        uint8_t *t = S->t;
        decode_room(bank, n & 63, t, 0);
        e->l = e->r = e->t = e->b = 0;
        for (int r = 0; r < 30; r++) {
            if (t[r << 5] >= 0x70) e->l |= 1u << r;
            if (t[(r << 5) + 31] >= 0x70) e->r |= 1u << r;
        }
        for (int c = 0; c < 32; c++) {
            if (t[c] >= 0x70) e->t |= 1u << c;
            if (t[(29 << 5) + c] >= 0x70) e->b |= 1u << c;
        }
        e->door = (uint8_t)(door(t, 2) | door(t, 29) << 1);
        e->have = 1;
    }
    return e;
}

static void build_cells(void)
{
    fill8(S->ride, 0, 1024);
    fill8(S->transit, 0, 1024);
    fill8(S->flood, 0, 1024);
    for (int k = 0; k < 5; k++) {
        elevators(k);
        for (int i = 0; i < S->nev[k]; i++)
            S->ride[((S->ev_row[k][i] & 31) << 5) + (S->ev_col[k][i] & 31)] |= S->ev_dir[k][i] > 0 ? 2 : 1;
    }
    /* transit cells: between a down elevator and the nearest up elevator below it, of another area */
    for (int k = 0; k < 5; k++)
        for (int i = 0; i < S->nev[k]; i++) {
            if (S->ev_dir[k][i] < 0)
                continue;
            int best = 99, kb = -1;
            for (int k2 = 0; k2 < 5; k2++)
                for (int j = 0; j < S->nev[k2]; j++)
                    if (k2 != k && S->ev_dir[k2][j] < 0 && S->ev_col[k2][j] == S->ev_col[k][i]
                        && S->ev_row[k2][j] > S->ev_row[k][i] && S->ev_row[k2][j] < best) {
                        best = S->ev_row[k2][j];
                        kb = k2;
                    }
            if (kb >= 0)
                for (int y = S->ev_row[k][i] + 1; y < best && y < 32; y++)
                    S->transit[(y << 5) + (S->ev_col[k][i] & 31)] = (uint8_t)(1 << k | 1 << kb);
        }
    /* the floods */
    for (int k = 0; k < 5; k++) {
        int bank = area_bank(k), sp = 0;
        uint8_t bit = (uint8_t)(1 << k);
        for (int i = 0; i < 64; i++)
            S->edge[i].have = 0;
        int c0 = (start_cell[k][0] << 5) + start_cell[k][1];
        S->flood[c0] |= bit;
        S->stack[sp++] = (uint16_t)c0;
        while (sp) {
            int c = S->stack[--sp], y = c >> 5, x = c & 31;
            struct room_edges *e = edges(bank, world(y, x));
            for (int dx = -1; dx <= 1; dx += 2) {
                int xx = x + dx, cc = c + dx;
                if (xx < 0 || xx > 31 || world(y, xx) == 0xFF || (S->flood[cc] & bit))
                    continue;
                struct room_edges *e2 = edges(bank, world(y, xx));
                int join = dx > 0 ? ((e->door >> 1) & e2->door & 1) || (e->r & e2->l)
                                  : (e->door & (e2->door >> 1) & 1) || (e->l & e2->r);
                if (join) {
                    S->flood[cc] |= bit;
                    if (sp < 1024) S->stack[sp++] = (uint16_t)cc;
                }
            }
            for (int dy = -1; dy <= 1; dy += 2) {
                int yy = y + dy, cc = c + (dy << 5);
                if (yy < 0 || yy > 31 || world(yy, x) == 0xFF || (S->flood[cc] & bit) || (S->ride[c] & (dy > 0 ? 2 : 1))
                    || S->transit[cc])
                    continue;
                struct room_edges *e2 = edges(bank, world(yy, x));
                if (dy > 0 ? (e->b & e2->t) : (e->t & e2->b)) {
                    S->flood[cc] |= bit;
                    if (sp < 1024) S->stack[sp++] = (uint16_t)cc;
                }
            }
        }
    }
    /* the cells no flood reached go to the nearest area(s), breadth first, never through a transit cell */
    for (int c = 0; c < 1024; c++) {
        S->cell[c] = S->flood[c];
        S->dist[c] = S->flood[c] ? 0 : 0xFF;
    }
    for (int d = 1, more = 1; more && d < 255; d++) {
        more = 0;
        for (int c = 0; c < 1024; c++) {
            if (S->dist[c] != d - 1)
                continue;
            int y = c >> 5, x = c & 31;
            for (int j = 0; j < 4; j++) {
                int yy = y + (j == 2 ? -1 : j == 3 ? 1 : 0), xx = x + (j == 0 ? -1 : j == 1 ? 1 : 0);
                if (yy < 0 || yy > 31 || xx < 0 || xx > 31)
                    continue;
                int cc = (yy << 5) + xx;
                if (world(yy, xx) == 0xFF || S->transit[cc])
                    continue;
                if (S->dist[cc] != 0xFF && S->dist[cc] < d)
                    continue;
                if (S->dist[cc] == 0xFF) {
                    S->dist[cc] = (uint8_t)d;
                    more = 1;
                }
                S->cell[cc] |= S->cell[c];
            }
        }
    }
    for (int c = 0; c < 1024; c++)
        S->cell[c] |= S->transit[c];
    built = 1;
}

static int in_area(int row, int col)
{
    return row >= 0 && row < 32 && col >= 0 && col < 32 && (S->cell[(row << 5) + col] >> area & 1);
}

static void load_area(int a)
{
    int r0 = 32, r1 = -1, c0 = 32, c1 = -1;
    area = a;
    abank = area_bank(a);
    for (int row = 0; row < 32; row++)
        for (int col = 0; col < 32; col++)
            if (S->cell[(row << 5) + col] >> a & 1) {
                if (row < r0) r0 = row;
                if (row > r1) r1 = row;
                if (col < c0) c0 = col;
                if (col > c1) c1 = col;
            }
    box_x0 = c0 << 8;
    box_x1 = (c1 + 1) << 8;
    box_y0 = mul240(r0);
    box_y1 = mul240(r1 + 1);
    for (int i = 0; i < 64; i++)
        slot[i] = dirty[i] = 0;
    for (int i = 0; i < CACHE; i++)
        ckey[i] = NOWHERE;
    win_r = win_c = -100;
    job = -1;
}

/* ---- painting the ring ---- */
static void get_room(int row, int col, uint8_t *t, uint8_t *p)
{
    if (in_area(row, col) && world(row, col) != 0xFF)
        display_room(abank, world(row, col), t, p);
    else {
        fill8(t, 0xFF, 960);
        fill8(p, 0, 240);
    }
}

/* the cache entry holding a room, or -1 */
static int cached(int key)
{
    for (int i = 0; i < CACHE; i++)
        if (ckey[i] == key)
            return i;
    return -1;
}

/* rows y0 to y1 - 1 of a room into the ring */
static void put_rows(int row, int col, const uint8_t *t, const uint8_t *p, int y0, int y1)
{
    int ty = mul30(row) + y0, tx = (col << 5) & 255;
    for (int y = y0; y < y1; y++, ty++) {
        int base = ((ty & 255) << 8) + tx;
        const uint8_t *tr = t + (y << 5), *pr = p + ((y >> 1) << 4);
        for (int x = 0; x < 32; x++)
            hw_tmap(base + x, (pr[x >> 1] & 3) << 8 | tr[x]);
    }
}

static int slot_of(int row, int col) { return ((row & 7) << 3) | (col & 7); }
static int painted(int row, int col) { return slot[slot_of(row, col)] == (uint16_t)((row << 5) + col + 1); }

/* one step of painting a room: the room (from the screen's cache, or decoded), then 6 rows at a time.
 * Returns 1 when the room is done. */
static int paint_step(int row, int col)
{
    int key = (row << 5) + col;
    if (job_step == 0) {
        int ci = cached(key);
        if (ci >= 0) {
            copy8(S->t, S->ct[ci], 960);
            copy8(S->p, S->cp[ci], 240);
        } else
            get_room(row, col, S->t, S->p);
        job_step = 1;
        return 0;
    }
    int y0 = (job_step - 1) * 6;
    put_rows(row, col, S->t, S->p, y0, y0 + 6);
    if (++job_step > 5) {
        slot[slot_of(row, col)] = (uint16_t)(key + 1);
        dirty[slot_of(row, col)] = 0;
        return 1;
    }
    return 0;
}

static void paint_now(int row, int col)
{
    int key = (row << 5) + col;
    if (job != key) {               /* another room was being painted: it starts over later */
        job = key;
        job_step = 0;
    }
    while (!paint_step(row, col))
        ;
    job = -1;
    job_step = 0;
}

/* the window around the camera's room: rooms outside it are forgotten (the ring may reuse their place) */
static void set_window(int cr, int cc)
{
    if (cr == win_r && cc == win_c)
        return;
    win_r = cr;
    win_c = cc;
    for (int i = 0; i < 64; i++)
        if (slot[i]) {
            int k = slot[i] - 1, r = k >> 5, c = k & 31, dr = r - cr, dc = c - cc;
            if (dr < -WIN || dr > WIN || dc < -WIN || dc > WIN)
                slot[i] = 0;
        }
    if (job >= 0) {
        int r = job >> 5, c = job & 31;
        if (r - cr < -WIN || r - cr > WIN || c - cc < -WIN || c - cc > WIN)
            job = -1;
    }
}

/* the next room of the window to paint, nearest first; -1 when all are */
static int next_room(void)
{
    for (int d = 0; d <= WIN; d++)
        for (int dr = -d; dr <= d; dr++)
            for (int dc = -d; dc <= d; dc++) {
                if (dr != -d && dr != d && dc != -d && dc != d)
                    continue;
                int r = win_r + dr, c = win_c + dc;
                if (r < 0 || r > 31 || c < 0 || c > 31 || painted(r, c))
                    continue;
                return (r << 5) + c;
            }
    return -1;
}

/* paints a step of the window; returns 1 while rooms are left */
int mt_idle(void)
{
    if (area < 0 || win_r < -50)
        return 0;
    if (job < 0) {
        job = next_room();
        job_step = 0;
        if (job < 0)
            return 0;
    }
    if (paint_step(job >> 5, job & 31)) {
        job = -1;
        job_step = 0;
    }
    return 1;
}

/* ---- the screen ---- */
void mt_cam(int dir, int row, int col, int sy, int sx, int *cx, int *cy)
{
    if (dir & 2) {
        *cx = ((col - (dir == 3 && sx ? 1 : 0)) << 8) + sx;
        *cy = mul240(row) + sy;
    } else {
        *cy = mul240(row - (dir == 1 && sy ? 1 : 0)) + sy;
        *cx = (col << 8) + sx;
    }
}

/* the cache entry of a room under the screen, decoded if it is not there */
static int screen_room(int row, int col, int stamp)
{
    int key = (row << 5) + col, i = cached(key);
    if (i < 0) {
        int old = 0;
        for (int j = 1; j < CACHE; j++)
            if (ckey[j] == NOWHERE || (ckey[old] != NOWHERE && (uint8_t)(stamp - cage[j]) > (uint8_t)(stamp - cage[old])))
                old = j;
        i = old;
        get_room(row, col, S->ct[i], S->cp[i]);
        ckey[i] = (uint16_t)key;
        /* the ring may hold the screen's tiles from an earlier visit that the game has since put back:
         * paint the room again from the fresh decode */
        int sl = slot_of(row, col);
        if (dirty[sl] && painted(row, col)) {
            slot[sl] = 0;
            dirty[sl] = 0;
        }
    }
    cage[i] = (uint8_t)stamp;
    return i;
}

/* Is the screen the decoded area at the camera? (the port's fm_screen_matches). If so, the screen's own tiles
 * that differ from the ring (doors, blasted blocks) go into it. */
static int sync_screen(const struct mt_in *in, int cam_x, int cam_y)
{
    static uint8_t stamp;
    if (!in->bg_on)
        return 0;
    stamp++;
    int tx0 = cam_x >> 3, ty0 = cam_y >> 3, same = 0, total = 0;
    int mir = in->mirroring;
    /* the rooms under rows 1-28, columns 1-30 */
    int r_top = 0, y_top = ty0 + 1;
    while (y_top >= 30) { y_top -= 30; r_top++; }
    int c_left = (tx0 + 1) >> 5;
    int ent[2][2];
    for (int a = 0; a < 2; a++)
        for (int b = 0; b < 2; b++)
            ent[a][b] = in_area(r_top + a, c_left + b) ? screen_room(r_top + a, c_left + b, stamp) : -1;
    int ny0 = (in->sy >> 3) + 1, nt_y = (in->ctrl >> 1) & 1;
    while (ny0 >= 30) { ny0 -= 30; nt_y ^= 1; }
    int nx0 = (in->sx >> 3) + 1, nt_x0 = in->ctrl & 1;
    if (nx0 >= 32) { nx0 -= 32; nt_x0 ^= 1; }
    int ra = 0, yl = y_top, ny = ny0;
    uint8_t *diff_j = S->diff_j, *diff_i = S->diff_i;
    int nd = 0;
    for (int j = 1; j <= 28; j++) {
        int nx = nx0, ntx = nt_x0;
        int ntab = nt_y << 1 | ntx;
        for (int i = 1; i <= 30; i++) {
            int tx = tx0 + i, cb = (tx >> 5) - c_left, e = ent[ra][cb];
            if (e >= 0) {
                int phys = mir == 2 ? (ntab & 1) : mir == 3 ? (ntab >> 1) : (mir & 1);
                uint8_t s = (uint8_t)hw_nt((phys << 10) + (ny << 5) + nx);
                total++;
                if (s == S->ct[e][(yl << 5) + (tx & 31)])
                    same++;
                else if (j >= 2 && j <= 27 && i >= 2 && i <= 29) {
                    diff_j[nd] = (uint8_t)j;
                    diff_i[nd++] = (uint8_t)i;
                }
            }
            if (++nx == 32) { nx = 0; ntx ^= 1; ntab ^= 1; }
        }
        if (++yl == 30) { yl = 0; ra++; }
        if (++ny == 30) { ny = 0; nt_y ^= 1; }
    }
    if (total < 30 * 28 / 2 || (same << 6) + (same << 5) + (same << 2) < (total << 6) + (total << 4) + (total << 3) + (total << 1))
        return 0;
    /* the screen's changes into the ring and the rooms' cache */
    for (int k = 0; k < nd; k++) {
        int j = diff_j[k], i = diff_i[k];
        int tx = tx0 + i, ty = ty0 + j;
        int yy = y_top + j - 1, rr = 0;
        while (yy >= 30) { yy -= 30; rr++; }
        int e = ent[rr][(tx >> 5) - c_left];
        int cy = (in->sy >> 3) + j, cx = (in->sx >> 3) + i, nt = in->ctrl & 3;
        if (cx >= 32) { cx -= 32; nt ^= 1; }
        while (cy >= 30) { cy -= 30; nt ^= 2; }
        int phys = mir == 2 ? (nt & 1) : mir == 3 ? (nt >> 1) : (mir & 1);
        uint8_t s = (uint8_t)hw_nt((phys << 10) + (cy << 5) + cx);
        uint8_t at = (uint8_t)hw_nt((phys << 10) + 0x3C0 + ((cy >> 2) << 3) + (cx >> 2));
        int pal = (at >> (((cy & 2) << 1) | (cx & 2))) & 3;
        int ti = (yy << 5) + (tx & 31), pi = ((yy >> 1) << 4) + ((tx & 31) >> 1), key = ((r_top + rr) << 5) + (tx >> 5);
        S->ct[e][ti] = s;
        S->cp[e][pi] = (uint8_t)pal;
        if (job == key && job_step > 0) {
            S->t[ti] = s;
            S->p[pi] = (uint8_t)pal;
        }
        dirty[slot_of(r_top + rr, tx >> 5)] = 1;
        hw_tmap(((ty & 255) << 8) + (tx & 255), pal << 8 | s);
    }
    return 1;
}

static int clamp(int v, int size, int lo, int hi)
{
    if (size >= hi - lo)
        return lo - ((size - (hi - lo)) >> 1);
    return v < lo ? lo : v > hi - size ? hi - size : v;
}

void mt_frame(const struct mt_in *in, struct mt_out *out)
{
    const int w = in->docked ? FW_W : FW_W_HH, h = FW_H;
    out->show = out->solid = 0;
    if (!built)
        build_cells();
    int a = in->area & 0x0F;
    if (a > 4) {
        live = 0;
        return;
    }
    if (a != area) {
        load_area(a);
        live = 0;
    }
    int cam_x, cam_y;
    mt_cam(in->dir, in->row, in->col, in->sy, in->sx, &cam_x, &cam_y);
    out->cam_x = cam_x;
    out->cam_y = cam_y;
    /* the window follows the camera's room */
    int cr = 0, yy = cam_y + 120;
    while (yy >= 240) { yy -= 240; cr++; }
    set_window(cr, (cam_x + 128) >> 8);
    /* the game turns the picture off for a few frames while it loads (an elevator ride's new area): the view
     * stays, one color, rather than blinking to the small picture; a longer blank shows the normal picture */
    if (!in->bg_on && live && blank < 30) {
        blank++;
        out->show = out->solid = 1;
        out->vx = cur_vx;
        out->vy = cur_vy;
        return;
    }
    blank = 0;
    int vx = clamp(cam_x + 128 - (w >> 1), w, box_x0, box_x1);
    int vy = clamp(cam_y + 120 - (h >> 1), h, box_y0, box_y1);
    int r0 = 0, y0 = vy;
    while (y0 >= 240) { y0 -= 240; r0++; }
    /* every room under the view is painted before it shows. Painting a whole view takes a few frames, so
     * when the view isn't up yet (game start, a new area) the hardware first gets a one-colour wide frame at
     * the new place, before anything slow, and holds it until the painted view comes: the small picture
     * never shows in between */
    if (!live && in->bg_on) {
        int need = 0;
        for (int r = r0, ry = vy - y0; ry < vy + h && !need; r++, ry += 240)
            for (int c = vx >> 8; (c << 8) < vx + w; c++)
                if (r >= 0 && r < 32 && c >= 0 && c < 32 && !painted(r, c))
                    need = 1;
        if (need)
            mt_hold(vx, vy);
    }
    if (!sync_screen(in, cam_x, cam_y)) {
        live = 0;
        return;
    }
    for (int r = r0, ry = vy - y0; ry < vy + h; r++, ry += 240)
        for (int c = vx >> 8; (c << 8) < vx + w; c++)
            if (r >= 0 && r < 32 && c >= 0 && c < 32 && !painted(r, c))
                paint_now(r, c);
    live = 1;
    cur_vx = vx;
    cur_vy = vy;
    out->show = 1;
    out->vx = vx;
    out->vy = vy;
}

/* the area table depends on the ROM alone: the main loop builds it as soon as the game is known, before
 * the first frame, so a wake or a load right after a start doesn't wait for it */
void mt_prepare(void)
{
    if (!built)
        build_cells();
}

void mt_reset(void)
{
    area = -1;
    live = 0;
    blank = 0;
    win_r = win_c = -100;
    job = -1;
    for (int i = 0; i < 64; i++)
        slot[i] = dirty[i] = 0;
    for (int i = 0; i < CACHE; i++)
        ckey[i] = NOWHERE;
}
