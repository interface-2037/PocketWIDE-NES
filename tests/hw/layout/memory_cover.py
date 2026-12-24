#!/usr/bin/env python3
"""Does the save layout each header gets keep every byte of memory the core runs for that board?
Inputs: the layout choice per header (run.sh's output: beta2 and beta3 columns) and the save engine's own ranges
(tb_ssmap.vhd in GHDL: short layout = CHR 0x200000-0x201FFF and cart RAM 0x3C0000-0x3C1FFF, lite = cart RAM
0x3C0000-0x3C7FFF, full = all CHR 0x200000-0x2FFFFF and cart RAM 0x3C0000-0x3FFFFF).
Memory the core runs, from its RTL: CHR RAM = 64 << NES 2.0 shift, else 8 KB (gameloader.sv chr_ram_size, masked by
chr_mask in cart.sv); cart RAM = 16 KB for MMC1 NES 2.0 PRG RAM 7 + NVRAM 7 (SOROM), 32 KB for NVRAM 9 (SXROM), else
8 KB (MMC1.sv prg_ram_a14_13; MMC3.sv and generic.sv one 8 KB window); CHR NVRAM: not run by the core at all
(has_chr_ram looks only at the CHR RAM shift). usage: memory_cover.py run_output.txt cases.txt"""
import re, sys
KB = 1024
LAYOUT = {"short": (8 * KB, 8 * KB), "lite": (0, 32 * KB), "full": (1024 * KB, 256 * KB)}
def board(h):
    nes20 = (h[7] & 0x0C) == 0x08
    mapper = (h[6] >> 4) | (h[7] & 0xF0)
    chrram = (h[11] & 15) if nes20 else 0
    chrnv = (h[11] >> 4) if nes20 else 0
    has_chr_ram = (chrram != 0) if nes20 else h[5] == 0
    chr_ram = (64 << chrram if nes20 else 8 * KB) if has_chr_ram else 0
    prgram, nv = (h[10] & 15, h[10] >> 4) if nes20 else (0, 0)
    cart = 16 * KB if (mapper == 1 and prgram == 7 and nv == 7) else 32 * KB if (mapper == 1 and nv == 9) else 8 * KB
    return chr_ram, cart, chrnv
res = {}
for l in open(sys.argv[1]):
    m = re.match(r"\s+(PASS|FAIL) (\S+): lite/short (\d) (\d)(?: \(beta 2: lite/short (\d) (\d)\))?", l)
    if m:
        new = (int(m.group(3)), int(m.group(4)))
        old = (int(m.group(5)), int(m.group(6))) if m.group(5) else new
        res[m.group(2)] = (old, new)
name = lambda ls: "lite" if ls[0] else "short" if ls[1] else "full"
bad = 0
print("%-24s %-22s %-8s %-8s %s" % ("header", "core runs", "beta2", "beta3", "verdict"))
for l in open(sys.argv[2]):
    if l.startswith("#") or "|" not in l: continue
    left = l.split("|")[0].split()
    nm, h = left[0], bytes.fromhex("".join(left[1:]))
    chr_ram, cart, chrnv = board(h)
    o, n = res[nm]
    def ok(lay):
        kc, kr = LAYOUT[name(lay)]
        return (chr_ram <= kc or name(lay) == "full") and (cart <= kr or name(lay) == "full")
    runs = "CHR RAM %dK, cart %dK%s" % (chr_ram // KB, cart // KB, ", CHR NVRAM*" if chrnv else "")
    v_old, v_new = ok(o), ok(n)
    verdict = ("kept" if v_new else "LOSS") + ("" if v_old else " (beta2: LOSS)")
    if chrnv: verdict += "; CHR NVRAM itself unsupported by the core"
    bad += not v_new
    print("%-24s %-22s %-8s %-8s %s" % (nm, runs, name(o), name(n), verdict))
print("== memory cover: %d header(s) that would lose memory on beta3 ==" % bad)
sys.exit(1 if bad else 0)
