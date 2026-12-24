#!/usr/bin/env python3
"""Synthetic ROMs for the fingerprint test (no game data): random-looking PRG from a fixed seed.
Writes OUT/*.nes and OUT/expect.txt (name flags fp128 legacy_ok is_bm is_mt trail)."""
import sys, os, random, zlib
out = sys.argv[1]; os.makedirs(out, exist_ok=True)

def hdr(prg_kb, chr_kb, mapper, battery=False):
    f6 = ((mapper & 15) << 4) | (2 if battery else 0)
    return b"NES\x1a" + bytes([prg_kb // 16, chr_kb // 8, f6, mapper & 0xF0]) + bytes(8)

def fp128(prg):
    h = 0
    for b in prg[:0x20000]:
        h = (((h << 5) | (h >> 27)) & 0xFFFFFFFF) ^ b
    return h

def force(prg, target):
    """make fp128 of a 128 KB PRG equal target: bytes at end-0, -8, -16, -24 set bits 0-7, 8-15, 16-23, 24-31"""
    prg = bytearray(prg)
    for k in (0, 8, 16, 24):
        prg[0x20000 - 1 - k] = 0
    h = fp128(prg); d = h ^ target
    for i, k in enumerate((0, 8, 16, 24)):
        prg[0x20000 - 1 - k] = (d >> (8 * i)) & 0xFF
    assert fp128(prg) == target
    return bytes(prg)

def rnd(n, seed):
    r = random.Random(seed); return bytes(r.getrandbits(8) for _ in range(n))

roms = {}
base = rnd(0x40000, 1)
roms["big_a"] = (hdr(256, 0, 2), base, 2)
roms["big_b"] = (hdr(256, 0, 2), base[:0x20000] + rnd(0x20000, 2), 2)      # same first 128 KB
t = bytearray(base); t[0x1000] ^= 0x5A; t[0x1020] ^= 0x5A                     # equal change 32 bytes apart
roms["twin32"] = (hdr(256, 0, 2), bytes(t), 2)
roms["small"] = (hdr(128, 0, 2), base[:0x20000], 2)
roms["small_b"] = (hdr(128, 0, 2), base[:0x1FFFF] + bytes([base[0x1FFFF] ^ 1]), 2)
fbm = force(rnd(0x20000, 3), 0x0900E316)
fmt = force(rnd(0x20000, 4), 0xD3125CBF)
roms["forge_bm"] = (hdr(128, 128, 1), fbm, 1)                 # BM's PRG fingerprint, MMC1, CHR ROM, no battery
roms["forge_mt"] = (hdr(128, 0, 1, True), fmt, 1 | (1 << 15))  # Metroid's, MMC1, CHR RAM
roms["forge_bm_big"] = (hdr(256, 128, 1), fbm + rnd(0x20000, 5), 1)  # BM's first 128 KB, more PRG: not BM
roms["chr_a"] = (hdr(32, 8, 0), base[:0x8000], 0)                  # same PRG, CHR ROM differs
roms["chr_b"] = (hdr(32, 8, 0), base[:0x8000], 0)

with open(os.path.join(out, "expect.txt"), "w") as e:
    for name, (h, prg, flags) in roms.items():
        chr_ = rnd(h[5] * 8192, 9 if name != "chr_b" else 10)
        open(os.path.join(out, name + ".nes"), "wb").write(h + prg + chr_)
        crc = zlib.crc32(prg + chr_) & 0xFFFFFFFF
        trail = (0x505732 << 40) | ((len(prg) >> 14) << 32) | crc
        isbm = int(fp128(prg) == 0x0900E316 and len(prg) == 0x20000 and (flags & 0xFF) == 1 and not flags >> 15 & 1)
        ismt = int(fp128(prg) == 0xD3125CBF and len(prg) == 0x20000 and (flags & 0xFF) == 1 and flags >> 15 & 1)
        e.write(f"{name} {flags:x} {fp128(prg):08x} {int(len(prg) <= 0x20000)} {isbm} {ismt} {trail:016x}\n")
print("wrote", len(roms), "ROMs to", out)
