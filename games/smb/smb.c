/* Super Mario Bros. (World), NROM: wide-view map program for PocketWIDE NES packages.
 *
 * Level: the game's own area parser is run, out of the loaded ROM, on a private RAM (vm6502.h), one column of 13
 * metatiles at a time, ahead of the screen. What the NES shows now (its nametables) is copied over it every frame, so
 * broken blocks, used question blocks, collected coins, the vine, the bridge and the flag are as in the game.
 * Status bar: where the NES has it. The tile map scrolls as one, so its letters are redrawn shifted by
 * the view's sub-tile position into background tiles the game doesn't use in play.
 * Shown only in play (OperMode 1, task 3, screen on) and in the castle ending; else the normal picture.
 *
 * Facts used, all checked against the ROM and the running game (games/smb/README.md). */
#include "pk.h"
#define VM_ROM(a) (ROMP[(a) & 0x7FFF])
#include "vm6502.h"

#define FONT   ((const u32 *)(0x10000000 + 0xB800))   /* background tiles $00-$2F out of the CHR ROM (DMA) */
#define TOP    40                                     /* the tile map row of the NES picture's row 0 */
/* The NES picture stays where the core shows the plain picture (centred in the view), so going between the two
 * never moves it, and the status bar sits right where the game's own sprite 0 (the coin's lower edge) is. */
#define ABOVE  60
#define VY     (TOP * 8 - ABOVE)
#define HUD_ROW (TOP + 2)

/* captures (games/smb/profile.json): 0 $0750 area pointer, 1/2 $071C/$071A screen left x and page, 3 $0725 parser page,
 * 4 $075F world, 5 $0770 mode, 6 $0772 task, 7 $0774 screen off, 8 $075D hidden 1-up flag,
 * 9 $0726 parser column, 10/11 $074E/$074F type and number of the area being played */

/* free background tiles in play: $CE-$E8 (title logo), $EC-$FF (not graphics) */
static u32 free_tile(u32 i) { return i < 27 ? 0xCE + i : 0xEC + (i - 27); }
#define NFREE 47

static u8 save[5];
static u32 dec_col, dec_ok, run_state, paint_from, base, redo, room;     /* base: metatile columns added after maze loops */
static u32 ring_lo, pnt, fresh;      /* the first column decoded since the last start; the next one to paint; just after a state load */
static u8 ring[128][13];             /* the last 128 columns as decoded, by column number */
static u32 cur_area, cur_world, cur_hidden;
static u32 slices;                   /* used since the last start or column */
static u32 old_hc;
static u32 hud_valid;

/* level start, as InitializeArea ($8FE4) and GetAreaDataAddrs ($9C22) do it */
static __attribute__((noinline)) void dec_begin(u32 page)
{
    u32 *p = (u32 *)vram;
    for (int i = 0; i < 512; i++) p[i] = 0;
    vram[0x750] = (u8)cur_area; vram[0x75F] = (u8)cur_world; vram[0x75D] = (u8)cur_hidden;
    vram[0x725] = vram[0x728] = (u8)page;
    vram[0x730] = vram[0x731] = vram[0x732] = 0xFF;
    dec_col = ring_lo = pnt = page << 4;
    slices = 0;
    vm_start(0x9C22);
    run_state = 1;                       /* 1: reading the area's header, 2: a column, 0: idle, 3: stopped,
                                          * 4: the bare terrain left of an area that starts at page 0 */
}

static __attribute__((noinline)) void dec_start(u32 area, u32 world, u32 page, u32 hidden)
{
    cur_area = area; cur_world = world; cur_hidden = hidden;
    room = (area & 0x7F) == 0x42;        /* the coin rooms: one-screen rooms side by side in one area, each shown alone */
    dec_ok = 0; paint_from = 0; redo = 0; base = 0; fresh = 0;
    dec_begin(page);
}

