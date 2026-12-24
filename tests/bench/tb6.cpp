// tb6 (Phase 2): one persistent device and SDRAM across several cartridge loads, from a script. Built from tb5.
// Dec 23: loads follow the Pocket's own order by default (OS 3.0 debug log): the ROM (slot 0), then the save and
// resume slots, then the package (slot 13), then "all complete" (008F); the game runs from the end of its download
// unless the core holds it (candidate, -DHOLD: wv_feed pk_hold), and while it is held the NES is paused: no NES
// scanlines or frames pass, only the view's own frames. CPU RAM and CHR RAM are mirrored into the SDRAM model at
// 0x380000 and 0x200000, as the core keeps them there.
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
static std::vector<uint8_t> sdram(0x2000000, 0);
static int dm_seen = 0, dm_wait = -1, dm_lat = 40;
static long dm_count = 0;
static std::vector<uint8_t> pkg_late; static long pkg_at = -1;   // PKG_AT=n: the package reaches SDRAM at view frame n
static Vwv_feed* t;
static int line = 0, line_clk = 0;
static bool vb_done = false;
static FILE* outf;
static uint16_t tmap[65536];
static long frames = 0, shown = 0, late = 0, logbase = 0;
static int prev_new = 0;
static bool logging = true;
static uint8_t chrcopy[65536];
static long clk_n = 0, ev_slot13 = -1, ev_done = -1, held_clks = 0;
static std::vector<uint8_t> pk_pending; static long pk_req = 0;
static void slot13(int fresh, long size, long count);
static void tick() {
    t->clk = 0; t->eval(); t->clk = 1; t->eval(); if (t->tm_we) tmap[t->tm_addr] = t->tm_data;
    clk_n++;
    if (t->chr_we) chrcopy[t->chr_addr] = t->chr_data;
    if (clk_n == ev_slot13) { memcpy(&sdram[0x1E00000], pk_pending.data(), pk_pending.size()); slot13(1, pk_req, pk_pending.size()); }
    if (clk_n == ev_done) t->slots_done = 1;
#ifdef DMSTALL
    bool dm_ok = !t->ss_busy;                   // R1 fix (resume_port): no dm word while the engine runs
#else
    bool dm_ok = true;
#endif
    if (t->dm_req != dm_seen && dm_wait < 0) dm_wait = dm_lat;
    if (dm_wait > 0) dm_wait--;
    else if (dm_wait == 0 && dm_ok) {
        uint64_t v = 0; uint32_t a = (uint32_t)t->dm_addr << 3;
        for (int j = 0; j < 8; j++) v |= (uint64_t)sdram[(a + j) & 0x1FFFFFF] << (8 * j);
        t->dm_rdata = v; dm_seen = t->dm_req; t->dm_done = dm_seen; dm_wait = -1; dm_count++;
    }
}
static int pal_we = 0; static unsigned pal_a = 0, pal_d = 0;   // trace type 6: the PPU's palette tap, for one clock
static void set_tap(int ppu_ce, int cpu_ce, unsigned addr, unsigned dbus, int mw, int ntw, unsigned paddr, unsigned pdata, int a10, int vce) {
    uint32_t w[4] = {0, 0, 0, 0};
    auto put = [&](int lo, int width, uint64_t v) { for (int i = 0; i < width; i++) if (v >> i & 1) w[(lo + i) / 32] |= 1u << ((lo + i) % 32); };
    put(0, 1, ppu_ce); put(8, 1, cpu_ce); put(9, 16, addr); put(25, 8, dbus); put(33, 1, mw);
    put(34, 1, ntw); put(35, 14, paddr); put(49, 8, pdata); put(57, 1, a10); put(58, 1, vce);
    put(80, 1, pal_we); put(81, 4, pal_a); put(85, 6, pal_d); pal_we = 0;
    put(100, 9, line);
    for (int i = 0; i < 4; i++) t->tap[i] = w[i];
}
#ifdef HOLD
#define HELD (t->pk_hold != 0)
#else
#define HELD false
#endif
static const long FR = 262L * 1364;
static long vc = 0;                              // the view's own frame timing (runs on while the NES is paused)
static void frame_tick(bool nes);
static void clock_once() { frame_tick(true); }
static void frame_tick(bool nes) {
    t->frame_start = (vc == 160L * 1364);
    int pn = t->rootp->wv_feed__DOT__p_new;
    if (t->frame_start && t->show_map && !pn) late++;
    prev_new = pn;
    tick();
    if (t->frame_start) {
        frames++; shown += t->show_map;
        if (frames == pkg_at) { memcpy(&sdram[0x1E00000], pkg_late.data(), pkg_late.size()); fprintf(stderr, "package arrives at frame %ld\n", frames); }
#ifdef V2
        int solid = t->solid;
#else
        int solid = 0;
#endif
        if (getenv("TMEVERY") && logging && (frames - logbase) % atol(getenv("TMEVERY")) == 0) {
            char p[512]; snprintf(p, sizeof p, "%s_%06ld.tm", getenv("TMDUMP"), frames - logbase);
            FILE* o = fopen(p, "wb"); fwrite(tmap, sizeof tmap, 1, o); fclose(o); }
        if (logging) fprintf(outf, "%ld show=%d solid=%d v=%d,%d c=%d,%d chr=%d blank=%d reg=%016llx%s\n", frames - logbase, t->show_map, solid,
            (int16_t)t->vx, (int16_t)t->vy, (int16_t)t->cx, (int16_t)t->cy, t->chr_bank, t->blank, (unsigned long long)t->region,
            getenv("LOGPKG") ? (t->pkg_on ? " pkg=1" : " pkg=0") : "");
    }
    t->frame_start = 0;
    vc = vc + 1 == FR ? 0 : vc + 1;
    if (!nes) { held_clks++; return; }
    if (++line_clk == 1364) { line_clk = 0; line = line == 261 ? 0 : line + 1; if (line == 0) vb_done = false; }
}
static void idle_clock() { set_tap(0, 0, 0, 0, 0, 0, 0, 0, 0, 0); clock_once(); }
static void held_clock() { set_tap(0, 0, 0, 0, 0, 0, 0, 0, 0, 0); frame_tick(false); }   // the NES paused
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
static bool chr_is_ram = false;
static void play(const Ev& e, bool shadow) {
    const uint8_t* r = e.r;
    int type = r[0], ln = r[1] | r[2] << 8;
    unsigned addr = r[3] | r[4] << 8, data = r[5], a10 = r[6];
    while (HELD) held_clock();
    if (type == 1 && addr < 0x2000) sdram[0x380000 + (addr & 0x7FF)] = data;          // the NES RAM, in SDRAM
    if ((type == 2 || type == 5) && chr_is_ram && (addr & 0x3FFF) < 0x2000) sdram[0x200000 + (addr & 0x1FFF)] = data;   // CHR RAM
    if (type == 4 && vb_done) advance_to(0);
    advance_to(ln);
    if (type == 4) vb_done = true;
    if (type == 1) set_tap(0, 1, addr, data, 1, 0, 0, 0, 0, 0);
    else if (type == 2) set_tap(1, 0, 0, 0, 0, 1, addr & 0x3FFF, data, a10, 1);
    else if (type == 3) set_tap(0, 0, 0, 0, 0, 0, addr & 0x3FFF, 0, a10, 1);
    else if (type == 5) set_tap(1, 0, 0, 0, 0, 1, addr & 0x3FFF, data, a10, 0);   // a PPU write without CIRAM (CHR)
    else if (type == 6) { pal_we = 1; pal_a = addr & 15; pal_d = data & 63; set_tap(1, 0, 0, 0, 0, 0, 0, 0, 0, 0); }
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
        if ((type == 2 || type == 5) && (addr & 0x3FFF) < 0x2000) schr[addr & 0x1FFF] = data;
        else if (type == 2 && (addr & 0x3FFF) < 0x3F00) snt[(a10 << 10) | (addr & 0x3FF)] = data;
    }
}
struct Snap { std::vector<uint8_t> ram, nt, chr; int bgpatt, bgon, mir; };
static Snap take() { Snap x; x.ram.assign(sram, sram + 2048); x.nt.assign(snt, snt + 2048); x.chr.assign(schr, schr + 8192);
    x.bgpatt = s_bgpatt; x.bgon = s_bgon; x.mir = s_mir; return x; }
