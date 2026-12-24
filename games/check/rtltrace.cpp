// rtltrace rom pkg fwhex script frames trace model.log model.tm : plays a flow script (pad, auto, poke, hold, free;
// other commands are refused) on the core model, and writes
//   trace      the NES's bus events in the tb6 trace format (types 1-6), so the RTL bench plays exactly this game run;
//   model.log  the model's view at each frame start, in tb6's log format (show, solid, v, c);
//   model.tm   the model's wide-view tile map at the end.
// tests/games/check_rtl.py compares these with tb6 running the same trace and package on the real wv_feed and firmware.
// The trace holds bytes the game wrote while it ran, so it stays private like the ROM (outside the repository).
#include "cosim.h"
#include <fstream>
#include <sstream>
#include <map>
struct T : Core {
  FILE *tf = nullptr, *lf = nullptr; long nev = 0; int fetched_mir = -1;
  void ev(int type, int ln, unsigned addr, unsigned data, unsigned a10) {
    u8 r[8] = {(u8)type, (u8)(ln & 0xFF), (u8)(ln >> 8), (u8)(addr & 0xFF), (u8)(addr >> 8), (u8)data, (u8)a10, 0};
    fwrite(r, 1, 8, tf); nev++;
  }
  // CIRAM A10 for a PPU address under the cartridge's mirroring (0, 1 one screen; 2 vertical; 3 horizontal)
  unsigned a10of(unsigned a) { int m = n.mirroring(), t = a >> 10 & 3; return m == 0 ? 0 : m == 1 ? 1 : m == 2 ? (t & 1) : (t >> 1); }
  // a PPU address that the cartridge maps to this CIRAM cell (the feed learns the mirroring from address and A10)
  unsigned logical(u16 ci) { int m = n.mirroring(); unsigned a10 = ci >> 10 & 1, b = 0x2000 | (ci & 0x3FF);
    return m == 2 ? b | a10 << 10 : m == 3 ? b | a10 << 11 : b; }
  void ram_w(u16 a, u8 d) override { Core::ram_w(a, d); ev(1, n.line, a & 0x7FF, d, 0); }
  void ppu_w(int r, u8 d) override { Core::ppu_w(r, d); if (r == 0 || r == 1 || r == 5) ev(1, n.line, 0x2000 | r, d, 0); }
  void nt_w(u16 ci, u8 d) override { ev(2, n.line, logical(ci), d, ci >> 10 & 1); }
  // background palette entries go on the PPU's palette tap, as ppu.sv sends them ($3F10/14/18/1C fold onto 0/4/8/C)
  void pal_w(u8 i, u8 d) override { Core::pal_w(i, d); unsigned f = (i & 3) == 0 ? (i & 15) : (i & 31); if (!(f & 16)) ev(6, n.line, f, d, 0); }
  // CHR RAM writes: the PPU writes with CIRAM not enabled
  void chr_w(u16 a, u8 d) override { Core::chr_w(a, d); ev(5, n.line, a & 0x1FFF, d, 0); }
  void line(int l) override {
    if (l == 0 && (n.mask & 0x18)) {           // a nametable fetch per frame, as the PPU's own fetches tell the feed
      int m = n.mirroring(); unsigned a = (m == 2 || m == 3) ? 0x2400 : 0x2000; ev(3, 0, a, 0, a10of(a));
    }
    if (l == 241) ev(4, 241, 0, 0, 0);
    Core::line(l);
    if (l == 160 && getenv("TMEVERY") && (n.frame + (getenv("TMOFF") ? atol(getenv("TMOFF")) : 0)) % atol(getenv("TMEVERY")) == 0) {   // TMEVERY=N TMDUMP=prefix [TMOFF=k]
      char p[512]; snprintf(p, sizeof p, "%s_%06ld.tm", getenv("TMDUMP"), n.frame); FILE* o = fopen(p, "wb"); fwrite(tmap, sizeof tmap, 1, o); fclose(o); }
    if (l == 160 && lf) fprintf(lf, "%ld show=%d solid=%d v=%d,%d c=%d,%d\n", n.frame, F.show, F.solid, F.vx, F.vy, F.cx, F.cy);
  }
  void poke(int a, int d) { n.ram[a] = d; ram_w(a, d); }
};
static T K;
int main(int c, char** v) {
  if (c < 9) { fprintf(stderr, "rtltrace rom pkg fwhex script frames trace model.log model.tm\n"); return 2; }
  K.tf = fopen(v[6], "wb"); K.lf = fopen(v[7], "w"); K.render = false;
  K.load(v[1], v[2], v[3], !getenv("HH"));
  std::multimap<long, std::string> evs; std::ifstream f(v[4]); std::string ln;
  if (!f) { fprintf(stderr, "rtltrace: can't read the flow %s\n", v[4]); return 2; }
  while (std::getline(f, ln)) { long t; int o; if (sscanf(ln.c_str(), "%ld %n", &t, &o) == 1) evs.insert({t, ln.substr(o)}); }
  long F = atol(v[5]); std::map<int, int> hold; int aut = 0;
  while (K.n.frame < F) {
    long t = K.n.frame; auto r = evs.equal_range(t);
    for (auto i = r.first; i != r.second; ++i) {
      std::istringstream s(i->second); std::string cmd, a, b; s >> cmd >> a >> b;
      int x = strtol(a.c_str(), 0, 16), y = strtol(b.c_str(), 0, 16);
      if (cmd == "pad") { aut = 0; K.n.joy[0] = x; } else if (cmd == "auto") aut = x; else if (cmd == "poke") K.poke(x, y);
      else if (cmd == "hold") hold[x] = y; else if (cmd == "free") hold.erase(x);
      else if (cmd == "shot" || cmd == "skipy") {}
      else { fprintf(stderr, "rtltrace: '%s' can't be played on the RTL bench (frame %ld)\n", cmd.c_str(), t); return 3; }
    }
    if (aut) K.n.joy[0] = 0x01 | ((t / 20) & 1 ? 0x40 : 0) | ((t / 8 & 1) ? 0x80 : 0);
    for (auto& h : hold) K.poke(h.first, h.second);
    K.frame();
  }
  fclose(K.tf); fclose(K.lf);
  FILE* o = fopen(v[8], "wb"); fwrite(K.tmap, sizeof K.tmap, 1, o); fclose(o);
  printf("frames %ld events %ld hold %.1f ms commits %ld missed %ld fault %d\n", K.n.frame, K.nev, K.holdms, K.commits, K.misscommit, (int)K.F.fault);
  return 0;
}
