#!/usr/bin/env python3
"""Compares rom_fp's output with Python's, then the findings: what the beta 2 fingerprint shared and the trailer doesn't."""
import sys, subprocess, re
exp = {l.split()[0]: l.split() for l in open(sys.argv[1])}
got = {l.split()[0]: l.split() for l in open(sys.argv[2]) if l.strip()}
fails = 0
def check(ok, what):
    global fails
    print(("  PASS " if ok else "  FAIL ") + what); fails += not ok
for n, e in exp.items():
    g = got.get(n)
    check(g is not None and [x.lower() for x in g] == [x.lower() for x in e], f"{n}: RTL matches the model ({' '.join(g[2:]) if g else 'no output'})")
F = lambda n, i: got[n][i]
check(F("big_a", 2) == F("big_b", 2), "beta 2 fingerprint: two 256 KB ROMs with the same first 128 KB share it (the finding)")
check(F("big_a", 6) != F("big_b", 6), "3.0.1 trailer: those two differ")
check(F("big_a", 2) == F("twin32", 2), "beta 2 fingerprint: an equal change 32 bytes apart doesn't change it")
check(F("big_a", 6) != F("twin32", 6), "3.0.1 trailer: that change does")
check(F("big_a", 3) == "0" and F("small", 3) == "1", "a beta 2 file is trusted only for PRG of 128 KB or less")
check(F("small", 6) != F("small_b", 6) and F("small", 2) != F("small_b", 2), "128 KB ROMs one byte apart: both fingerprints differ")
check(F("small", 6)[6:8] == "08" and F("big_a", 6)[6:8] == "10", "the trailer carries the PRG size in 16 KB banks")
check(F("chr_a", 2) == F("chr_b", 2) and F("chr_a", 6) != F("chr_b", 6), "same PRG, other CHR ROM: beta 2 fingerprint shared, trailer differs")
check(F("forge_bm", 4) == "1" and F("forge_bm", 5) == "0", "Blaster Master's fingerprint and board: still found as Blaster Master")
check(F("forge_mt", 5) == "1" and F("forge_mt", 4) == "0", "Metroid's fingerprint and board: still found as Metroid")
check(F("forge_bm_big", 4) == "0", "Blaster Master's first 128 KB with more PRG after it: not Blaster Master")
# the detection logic is the beta 2 code, moved unchanged
R = sys.argv[3]
old = subprocess.run(["git", "-C", R, "show", "d5011b5:rtl/nes_top.sv"], capture_output=True, text=True).stdout
new = open(R + "/rtl/rom_fp.sv").read()
blk = lambda s: [l.strip() for l in s[s.index("reg [31:0] bm_h"):].splitlines()]
o = blk(old); o = o[:o.index("assign ss_noram = is_bm && ss_lite;")]
o = [l.replace("clk_ppu_21_47", "clk") for l in o if l and not l.startswith("//") and not l.startswith("reg is_")]
nb = [l for l in blk(new) if l and not l.startswith("//")]
check(all(l in nb for l in o), f"the Blaster Master/Metroid detection is beta 2's code line for line ({len(o)} lines, from d5011b5)")
print(f"== rom_fp: {fails} failures ==")
sys.exit(1 if fails else 0)