static int load_pace = 2;                       // clocks per state byte (LOAD_PACE; the Pocket's bridge: about 8)
static void ss_byte(uint64_t lo, unsigned hi3) {
    set_ss(lo, hi3); tick(); set_ss(1ull << 21, 0); for (int i = 1; i < load_pace; i++) tick();
}
static void do_load(const Snap& st, bool mt) {
    // a state load: the engine runs (ss_busy) and writes the game's memory byte by byte; the SDRAM copies of the NES
    // RAM and CHR RAM change byte by byte too, as the engine writes them (review R2: a copy can race with them)
    set_tap(0,0,0,0,0,0,0,0,0,0);
    t->ss_busy = 1; for (int k = 0; k < 2000; k++) tick();
    for (int k = 0; k < 2048; k++) { sdram[0x380000 + k] = st.ram[k]; ss_byte((1ull << 21) | (1ull << 19) | ((uint64_t)k << 8) | st.ram[k], 0); }
    for (int k = 0; k < 2048; k++) ss_byte((1ull << 21) | (1ull << 20) | ((uint64_t)k << 8) | st.nt[k], 0);
    if (mt || chr_is_ram) for (int k = 0; k < 8192; k++) {
        if (chr_is_ram) sdram[0x200000 + k] = st.chr[k];
        ss_byte((1ull << 21) | ((uint64_t)(k & 0x7FF) << 8) | st.chr[k], 1 | (k >> 11) << 1);
    }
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

// Trace types 1-4 as tb5. Two more, as the real core sends them (games/check/rtltrace writes them; older traces don't
// have them): 5, a PPU write with CIRAM not enabled (CHR RAM: the copy hears it, the nametables don't); 6, a background
// palette write on the PPU's palette tap (address = entry 0-15, $3F10/14/18/1C already folded), not a nametable write.
// Env TMEVERY=N TMDUMP=PREFIX: the tile map every N logged frames, to PREFIX_<frame>.tm.
// tb6 SCRIPT LOG: one wv_feed + firmware + SDRAM for the whole script (no clearing between loads). Script lines:
//   step NAME ROM TRACE FRAMES [options]
// Each step is one load in the Pocket's order: the ROM, then (SLOTS frames of the view later, default 10, for the
// save and resume slots) the package if any, then "all complete" a quarter frame after it. Options:
//   pkg=FILE       the Pocket writes FILE into slot 13 (SDRAM 0x1E00000) in this load; without it nothing is
//                  written and what the SDRAM held stays
//   pkgtrunc=N     only its first N bytes (a shorter file); pkgint=N: the transfer is cut off after N bytes
//   pkgfirst       the old bench order: the package before the ROM, "all complete" at the end of the download
//   pkgat=N        (old) the package and "all complete" at the game's frame N
//   slots=N        frames of the view between the ROM and the package
//   restart        Start fresh: the game restarts (the core's reset), no download and no slots
//   resume=B       auto-resume: the game is held from its start (half a second, after the package with -DHOLD),
//                  then the state of trace frame B loads and the game runs on from B
//   wake=B         the Pocket's own state load (a wake) of trace frame B as "all complete" comes; the game then
//                  runs on from B
//   wakeat=US      with wake=: the Pocket's state load starts US microseconds after all complete (default 0)
//   noslots        "all complete" never comes (the hold must end by its own time limit)
//   game=N         the game the core recognizes (1 Blaster Master, 2 Metroid): no hold must ever appear
//   log=FILE       this step's frames also go to FILE, numbered from the end of the download
//   tm=FILE        the wide-view tile map at the end of the step
// Prints one summary line per step; the LOG has every frame.
#ifndef FWPS
#define FWPS 0x5B30                              // pkg_status in src/fw/fw.elf built from d5011b5
#endif
static const int FW_PKG_STATUS = FWPS / 4;
// CAND: the candidate core's slot-13 report (branch v3-pkg-session): fresh, size and bytes written in this load.
static void slot13(int fresh, long size, long count) {
#ifdef CAND
    t->pk_fresh = fresh; t->pk_size = size; t->pk_count = count;
#endif
}
static Snap snap_at(const std::vector<Ev>& tr, long b) {
    // the game's state at the start of trace frame b, from the trace alone (no device)
    memset(sram, 0, sizeof sram); memset(snt, 0, sizeof snt); memset(schr, 0, sizeof schr);
    s_bgpatt = s_bgon = s_sh = s_cnt = 0; s_mir = 2;
    long k = 0;
    for (size_t i = 0; i < tr.size(); i++) {
        const uint8_t* r = tr[i].r; int type = r[0]; unsigned addr = r[3] | r[4] << 8, data = r[5], a10 = r[6];
        if (type == 4 && k++ == b) break;
        if (type == 1 && addr < 0x2000) sram[addr & 0x7FF] = data;
        if (type == 1 && (addr & 0xE007) == 0x2000) s_bgpatt = data >> 4 & 1;
        if (type == 1 && (addr & 0xE007) == 0x2001) s_bgon = data >> 3 & 1;
        if ((type == 2 || type == 5) && (addr & 0x3FFF) < 0x2000) schr[addr & 0x1FFF] = data;
        else if (type == 2 && (addr & 0x3FFF) < 0x3F00) snt[(a10 << 10) | (addr & 0x3FF)] = data;
    }
    Snap x = take();
    memset(sram, 0, sizeof sram); memset(snt, 0, sizeof snt); memset(schr, 0, sizeof schr);
    s_bgpatt = s_bgon = s_sh = s_cnt = 0; s_mir = 2;
    return x;
}
static const long RES_DELAY = 10737000;          // save_state_controller: half a second before a resume loads
int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    t = new Vwv_feed;
    outf = fopen(argv[2], "w");
    set_ss(0, 0);
    t->ss_busy = 0; t->docked = getenv("HANDHELD") ? 0 : 1;
    t->reset = 1; t->frame_start = 0; t->load = 0; t->slots_done = 1;
    for (int i = 0; i < 20; i++) tick();
    t->reset = 0;
    if (getenv("DM_LAT")) dm_lat = atoi(getenv("DM_LAT"));
    if (getenv("LOAD_PACE")) load_pace = atoi(getenv("LOAD_PACE"));
    FILE* sc = fopen(argv[1], "r"); char ln[1024];
    while (fgets(ln, sizeof ln, sc)) {
        char name[64], romf[512], trf[512]; long nfr;
        if (ln[0] != 's' || sscanf(ln, "step %63s %511s %511s %ld", name, romf, trf, &nfr) != 4) continue;
        std::string pkgf, logf, tmf; long pkat = -1, ptrunc = -1, pint = -1, slots = 10, resume = -1, wake = -1, gopt = 0, wakeat_us = 0;
        bool pkgfirst = false, restart = false, noslots = false;
        for (char* p = strtok(ln, " \t\n"); p; p = strtok(0, " \t\n")) {
            if (!strncmp(p, "pkg=", 4)) pkgf = p + 4;
            else if (!strncmp(p, "pkgat=", 6)) pkat = atol(p + 6);
            else if (!strncmp(p, "pkgtrunc=", 9)) ptrunc = atol(p + 9);
            else if (!strncmp(p, "pkgint=", 7)) pint = atol(p + 7);
            else if (!strncmp(p, "slots=", 6)) slots = atol(p + 6);
            else if (!strncmp(p, "resume=", 7)) resume = atol(p + 7);
            else if (!strncmp(p, "wake=", 5)) wake = atol(p + 5);
            else if (!strncmp(p, "wakeat=", 7)) wakeat_us = atol(p + 7);
            else if (!strncmp(p, "game=", 5)) gopt = atol(p + 5);
            else if (!strncmp(p, "log=", 4)) logf = p + 4;
            else if (!strncmp(p, "tm=", 3)) tmf = p + 3;
            else if (!strcmp(p, "pkgfirst")) pkgfirst = true;
            else if (!strcmp(p, "restart")) restart = true;
            else if (!strcmp(p, "noslots")) noslots = true;
        }
        FILE* f = fopen(romf, "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
        std::vector<uint8_t> rom(sz); fread(rom.data(), 1, sz, f); fclose(f);
        std::vector<Ev> tr = readtr(trf);
        std::vector<long> fstart; for (size_t i = 0; i < tr.size(); i++) if (tr[i].r[0] == 4) fstart.push_back(i);
        std::vector<uint8_t> pk;
        if (!pkgf.empty()) { FILE* pf = fopen(pkgf.c_str(), "rb"); pk.resize(0x10000); pk.resize(fread(pk.data(), 1, 0x10000, pf)); fclose(pf);
            if (ptrunc >= 0 && ptrunc < (long)pk.size()) pk.resize(ptrunc); }
        long req = pk.size();                            // the size the Pocket asks to write
        if (pint >= 0 && pint < (long)pk.size()) pk.resize(pint);
        Snap ws; if (wake >= 0) ws = snap_at(tr, wake);
        Snap rs; if (resume >= 0) rs = snap_at(tr, resume);
        int prg = rom[4] * 0x4000, chr = rom[5] * 0x2000;
        chr_is_ram = chr == 0;
        long f0 = frames, sh0 = shown, dm0 = dm_count, first_on = -1, first_show = -1, nshow = 0, h0 = held_clks;
        bool hold_seen_builtin = false;
        fprintf(outf, "STEP %s rom=%s pkg=%s bytes=%zu at=%ld\n", name, romf, pkgf.empty() ? "-" : pkgf.c_str(), pk.size(), pkat);
        FILE* main_out = outf; FILE* sl = logf.empty() ? 0 : fopen(logf.c_str(), "w");
        logbase = frames;
        memset(sram, 0, sizeof sram); memset(snt, 0, sizeof snt); memset(schr, 0, sizeof schr);
        if (!restart) {
            t->slots_done = 0; slot13(0, 0, 0); ev_slot13 = ev_done = -1;
            for (int a = 0; a < prg; a++) sdram[a] = rom[16 + a];
            for (int a = 0; a < chr; a++) sdram[0x200000 + a] = rom[16 + prg + a];
            memset(&sdram[0x380000], 0, 2048);
            if (chr_is_ram) memset(&sdram[0x200000], 0, 8192);
            if (!pk.empty() && pkgfirst && pkat < 0) { memcpy(&sdram[0x1E00000], pk.data(), pk.size()); slot13(1, req, pk.size()); }
            pkg_at = -1;
            if (!pk.empty() && pkat >= 0) { pkg_late = pk; }
            download(rom);
            t->game = gopt;
            if (pkat < 0) {
                if (pkgfirst) t->slots_done = 1;
                else {
                    if (!pk.empty()) { pk_pending = pk; pk_req = req; ev_slot13 = clk_n + slots * FR; }
                    ev_done = clk_n + slots * FR + FR / 4;
                    if (noslots) ev_slot13 = ev_done = -1;
                }
            }
        } else {
            memset(&sdram[0x380000], 0, 2048);
        }
        if (sl) outf = sl;
        // the game's run: held (paused) while the core holds it; a resume holds it half a second more (after the
        // hold with -DHOLD, where the resume waits for the package; from the start of the game without it)
        auto watch = [&]() {
            long fr = frames - f0;
            if (t->pkg_on && first_on < 0) first_on = fr;
            if (t->show_map && first_show < 0) first_show = fr;
#ifdef HOLD
            if (gopt != 0 && t->pk_hold) hold_seen_builtin = true;
#endif
        };
        bool wake_done = wake < 0;
        long start = 0;
        auto wake_hook = [&]() -> bool {
            if (!wake_done && ev_done >= 0 && clk_n >= ev_done + wakeat_us * 21477 / 1000) { do_load(ws, false); wake_done = true; return true; }
            return false;
        };
        if (resume >= 0) {
            while (HELD) { held_clock(); watch(); wake_hook(); }
            for (long k = 0; k < RES_DELAY; k++) { held_clock(); if ((k & 1023) == 0) watch(); }
            do_load(rs, false);
            start = resume;
        }
        long k = start, stop = nfr + start;
        size_t i = start < (long)fstart.size() ? fstart[start] : 0;
        if (start == 0) i = 0;
        while (i < tr.size()) {
            while (HELD) { held_clock(); watch(); if (wake_hook()) { i = fstart[wake]; k = wake; stop = wake + nfr; } }
            if (wake_hook()) { i = fstart[wake]; k = wake; stop = wake + nfr; continue; }
            if (tr[i].r[0] == 4) {
                if (k == pkat && !pkg_late.empty()) { memcpy(&sdram[0x1E00000], pkg_late.data(), pkg_late.size()); slot13(1, req, pkg_late.size()); t->slots_done = 1;
                    fprintf(outf, "PKG arrives at step frame %ld\n", k); pkg_late.clear(); }
                if (++k > stop) break;
            }
            play(tr[i], true);
            watch();
            i++;
        }
        outf = main_out; if (sl) fclose(sl);
        if (!tmf.empty()) { FILE* o = fopen(tmf.c_str(), "wb"); fwrite(tmap, sizeof tmap, 1, o); fclose(o); }
        nshow = shown - sh0;
        uint32_t st = t->rootp->wv_feed__DOT__fw__DOT__mem[FW_PKG_STATUS];
        // package mode on a CHR RAM game: its CHR copy (bank 0) must equal the game's CHR RAM, and each capture
        // register the game's RAM byte it captures (as of the last scroll write, which the trace's frames end on)
        long chr_bad = -1, cap_bad = -1;
#ifdef HOLD
        if (t->pkg_on) {
            cap_bad = 0;
            const uint8_t* rr[12] = {&t->rootp->wv_feed__DOT__r14, &t->rootp->wv_feed__DOT__r1c, &t->rootp->wv_feed__DOT__r1d,
                &t->rootp->wv_feed__DOT__r1e, &t->rootp->wv_feed__DOT__r1f, &t->rootp->wv_feed__DOT__r402, &t->rootp->wv_feed__DOT__r403,
                &t->rootp->wv_feed__DOT__r404, &t->rootp->wv_feed__DOT__r405, &t->rootp->wv_feed__DOT__rf1, &t->rootp->wv_feed__DOT__rfc,
                &t->rootp->wv_feed__DOT__rfd};
            for (int k = 0; k < 12; k++) { int a = t->rootp->wv_feed__DOT__cap_a[k] & 0x7FF; if (a != 0x7FF && *rr[k] != sram[a]) cap_bad++; }
            if (chr_is_ram) { chr_bad = 0; for (int k = 0; k < 8192; k++) chr_bad += chrcopy[k] != schr[k]; }
        }
#endif
        printf("%-22s slot13_bytes=%-5zu%s first_pkg_on=%-4ld first_wide=%-4ld shown=%-4ld/%-4ld pkg_on_end=%d fw_pkg_status=%u dma_words=%ld paused_ms=%ld chr_wrong=%ld cap_wrong=%ld%s\n",
               name, pk.size(), pkat >= 0 ? "(late)" : "      ", first_on, first_show, nshow, frames - f0, (int)t->pkg_on, st, dm_count - dm0,
               (held_clks - h0) * 1000 / 21477270, chr_bad, cap_bad, hold_seen_builtin ? " HOLD_ON_BUILTIN_GAME" : "");
        fflush(stdout);
    }
    fclose(outf);
    return 0;
}
