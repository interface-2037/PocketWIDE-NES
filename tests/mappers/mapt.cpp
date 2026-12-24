// Mapper bench for PocketWIDE NES 3.0: drives one upstream mapper module with CPU register writes and PPU
// fetches, and checks every PRG/CHR window and the nametable mirroring against reference models written from
// the NESdev wiki descriptions. Random register traffic plus directed checks (MMC1 reset, MMC3 IRQ, MMC2/4
// latches). No ROM data: only addresses are compared.
#include "Vtop.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <vector>
#include <functional>

static Vtop* T;
static int fails = 0, checks = 0;
static std::string ctx;

static void tick() { T->clk = 0; T->eval(); T->clk = 1; T->eval(); }
// one CPU cycle: 12 master clocks, ce on the first, cpu_ce on the seventh
static void cpu_cycle() {
    for (int i = 0; i < 12; i++) { T->ce = (i == 0); T->cpu_ce = (i == 6); tick(); }
    T->ce = 0; T->cpu_ce = 0;
}
static void idle(int n = 2) { T->prg_write = 0; T->prg_read = 1; T->prg_ain = 0x0000; for (int i = 0; i < n; i++) cpu_cycle(); }
static void wr(uint16_t a, uint8_t v) {
    T->prg_ain = a; T->prg_din = v; T->prg_write = 1; T->prg_read = 0; cpu_cycle();
    T->prg_write = 0; idle(2);
}
static void chr_fetch(uint16_t a) {  // a PPU read the mapper can see (latches, A12)
    T->chr_ain = a; T->chr_read = 1; cpu_cycle(); T->chr_read = 0;
}

struct Model {
    int P, C;                // PRG and CHR bytes (C = CHR RAM size when chr_ram)
    bool chr_ram = false;
    bool vert = true;        // header mirroring
    virtual ~Model() {}
    virtual void write(uint16_t a, uint8_t v) = 0;
    virtual long prg(uint16_t a) = 0;          // ROM offset for $8000-$FFFF
    virtual long chr(uint16_t a) = 0;          // CHR offset for $0000-$1FFF
    virtual int a10(uint16_t a) { return vert ? (a >> 10) & 1 : (a >> 11) & 1; }
    virtual void fetch(uint16_t) {}
    virtual std::vector<uint16_t> regs() = 0;  // register addresses for random writes
};

static int mir(int m, uint16_t a) {  // 0 one-screen low, 1 one-screen high, 2 vertical, 3 horizontal
    return m == 0 ? 0 : m == 1 ? 1 : m == 2 ? (a >> 10) & 1 : (a >> 11) & 1;
}