static void paint_col(u32 mc, const u8 *mt)
{
    u32 col = mc << 1 & 255;
    volatile u32 *t = &TMAP[(TOP + 4) << 8];
    u32 bottom[4] = {0x24, 0x24, 0x24, 0x24};
    for (int i = 0; i < 13; i++) {
        u32 m = mt[i], pal = m >> 6;
        u32 g = (VM_ROM(0x8B08 + pal) | (u32)VM_ROM(0x8B0C + pal) << 8) + (m << 2 & 0xFF);
        pal <<= 8;
        u32 a = pal | VM_ROM(g), b = pal | VM_ROM(g + 1), c = pal | VM_ROM(g + 2), d = pal | VM_ROM(g + 3);
        t[col] = a; t[256 + col] = b; t[col + 1] = c; t[256 + col + 1] = d;
        bottom[0] = a; bottom[1] = b; bottom[2] = c; bottom[3] = d;
        t += 512;
    }
    for (int i = 0; i < 4; i++) { t[col] = bottom[0]; t[256 + col] = bottom[1]; t[col + 1] = bottom[2]; t[256 + col + 1] = bottom[3]; t += 512; }
}

/* a slice of decoding; target: the last metatile column wanted */
static void dec_slice(int target)
{
    if (pnt < dec_col && dec_ok) {
        if ((int)pnt >= target) return;
        if (pnt >= paint_from) paint_col(pnt + base, ring[pnt & 127]);
        pnt++;
        return;
    }
    if (run_state == 0) {
        if ((int)dec_col >= target) return;
        vm_start(0x93FC);
        run_state = 2;
    }
    if (run_state == 3) return;
    int r = vm_run(24);
    if (r > 0) {
        /* started at a page where no object begins ($728 still set when the next object's page, $72A, is past this one),
         * the game's parser never finishes: from a page earlier, then; page 0 always does. The limit is for what that
         * test doesn't see (past an area's end); the slowest column takes 237 slices */
        if (ring_lo && (++slices > 400 || (vram[0x728] && vram[0x72A] > vram[0x725]))) dec_begin((ring_lo >> 4) - 1);
        return;
    }
    slices = 0;
    if (r < 0) { run_state = 3; dec_ok = 0; return; }
    if (run_state == 1) {
        if ((dec_col == 0 || room) && !redo) {              /* one column with no scenery and no objects (an end mark where they'd be) */
            save[0] = vram[0x742]; save[1] = vram[0xE7]; save[2] = vram[0xE8]; save[3] = vram[0x741]; save[4] = vram[0x728];
            vram[0x742] = 0; vram[0x741] = 0; vram[0x728] = 0; vram[0x7F0] = 0xFD; vram[0xE7] = 0xF0; vram[0xE8] = 0x07;
            vm_start(0x93FC);
            run_state = 4;
            return;
        }
        dec_ok = 1; run_state = 0; return;
    }
    if (run_state == 4) {
        for (u32 i = 1; i <= 16; i++) { paint_col(dec_col - i, vram + 0x6A1); if (room) paint_col(dec_col + 15 + i, vram + 0x6A1); }
        vram[0x742] = save[0]; vram[0xE7] = save[1]; vram[0xE8] = save[2]; vram[0x741] = save[3]; vram[0x728] = save[4];
        dec_ok = 1; run_state = 0; return;
    }
    for (u32 i = 0; i < 13; i++) ring[dec_col & 127][i] = vram[0x6A1 + i];
    dec_col++;
    /* IncrementColumnPos ($92DB) */
    u32 c = (vram[0x726] + 1u) & 15;
    vram[0x726] = (u8)c;
    if (!c) {
        vram[0x725]++;
        if (room) { while (pnt < dec_col) { paint_col(pnt, ring[pnt & 127]); pnt++; } dec_col = pnt = 0x4000; }      /* this room is done */
    }
    vram[0x6A0] = (vram[0x6A0] + 1) & 31;
    run_state = 0;
}

