// tb3: tb2 extended. Env: HANDHELD, GAME_DELAY (clocks with game=0 after download, V2),
// LOADS="A:B,A:B" (at the start of trace frame A load the state captured at frame B<=A, then replay from B),
// SWAP=1 (first download a fake Metroid-header ROM, game=2, replay MT trace MTEV events, solid forced 1, then BM)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <map>
#include "Vwv_feed.h"
#include "Vwv_feed___024root.h"
#include "verilated.h"
// tb5 (3.0): tb4 plus the package path: an SDRAM model (the ROM's PRG at 0, CHR at 0x200000, a package file at
// 0x1E00000 from env PKG), answering the feed's DMA requests (dm_req/dm_done toggle, DM_LAT clocks later), and
// slots_done. Env LOGPKG=1 adds pkg=<package mode> to each frame line. With no PKG the feed sees no package.
// Dec 23: the Pocket's own order by default (OS 3.0 debug log): the ROM, then SLOTS (default 10) frames of the view
// for the save and resume slots, then the package (slot 13), then "all complete" a quarter frame later. PKGFIRST=1
// keeps the old order (package before the ROM, all complete at the end of the download), for picture checks of a
// package on the frozen beta 2 bench. With -DHOLD (candidate) the NES is paused while the core holds it: its frames
// aren't counted or logged, so the log stays numbered by the game's own frames. With -DCAND the candidate's slot-13
// report (fresh, size, bytes written in this load) is driven.
static std::vector<uint8_t> sdram(0x2000000, 0);
static int dm_seen = 0, dm_wait = -1, dm_lat = 40;
static long dm_count = 0;
static std::vector<uint8_t> pkg_late; static long pkg_at = -1;   // PKG_AT=n: the package reaches SDRAM at view frame n
static Vwv_feed* t;
static long clk_n = 0, ev_slot13 = -1, ev_done = -1, held_clks = 0;
static std::vector<uint8_t> pk_pending;
static void slot13(int fresh, long size, long count);
static int line = 0, line_clk = 0;
static bool vb_done = false;
static FILE* outf;
static uint16_t tmap[65536];
static long frames = 0, shown = 0, late = 0, logbase = 0;
static int prev_new = 0;
static bool logging = true;
static void tick() {
    t->clk = 0; t->eval(); t->clk = 1; t->eval(); if (t->tm_we) tmap[t->tm_addr] = t->tm_data;
    clk_n++;
    if (clk_n == ev_slot13) { memcpy(&sdram[0x1E00000], pk_pending.data(), pk_pending.size()); slot13(1, pk_pending.size(), pk_pending.size()); }
    if (clk_n == ev_done) t->slots_done = 1;
    if (t->dm_req != dm_seen && dm_wait < 0) dm_wait = dm_lat;
    if (dm_wait > 0) dm_wait--;
    else if (dm_wait == 0) {
        uint64_t v = 0; uint32_t a = (uint32_t)t->dm_addr << 3;
        for (int j = 0; j < 8; j++) v |= (uint64_t)sdram[(a + j) & 0x1FFFFFF] << (8 * j);
        t->dm_rdata = v; dm_seen = t->dm_req; t->dm_done = dm_seen; dm_wait = -1; dm_count++;
    }
}
static void set_tap(int ppu_ce, int cpu_ce, unsigned addr, unsigned dbus, int mw, int ntw, unsigned paddr, unsigned pdata, int a10, int vce) {
    uint32_t w[4] = {0, 0, 0, 0};
    auto put = [&](int lo, int width, uint64_t v) { for (int i = 0; i < width; i++) if (v >> i & 1) w[(lo + i) / 32] |= 1u << ((lo + i) % 32); };
    put(0, 1, ppu_ce); put(8, 1, cpu_ce); put(9, 16, addr); put(25, 8, dbus); put(33, 1, mw);
    put(34, 1, ntw); put(35, 14, paddr); put(49, 8, pdata); put(57, 1, a10); put(58, 1, vce);
    put(100, 9, line);
    for (int i = 0; i < 4; i++) t->tap[i] = w[i];
}
static void clock_once() {
    t->frame_start = (line == 160 && line_clk == 0);
    int pn = t->rootp->wv_feed__DOT__p_new;
    if (t->frame_start && t->show_map && !pn) late++;
    prev_new = pn;
    tick();
    if (t->frame_start) {
        frames++; shown += t->show_map;
        if (frames == pkg_at) { memcpy(&sdram[0x1E00000], pkg_late.data(), pkg_late.size()); slot13(1, pkg_late.size(), pkg_late.size()); fprintf(stderr, "package arrives at frame %ld\n", frames); }
#ifdef V2
        int solid = t->solid;
#else
        int solid = 0;
#endif
        if (logging) fprintf(outf, "%ld show=%d solid=%d v=%d,%d c=%d,%d chr=%d blank=%d reg=%016llx%s\n", frames - logbase, t->show_map, solid,
            (int16_t)t->vx, (int16_t)t->vy, (int16_t)t->cx, (int16_t)t->cy, t->chr_bank, t->blank, (unsigned long long)t->region,
            getenv("LOGPKG") ? (t->pkg_on ? " pkg=1" : " pkg=0") : "");
    }
    t->frame_start = 0;
    if (++line_clk == 1364) { line_clk = 0; line = line == 261 ? 0 : line + 1; if (line == 0) vb_done = false; }
}
static void idle_clock() { set_tap(0, 0, 0, 0, 0, 0, 0, 0, 0, 0); clock_once(); }
#ifdef HOLD
#define HELD (t->pk_hold != 0)
#else
#define HELD false
#endif
static long hv = -1;
static void hold_while_held() {
    // the NES paused: the view's frames go on (frame_start on their own count), the game's line doesn't move
    if (!HELD) return;
    hv = (long)line * 1364 + line_clk;
    set_tap(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    while (HELD) {
        t->frame_start = (hv == 160L * 1364);
        tick();
        t->frame_start = 0;
        hv = hv + 1 == 262L * 1364 ? 0 : hv + 1;
        held_clks++;
    }
}
static void slot13(int fresh, long size, long count) {
#ifdef CAND
    t->pk_fresh = fresh; t->pk_size = size; t->pk_count = count;
#endif
}
static void advance_to(int target) { while (line != target) idle_clock(); }
static void set_ss(uint64_t lo, unsigned hi3) {
#ifdef V2
    t->ss[0] = (uint32_t)lo; t->ss[1] = (uint32_t)(lo >> 32); t->ss[2] = hi3;
#else
    t->ss = lo;
#endif
}
static void download(const std::vector<uint8_t>& rom) {
    int prg = rom[4] * 0x4000, chr = rom[5] * 0x2000;
    auto load = [&](int dl, int we, uint32_t a, uint8_t d) { t->load = (uint64_t)dl << 34 | (uint64_t)we << 33 | (uint64_t)(a & 0x1FFFFFF) << 8 | d; };
#ifdef V2
    t->game = 0;
#endif
    load(1, 0, 0, 0); tick();
    for (uint32_t a = 0; a < 16; a++) { load(1, 1, a, rom[a]); tick(); load(1, 0, a, 0); tick(); }
    for (uint32_t a = 0; a < (uint32_t)prg; a++) { load(1, 1, a, rom[16 + a]); tick(); load(1, 0, a, 0); tick(); }
    for (uint32_t a = 0; a < (uint32_t)chr; a++) { load(1, 1, 0x200000 + a, rom[16 + prg + a]); tick(); load(1, 0, 0, 0); tick(); }
    load(0, 0, 0, 0); tick();
}
struct Ev { uint8_t r[8]; };
static std::vector<Ev> readtr(const char* p) { std::vector<Ev> v; FILE* f = fopen(p, "rb"); Ev e; while (fread(e.r, 1, 8, f) == 8) v.push_back(e); fclose(f); return v; }
static uint8_t sram[2048], snt[2048], schr[8192];
static int s_bgpatt = 0, s_bgon = 0, s_sh = 0, s_cnt = 0, s_mir = 2;
static void play(const Ev& e, bool shadow) {
    const uint8_t* r = e.r;
    int type = r[0], ln = r[1] | r[2] << 8;
    unsigned addr = r[3] | r[4] << 8, data = r[5], a10 = r[6];
    hold_while_held();
    if (type == 4 && vb_done) advance_to(0);
    advance_to(ln);
    if (type == 4) vb_done = true;
    if (type == 1) set_tap(0, 1, addr, data, 1, 0, 0, 0, 0, 0);
    else if (type == 2) set_tap(1, 0, 0, 0, 0, 1, addr & 0x3FFF, data, a10, 1);
    else if (type == 3) set_tap(0, 0, 0, 0, 0, 0, addr & 0x3FFF, 0, a10, 1);
    if (type != 4) clock_once();
    idle_clock();
    if (shadow) {
        if (type == 1 && addr < 0x2000) sram[addr & 0x7FF] = data;
        if (type == 1 && (addr & 0xE007) == 0x2000) s_bgpatt = data >> 4 & 1;
        if (type == 1 && (addr & 0xE007) == 0x2001) s_bgon = data >> 3 & 1;
        if (type == 1 && addr >= 0x8000) {
            if (data & 0x80) { s_sh = 0; s_cnt = 0; }
            else { s_sh |= (data & 1) << s_cnt; if (++s_cnt == 5) { if (addr < 0xA000) s_mir = s_sh & 3; s_sh = 0; s_cnt = 0; } }
        }
        if (type == 2 && (addr & 0x3FFF) < 0x2000) schr[addr & 0x1FFF] = data;
        else if (type == 2 && (addr & 0x3FFF) < 0x3F00) snt[(a10 << 10) | (addr & 0x3FF)] = data;
    }
}
struct Snap { std::vector<uint8_t> ram, nt, chr; int bgpatt, bgon, mir; };
static Snap take() { Snap x; x.ram.assign(sram, sram + 2048); x.nt.assign(snt, snt + 2048); x.chr.assign(schr, schr + 8192);
    x.bgpatt = s_bgpatt; x.bgon = s_bgon; x.mir = s_mir; return x; }
static void do_load(const Snap& st, bool mt) {
    set_tap(0,0,0,0,0,0,0,0,0,0);
    t->ss_busy = 1; for (int k = 0; k < 2000; k++) tick();
    for (int k = 0; k < 2048; k++) { set_ss((1ull << 21) | (1ull << 19) | ((uint64_t)k << 8) | st.ram[k], 0); tick(); set_ss(1ull << 21, 0); tick(); }
    for (int k = 0; k < 2048; k++) { set_ss((1ull << 21) | (1ull << 20) | ((uint64_t)k << 8) | st.nt[k], 0); tick(); set_ss(1ull << 21, 0); tick(); }
    if (mt) for (int k = 0; k < 8192; k++) { set_ss((1ull << 21) | ((uint64_t)(k & 0x7FF) << 8) | st.chr[k], 1 | (k >> 11) << 1); tick(); set_ss(1ull << 21, 0); tick(); }
    set_ss((1ull << 21) | (1ull << 49) | ((uint64_t)st.bgpatt << 27) | ((uint64_t)st.bgon << 31), 0); tick();
    set_ss((1ull << 21) | (1ull << 50) | ((uint64_t)st.mir << 51) | (8ull << 54), 0); tick();
    set_ss(1ull << 21, 0); for (int k = 0; k < 100; k++) tick();
    set_ss(0, 0); for (int k = 0; k < 2000; k++) tick();
    t->ss_busy = 0;
    memcpy(sram, st.ram.data(), 2048); memcpy(snt, st.nt.data(), 2048); memcpy(schr, st.chr.data(), 8192);
    s_bgpatt = st.bgpatt; s_bgon = st.bgon; s_mir = st.mir;
}
// tb4 rom game trace log [tmap]. Env: HANDHELD; LOADS="A:B,..." (at trace frame A load the state of trace frame B, then
// replay from B; B may be later than A: the states come from a first pass over the trace); GAME_DELAY clocks.
int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    t = new Vwv_feed;
    outf = fopen(argv[4], "w");
    int game = atoi(argv[2]);
    set_ss(0, 0);
    t->ss_busy = 0; t->docked = getenv("HANDHELD") ? 0 : 1;
    t->reset = 1; t->frame_start = 0; t->load = 0;
    for (int i = 0; i < 20; i++) tick();
    t->reset = 0;
    FILE* f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> rom(sz); fread(rom.data(), 1, sz, f); fclose(f);
    std::vector<Ev> tr = readtr(argv[3]);
    std::vector<long> fstart; for (size_t i = 0; i < tr.size(); i++) if (tr[i].r[0] == 4) fstart.push_back(i);
    std::vector<std::pair<long,long>> loads;
    if (getenv("LOADS")) { char* s = strdup(getenv("LOADS")); for (char* p = strtok(s, ","); p; p = strtok(0, ",")) { long a, b; sscanf(p, "%ld:%ld", &a, &b); loads.push_back({a, b}); } }
    std::map<long, Snap> saved;
    { std::map<long,bool> want; for (auto& l : loads) want[l.second] = true;
      size_t k = 0;
      for (size_t i = 0; i < tr.size(); i++) {
          if (tr[i].r[0] == 4) { if (want.count(k)) saved[k] = take(); k++; }
          const uint8_t* r = tr[i].r; int type = r[0]; unsigned addr = r[3] | r[4] << 8, data = r[5], a10 = r[6];
          // the shadow part of play() without the device
          if (type == 1 && addr < 0x2000) sram[addr & 0x7FF] = data;
          if (type == 1 && (addr & 0xE007) == 0x2000) s_bgpatt = data >> 4 & 1;
          if (type == 1 && (addr & 0xE007) == 0x2001) s_bgon = data >> 3 & 1;
          if (type == 1 && addr >= 0x8000) {
              if (data & 0x80) { s_sh = 0; s_cnt = 0; }
              else { s_sh |= (data & 1) << s_cnt; if (++s_cnt == 5) { if (addr < 0xA000) s_mir = s_sh & 3; s_sh = 0; s_cnt = 0; } }
          }
          if (type == 2 && (addr & 0x3FFF) < 0x2000) schr[addr & 0x1FFF] = data;
          else if (type == 2 && (addr & 0x3FFF) < 0x3F00) snt[(a10 << 10) | (addr & 0x3FF)] = data;
      }
      memset(sram, 0, sizeof sram); memset(snt, 0, sizeof snt); memset(schr, 0, sizeof schr); s_bgpatt = s_bgon = s_sh = s_cnt = 0; s_mir = 2; }
    { int prg = rom[4] * 0x4000, chr = rom[5] * 0x2000;
      for (int a = 0; a < prg; a++) sdram[a] = rom[16 + a];
      for (int a = 0; a < chr; a++) sdram[0x200000 + a] = rom[16 + prg + a];
      bool first = getenv("PKGFIRST") != 0;
      t->slots_done = 0;
      if (getenv("PKG")) { FILE* pf = fopen(getenv("PKG"), "rb"); std::vector<uint8_t> b(0x10000); size_t n = fread(b.data(), 1, 0x10000, pf); fclose(pf);
          b.resize(n); fprintf(stderr, "package %zu bytes\n", n);
          if (getenv("PKG_AT")) { pkg_at = atol(getenv("PKG_AT")); pkg_late = b; }
          else if (first) { memcpy(&sdram[0x1E00000], b.data(), n); slot13(1, n, n); }
          else pk_pending = b; }
      if (getenv("DM_LAT")) dm_lat = atoi(getenv("DM_LAT"));
      if (first || getenv("PKG_AT")) t->slots_done = 1; }
    download(rom);
    if (!getenv("PKGFIRST") && !getenv("PKG_AT")) {
        long fr = 262L * 1364, sl = getenv("SLOTS") ? atol(getenv("SLOTS")) : 10;
        if (!pk_pending.empty()) ev_slot13 = clk_n + sl * fr;
        ev_done = clk_n + sl * fr + fr / 4;
    }
#ifdef V2
    long gd = getenv("GAME_DELAY") ? atol(getenv("GAME_DELAY")) : 0;
    for (long i = 0; i < gd; i++) idle_clock();
    t->game = game;
#endif
    std::map<long,long> trig; for (auto& l : loads) trig[fstart[l.first]] = l.second;
    std::map<long,long> idx_of_frame; for (size_t k = 0; k < fstart.size(); k++) idx_of_frame[fstart[k]] = k;
    std::map<long,bool> done;
    size_t i = 0;
    while (i < tr.size()) {
        if (tr[i].r[0] == 4 && trig.count(i) && !done[i]) {
            done[i] = true;
            long b = trig[i];
            do_load(saved[b], game == 2);
            fprintf(outf, "LOAD at trace frame %ld of state %ld\n", idx_of_frame[i], b);
            i = fstart[b];
            vb_done = false;
            play(tr[i], true); i++;
            continue;
        }
        play(tr[i], true); i++;
    }
    for (int k = 0; k < 262 * 1364; k++) idle_clock();
    printf("frames=%ld shown=%ld late=%ld dma=%ld pkg_on=%d paused_ms=%ld\n", frames - logbase, shown, late, dm_count, (int)t->pkg_on, held_clks * 1000 / 21477270);
    fclose(outf);
    if (argc > 5) { FILE* o = fopen(argv[5], "wb"); fwrite(tmap, sizeof tmap, 1, o); fclose(o); }
    return 0;
}