struct NROM : Model {
    void write(uint16_t, uint8_t) override {}
    long prg(uint16_t a) override { return (a - 0x8000) & (P - 1); }
    long chr(uint16_t a) override { return a & (C - 1); }
    std::vector<uint16_t> regs() override { return {0x8000, 0xC000}; }
};
struct UxROM : Model {
    int r = 0;
    void write(uint16_t a, uint8_t v) override { if (a & 0x8000) r = v; }
    long prg(uint16_t a) override {
        long b = a < 0xC000 ? r : P / 16384 - 1;
        return (b * 16384 + (a & 0x3FFF)) & (P - 1);
    }
    long chr(uint16_t a) override { return a & (C - 1); }
    std::vector<uint16_t> regs() override { return {0x8000, 0xA123, 0xFFFF}; }
};
struct CNROM : Model {
    int r = 0;
    void write(uint16_t a, uint8_t v) override { if (a & 0x8000) r = v & 3; }
    long prg(uint16_t a) override { return (a - 0x8000) & (P - 1); }
    long chr(uint16_t a) override { return (r * 8192 + (a & 0x1FFF)) & (C - 1); }
    std::vector<uint16_t> regs() override { return {0x8000, 0xFFFF}; }
};
struct AxROM : Model {
    int r = 0;
    void write(uint16_t a, uint8_t v) override { if (a & 0x8000) r = v; }
    long prg(uint16_t a) override { return ((r & 7) * 32768L + (a & 0x7FFF)) & (P - 1); }
    long chr(uint16_t a) override { return a & (C - 1); }
    int a10(uint16_t) override { return (r >> 4) & 1; }
    std::vector<uint16_t> regs() override { return {0x8000, 0xFFFF}; }
};
struct M94 : Model {   // UN1ROM
    int r = 0;
    void write(uint16_t a, uint8_t v) override { if (a & 0x8000) r = (v >> 2) & 7; }
    long prg(uint16_t a) override { long b = a < 0xC000 ? r : P / 16384 - 1; return (b * 16384 + (a & 0x3FFF)) & (P - 1); }
    long chr(uint16_t a) override { return a & (C - 1); }
    std::vector<uint16_t> regs() override { return {0x8000, 0xFFFF}; }
};
struct M180 : Model {  // fixed first bank, switchable $C000
    int r = 0;
    void write(uint16_t a, uint8_t v) override { if (a & 0x8000) r = v & 7; }
    long prg(uint16_t a) override { long b = a < 0xC000 ? 0 : r; return (b * 16384 + (a & 0x3FFF)) & (P - 1); }
    long chr(uint16_t a) override { return a & (C - 1); }
    std::vector<uint16_t> regs() override { return {0x8000, 0xFFFF}; }
};
struct GxROM : Model {
    int r = 0;
    void write(uint16_t a, uint8_t v) override { if (a & 0x8000) r = v; }
    long prg(uint16_t a) override { return (((r >> 4) & 3) * 32768L + (a & 0x7FFF)) & (P - 1); }
    long chr(uint16_t a) override { return ((r & 3) * 8192L + (a & 0x1FFF)) & (C - 1); }
    std::vector<uint16_t> regs() override { return {0x8000, 0xFFFF}; }
};
struct MMC1m : Model {
    int sh = 0, n = 0, ctl = 0x0C, c0 = 0, c1 = 0, pr = 0;
    void write(uint16_t a, uint8_t v) override {
        if (!(a & 0x8000)) return;
        if (v & 0x80) { sh = 0; n = 0; ctl |= 0x0C; return; }
        sh |= (v & 1) << n; n++;
        if (n == 5) {
            switch ((a >> 13) & 3) { case 0: ctl = sh; break; case 1: c0 = sh; break; case 2: c1 = sh; break; case 3: pr = sh; break; }
            sh = 0; n = 0;
        }
    }
    long prg(uint16_t a) override {
        int m = (ctl >> 2) & 3, hi = (P == 524288) ? (c0 & 0x10) : 0; long b;
        int r = pr & 0xF;
        if (m < 2) b = (r & 0xE) + (a >= 0xC000);
        else if (m == 2) b = a < 0xC000 ? 0 : r;
        else b = a < 0xC000 ? r : 0xF;
        return ((hi + b) * 16384L + (a & 0x3FFF)) & (P - 1);
    }
    long chr(uint16_t a) override {
        long b = (ctl & 0x10) ? (a < 0x1000 ? c0 : c1) : ((c0 & 0x1E) + (a >= 0x1000));
        return (b * 4096 + (a & 0xFFF)) & (C - 1);
    }
    int a10(uint16_t a) override { return mir(ctl & 3, a); }
    std::vector<uint16_t> regs() override { return {0x8000, 0xA000, 0xC000, 0xE000, 0x9FFF, 0xBFFF, 0xDFFF, 0xFFFF}; }
};
struct MMC3m : Model {
    int bs = 0, R[8] = {0, 2, 4, 5, 6, 7, 0, 1}, mirr = 0, latch = 0, cnt = 0, reload = 0, en = 0, irq = 0;
    int kind = 4;  // 4 MMC3, 118 TxSROM, 119 TQROM, 206 Namco 108
    void write(uint16_t a, uint8_t v) override {
        if (!(a & 0x8000)) return;
        if (kind == 206 && a >= 0xA000) return;
        int odd = a & 1;
        switch ((a >> 13) & 3) {
            case 0: if (!odd) bs = kind == 206 ? (v & 7) : v; else R[bs & 7] = v; break;
            case 1: if (!odd) mirr = v & 1; break;
            case 2: if (!odd) latch = v; else { cnt = 0; reload = 1; } break;
            case 3: if (!odd) { en = 0; irq = 0; } else en = 1; break;
        }
    }
    int bank1k(uint16_t a) {  // the CHR register value (with sub-bank) for pattern address a
        int inv = (bs >> 7) & 1, x = ((a >> 12) & 1) ^ inv;
        if (!x) { int r = R[(a >> 11) & 1]; return (r & 0xFE) | ((a >> 10) & 1); }
        return R[2 + ((a >> 10) & 3)];
    }
    long prg(uint16_t a) override {
        int n = P / 8192, m = (bs >> 6) & 1, s = (a >> 13) & 3; long b;
        if (s == 0) b = m ? n - 2 : R[6]; else if (s == 1) b = R[7]; else if (s == 2) b = m ? R[6] : n - 2; else b = n - 1;
        if (kind == 206) b &= 0x0F;
        return (b * 8192 + (a & 0x1FFF)) & (P - 1);
    }
    long chr(uint16_t a) override {
        int b = bank1k(a);
        if (kind == 206) b &= 0x3F;
        if (kind == 119 && (b & 0x40)) return -1 - (((b & 7) * 1024L) + (a & 0x3FF));  // CHR RAM, encoded negative
        if (kind == 119) b &= 0x3F;
        return (b * 1024L + (a & 0x3FF)) & (C - 1);
    }
    int a10(uint16_t a) override {
        if (kind == 118) return (bank1k(((a >> 10) & 3) << 10) >> 7) & 1;  // NT uses the bank for pattern $0000-$0FFF, inversion applied
        if (kind == 206) return vert ? (a >> 10) & 1 : (a >> 11) & 1;
        return mirr ? (a >> 11) & 1 : (a >> 10) & 1;
    }
    void a12_rise() {
        if (cnt == 0 || reload) { cnt = latch; reload = 0; } else cnt--;
        if (cnt == 0 && en) irq = 1;
    }
    std::vector<uint16_t> regs() override {
        if (kind == 206) return {0x8000, 0x8001, 0x9FFE, 0x9FFF, 0xA000, 0xE001};
        return {0x8000, 0x8001, 0x9FFE, 0x9FFF, 0xA000, 0xBFFE};
    }
};
struct MMC2m : Model {
    int pr = 0, b[4] = {0, 0, 0, 0}, mirr = 0, l0 = 0, l1 = 0;  // latch 0 = FD
    bool mmc4 = false;
    void write(uint16_t a, uint8_t v) override {
        if (!(a & 0x8000)) return;
        switch ((a >> 12) & 7) {
            case 2: pr = v & 0xF; break; case 3: b[0] = v & 0x1F; break; case 4: b[1] = v & 0x1F; break;
            case 5: b[2] = v & 0x1F; break; case 6: b[3] = v & 0x1F; break; case 7: mirr = v & 1; break;
        }
    }
    long prg(uint16_t a) override {
        long bk;
        if (mmc4) { bk = a < 0xC000 ? pr : P / 16384 - 1; return (bk * 16384 + (a & 0x3FFF)) & (P - 1); }
        int n = P / 8192, s = (a >> 13) & 3;
        bk = s == 0 ? pr : n - 4 + s;
        return (bk * 8192 + (a & 0x1FFF)) & (P - 1);
    }
    long chr(uint16_t a) override {
        int bk = a < 0x1000 ? (l0 ? b[1] : b[0]) : (l1 ? b[3] : b[2]);
        return (bk * 4096L + (a & 0xFFF)) & (C - 1);
    }
    int a10(uint16_t a) override { return mirr ? (a >> 11) & 1 : (a >> 10) & 1; }
    void fetch(uint16_t a) override {
        uint16_t m0 = mmc4 ? (a & 0x3FF8) : (a & 0x3FFF);
        if (m0 == 0x0FD8) l0 = 0; else if (m0 == 0x0FE8) l0 = 1;
        if ((a & 0x3FF8) == 0x1FD8) l1 = 0; else if ((a & 0x3FF8) == 0x1FE8) l1 = 1;
    }
    std::vector<uint16_t> regs() override { return {0xA000, 0xB000, 0xC000, 0xD000, 0xE000, 0xF000, 0xAFFF, 0xFFFF}; }
};