/* what the NES shows: n metatile columns of its nametables from the screen's left edge on, rows 4-29 */
static void overlay(int cam, u32 n)
{
    u32 mc = (u32)(cam >> 4);
    for (; n; n--, mc++) {
        u32 nt = (mc & 16) << 6, c = (mc & 15) << 1;
        volatile u8 *s = NT8 + nt + 128 + c, *at = NT8 + nt + 0x3C0 + 8 + (c >> 2);
        volatile u32 *t = &TMAP[(TOP + 4) << 8 | ((mc + base) << 1 & 255)];
        u32 sh = c & 2, a = 0, p = 0, w0 = 0, w1 = 0;
        for (int i = 2; i < 15; i++) {
            if (i & 1) p = a >> (4 + sh);
            else { a = *at; at += 8; p = a >> sh; }
            p = (p & 3) << 8;
            w0 = *(volatile u16 *)s; w1 = *(volatile u16 *)(s + 32); s += 64;
            t[0] = p | (w0 & 255); t[1] = p | w0 >> 8; t[256] = p | (w1 & 255); t[257] = p | w1 >> 8;
            t += 512;
        }
        for (int i = 0; i < 4; i++) { t[0] = p | (w0 & 255); t[1] = p | w0 >> 8; t[256] = p | (w1 & 255); t[257] = p | w1 >> 8; t += 512; }
    }
}

/* the status bar: nametable 0 rows 2-3, columns 0-31, at view x X0 */
static void hud(int vx, int x0)
{
    u32 s = (u32)vx & 7, hc = ((u32)vx >> 3) + ((u32)x0 >> 3);     /* s: how far the tile grid is shifted left */
    u32 nf = 0;
    if (!hud_valid || hc != old_hc)
        for (int r = 0; r < 2; r++) for (int i = 0; i < 34; i++) tput(old_hc + i, HUD_ROW + r, 0x24);
    old_hc = hc; hud_valid = 1;
    for (int r = 0; r < 2; r++) {
        volatile u8 *row = NT8 + 64 + r * 32;
        u32 prev = 0x24, pp = 0;
        for (int i = 0; i < 33; i++) {
            u32 cur = i < 32 ? row[i] : 0x24, pal = i < 32 ? (NT8[0x3C0 + (i >> 2)] >> (4 + (i & 2)) & 3) << 8 : 0, v;
            if (cur >= 0x30) cur = 0x24;
            if (s == 0) v = pal | cur;
            else if (prev == 0x24 && cur == 0x24) v = 0x24;
            else if (nf < NFREE) {
                /* the cell i covers the right part of tile i-1 and the left part of tile i */
                u32 id = free_tile(nf++);
                volatile u32 *d = &HW_CHR[0x1000 + (id << 4)];
                const u32 *A = &FONT[prev << 2], *B = &FONT[cur << 2];
                u32 ls = 8 - s, mA = (0xFFu << ls & 0xFF); mA |= mA << 8; mA |= mA << 16;
                u32 apart = 0, bpart = 0;
                for (int k = 0; k < 4; k++) {
                    u32 wa = (A[k] << (8 - s)) & mA, wb = (B[k] >> s) & ~mA, w = wa | wb;
                    apart |= wa; bpart |= wb;
                    d[0] = w & 255; d[1] = w >> 8 & 255; d[2] = w >> 16 & 255; d[3] = w >> 24;
                    d += 4;
                }
                /* one palette a cell; where the coin and the x beside it share one, the larger part's (at most two
                 * pixel columns of the other take its colour) */
                v = id | (!bpart || (apart && s > 4) ? pp : pal);
            } else v = 0x24;
            tput(hc + i, HUD_ROW + r, v);
            prev = cur; pp = pal;
        }
    }
}

/* the page to start decoding at when the NES picture starts at column c: 12 columns to the left are in view, and what stands
 * there can start up to 15 columns further left */
static u32 before(u32 c) { return c > 28 ? (c - 28) >> 4 : 0; }