static void expect(bool ok, const char* what, long got, long want) {
    checks++;
    if (!ok) { if (fails < 12) printf("  FAIL %s %s: got %lx want %lx\n", ctx.c_str(), what, got, want); fails++; }
}

static void check_all(Model& m) {
    for (uint32_t a = 0x8000; a < 0x10000; a += 0x0FFF) {  // two probes per 8 KB window, edges too
        T->prg_ain = a; T->prg_read = 1; T->prg_write = 0; T->eval();
        long got = T->prg_aout;
        expect((got >> 21) == 0 && (got & (m.P - 1)) == m.prg(a), "PRG", got & 0x3FFFFF, m.prg(a));
    }
    for (uint32_t a = 0x0000; a < 0x2000; a += 0x01FF) {
        T->chr_ain = a; T->chr_read = 0; T->eval();
        long got = T->chr_aout, want = m.chr(a);
        if (want < 0) expect((got >> 13) == 0x1FF && (got & 0x1FFF) == (-1 - want), "CHR-RAM", got, -1 - want);
        else expect((got >> 20) == 2 && (got & (m.C - 1)) == want, "CHR", got & 0x3FFFFF, want);
    }
    for (uint32_t a = 0x2000; a < 0x3000; a += 0x0155) {
        T->chr_ain = a; T->eval();
        expect(T->vram_ce == 1, "NT ce", T->vram_ce, 1);
        expect(T->vram_a10 == m.a10(a), "NT a10", T->vram_a10, m.a10(a));
    }
}