void pkg_main(void)
{
    u32 frame = HW_IO[IO_FRAME], loads = HW_IO[IO_LOADS], prev_task = 99, box = 0, more = 0;
    int last_cam = 0;
    dec_ok = 0; run_state = 3; hud_valid = 0; fresh = 0;
    /* the rows the level never reaches */
    for (u32 r = 0; r < 256; r++) for (u32 c = 0; c < 256; c++) tput(c, r, 0x24);
    for (;;) {
        while (HW_IO[IO_FRAME] == frame) ;
        frame = HW_IO[IO_FRAME];
        u32 snap = HW_IO[IO_SNAPCNT];
        for (;;) {
            u32 line = HW_IO[IO_LINE];
            if (HW_IO[IO_SNAPCNT] != snap || line < 241 || line >= 260) break;
        }
        u32 st = HW_IO[IO_STATUS];
        int cam = (int16_t)cap_12();          /* below 0 for a while after a maze loop near an area's start */
        u32 area = cap_area(), s9 = cap_9ab(), s3 = cap_34(), here = (s9 & 0xFF00) >> 3 | (s9 & 0x1F), world = s3 >> 8, page = s3 & 255;
        u32 parser = page << 4 | (s9 >> 16 & 15);        /* the column the game's own parser reads next */
        u32 s5 = cap_56(), s7 = cap_78(), mode = s5 & 255, task = s5 >> 8, off = s7 & 255, h1 = s7 >> 8;
        int show = 0, vx = 0, x0 = 0;
        /* read the map anew after a state load, and when a castle maze goes back before that reading is on the screen */
        if (HW_IO[IO_LOADS] != loads || (fresh && last_cam > cam + 0x100)) { loads = HW_IO[IO_LOADS]; run_state = 3; dec_ok = 0; }
        if (mode == 1 && task == 1 && prev_task != 1) dec_start(area, world, (area & 0x7F) != 0x42 ? before(page << 4) : page, h1);
        /* after a state load, in the middle of play: $750 may already hold where the next pipe leads, so the area from its type
         * and number ($74E, $74F), as $9C22 left them */
        else if (mode == 1 && task == 3 && run_state == 3 && !dec_ok) {
            dec_start(here, world, cam < 0x100 ? 0 : here != 0x42 ? before((u32)cam >> 4) : (u32)cam >> 8, h1);
            fresh = 1;
        }
        prev_task = mode == 1 ? task : 99;
        /* the castle mazes: on a wrong turn the game goes back four pages ($C08C) but keeps what it has drawn, so the
         * view carries on from here and what lies ahead is read again from the earlier pages */
        if (dec_ok && mode == 1 && task == 3 && last_cam > cam + 0x100) {
            u32 b = base + ((u32)(last_cam - cam + 0x80) >> 8 << 4), from = parser;
            if (from >= ring_lo && from < dec_col && from + 128 > dec_col) {
                /* those columns were decoded on the way here: paint them again where they belong now, and go on decoding */
                base = b; pnt = from; paint_from = 0;
                for (int need = (cam + 128 + (int)((st & 16 ? FW_W : FW_W_HH) >> 1) + 15) >> 4; (int)pnt < need && pnt < dec_col; pnt++)
                    paint_col(pnt + base, ring[pnt & 127]);
            } else {
                dec_start(here, world, from >> 4 ? (from >> 4) - 1 : 0, h1);
                base = b; paint_from = from; redo = 1; dec_ok = 1;
            }
        }
        last_cam = cam;
        u32 w = st & 16 ? FW_W : FW_W_HH;
        int right = (cam + 128 + (int)(w >> 1) + 15) >> 4;               /* one past the last metatile column in view */
        if (dec_ok && ((mode == 1 && task == 3) || mode == 2) && !off && (st & 4) && (redo || (int)pnt >= right)) {
            show = 1;
            /* what the game has drawn ahead of the picture is what will come on the screen, also where a maze's turn makes it differ
             * from the area's map: up to the parser's place, less two columns that may not be drawn yet */
            u32 from = parser - 2;
            more = from - (u32)(cam >> 4);
            if (here == 0x42 || more < 17 || more > 31) more = 17;
            else if (fresh && pnt < from) pnt = from;
            fresh = 0;
            x0 = (int)(w >> 1) - 128;
            vx = cam + (int)(base << 4) - x0;
            view_commit(vx, VY, vx + x0, TOP * 8, 1);
            box = hudbox(x0, ABOVE);
        } else HW_IO[IO_COMMIT] = 0;
        /* after the game's vertical blank (its nametable writes are done): the status bar, which this view frame shows at
         * NES lines 203-211; then, once the last view frame is out (line 83), the nametables and the HUD box */
        u32 done = show ? 0 : 2;
        while (HW_IO[IO_FRAME] == frame) {
            u32 line = HW_IO[IO_LINE];
            if (done == 0 && line < 200) {
                hud(vx, x0);
                done = 1;
            } else if (done == 1 && line >= 84 && line < 240) {
                HW_IO[IO_HUD] = box;
                overlay(cam, more);
                done = 2;
            } else dec_slice(right + 8);
        }
    }
}