static uint64_t flags_for(int mapper, int P, int C, bool chr_ram, bool vert) {
    auto code = [](int kb, int base) { int c = 0; while ((base << c) < kb && c < 7) c++; return c; };
    uint64_t f = mapper & 0xFF;
    f |= (uint64_t)code(P / 1024, 16) << 8;
    f |= (uint64_t)(chr_ram ? 0 : code(C / 1024, 8)) << 11;
    f |= (uint64_t)(vert ? 1 : 0) << 14;
    f |= (uint64_t)(chr_ram ? 1 : 0) << 15;
    return f;
}

static void run(int mapper, Model& m, int P, int C, bool chr_ram, bool vert, int nrand, std::function<void(Model&)> directed = nullptr) {
    m.P = P; m.C = C; m.chr_ram = chr_ram; m.vert = vert;
    char b[96]; snprintf(b, sizeof b, "mapper %d PRG %dK CHR %dK%s %s", mapper, P / 1024, C / 1024, chr_ram ? " RAM" : "", vert ? "V" : "H");
    ctx = b; int f0 = fails, c0 = checks;
    T->enable = 0; T->flags = flags_for(mapper, P, C, chr_ram, vert); idle(4);
    T->enable = 1; idle(4);
    if (mapper == 1) { wr(0x8000, 0x80); m.write(0x8000, 0x80); }
    auto regs = m.regs();
    // start from a known state: every register written once (power-on values are unspecified on real boards)
    if (mapper == 4 || mapper == 118 || mapper == 119 || mapper == 206)
        { for (int r = 0; r < 8; r++) { wr(0x8000, r); m.write(0x8000, r); wr(0x8001, r * 2); m.write(0x8001, r * 2); }
          wr(0xA000, 0); m.write(0xA000, 0); }
    else if (mapper == 1) { for (uint16_t a : {0x8000, 0xA000, 0xC000, 0xE000}) for (int k = 0; k < 5; k++) { uint8_t v = (a == 0x8000 && k >= 2) ? 1 : 0; wr(a, v); m.write(a, v); } }
    else for (uint16_t a : regs) { wr(a, 0); m.write(a, 0); }
    if (mapper == 9 || mapper == 10) for (uint16_t t : {0x0FD8, 0x1FD8}) { chr_fetch(t); m.fetch(t); }
    if (directed) directed(m);
    for (int i = 0; i < nrand; i++) {
        uint16_t a = regs[rand() % regs.size()]; uint8_t v = rand() & 0xFF;
        if (mapper == 1 && (rand() % 16) == 0) v |= 0x80; else if (mapper == 1) v &= 0x7F;
        // MMC2/MMC4 latches: fetch a trigger tile now and then
        if (mapper == 9 || mapper == 10) {
            static const uint16_t tr[] = {0x0FD8, 0x0FE8, 0x1FD8, 0x1FEF, 0x0FDB, 0x0FEC, 0x1FE8, 0x1FDD, 0x0123};
            uint16_t t = tr[rand() % 9]; chr_fetch(t); m.fetch(t);
        }
        wr(a, v); m.write(a, v);
        if (mapper == 1 && (i % 5) != 4) continue;  // MMC1: check after whole register loads (and partial ones too sometimes)
        check_all(m);
    }
    printf("%-34s %s (%d checks)\n", b, fails == f0 ? "PASS" : "FAIL", checks - c0);
}

static void mmc3_irq(Model& mm) {
    MMC3m& m = (MMC3m&)mm;
    auto rise = [&]() {  // A12 low for 8 CPU cycles, then a high fetch
        T->chr_read = 1; for (int i = 0; i < 8; i++) { T->chr_ain = 0x0000; cpu_cycle(); }
        T->chr_ain = 0x1000; cpu_cycle(); cpu_cycle(); T->chr_read = 0; m.a12_rise();
    };
    wr(0xC000, 5); m.write(0xC000, 5); wr(0xC001, 0); m.write(0xC001, 0); wr(0xE001, 0); m.write(0xE001, 0);
    for (int i = 1; i <= 7; i++) {
        rise();
        char w[32]; snprintf(w, sizeof w, "IRQ after rise %d", i);
        expect((bool)T->irq == (bool)m.irq, w, T->irq, m.irq);
    }
    wr(0xE000, 0); m.write(0xE000, 0);
    expect(!T->irq, "IRQ acknowledged", T->irq, 0);
    wr(0xC000, 0); m.write(0xC000, 0); wr(0xC001, 0); m.write(0xC001, 0); wr(0xE001, 0); m.write(0xE001, 0);
    rise(); rise();
    expect((bool)T->irq == (bool)m.irq, "IRQ latch 0", T->irq, m.irq);
    wr(0xE000, 0); m.write(0xE000, 0);
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    T = new Vtop; srand(argc > 1 ? atoi(argv[1]) : 1);
    T->clk = 0; T->ce = 0; T->cpu_ce = 0; T->prg_read = 1; T->prg_write = 0; T->chr_read = 0; T->enable = 0;
    const int N = 400;
#if defined(T_Mapper28)
    { NROM m; run(0, m, 16384, 8192, false, true, 20); }
    { NROM m; run(0, m, 32768, 8192, false, false, 20); }
    { UxROM m; run(2, m, 131072, 8192, true, true, N); }
    { UxROM m; run(2, m, 262144, 8192, true, false, N); }
    { CNROM m; run(3, m, 32768, 32768, false, true, N); }
    { CNROM m; run(3, m, 16384, 16384, false, false, N); }
    { AxROM m; run(7, m, 262144, 8192, true, true, N); }
    { AxROM m; run(7, m, 131072, 8192, true, true, N); }
    { M94 m; run(94, m, 131072, 8192, true, true, N); }
    { M180 m; run(180, m, 131072, 8192, true, false, N); }
#elif defined(T_Mapper66)
    { GxROM m; run(66, m, 131072, 32768, false, true, N); }
    { GxROM m; run(66, m, 65536, 16384, false, false, N); }
#elif defined(T_MMC1)
    { MMC1m m; run(1, m, 131072, 131072, false, true, N); }
    { MMC1m m; run(1, m, 262144, 8192, true, false, N); }
    { MMC1m m; run(1, m, 524288, 8192, true, false, N); }
    { MMC1m m; run(1, m, 32768, 8192, false, true, N); }
#elif defined(T_MMC3)
    { MMC3m m; run(4, m, 262144, 262144, false, true, N, mmc3_irq); }
    { MMC3m m; run(4, m, 524288, 131072, false, false, N); }
    { MMC3m m; run(4, m, 131072, 8192, true, true, N); }
    { MMC3m m; m.kind = 118; run(118, m, 131072, 131072, false, true, N); }
    { MMC3m m; m.kind = 119; run(119, m, 131072, 65536, false, true, N); }
    { MMC3m m; m.kind = 206; run(206, m, 131072, 65536, false, true, N); }
    { MMC3m m; m.kind = 206; run(206, m, 65536, 32768, false, false, N); }
#elif defined(T_MMC2)
    { MMC2m m; run(9, m, 131072, 131072, false, true, N); }
#elif defined(T_MMC4)
    { MMC2m m; m.mmc4 = true; run(10, m, 262144, 131072, false, true, N); }
    { MMC2m m; m.mmc4 = true; run(10, m, 131072, 65536, false, false, N); }
#endif
    printf("%d failure(s) in %d checks\n", fails, checks);
    delete T;
    return fails ? 1 : 0;
}
