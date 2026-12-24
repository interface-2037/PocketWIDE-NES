#!/usr/bin/env python3
"""check_wake.py OUT [MODE]: run_wake_sweep.sh's summary. MODE cand (default): every load wide, its package running,
0 CHR bytes and 0 captured bytes wrong. MODE old: prints how many loads leave wrong bytes (the bug before the fix)."""
import re, sys
o, mode = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else "cand")
rows = [l for l in open(o + "/summary.txt") if re.match(r"w(3|64)k_\d+", l)]
bad = []
for l in rows:
    g = lambda k: int(re.search(k + r"=(-?\d+)", l).group(1))
    if g("first_wide") < 0 or g("fw_pkg_status") != 7 or g("chr_wrong") != 0 or g("cap_wrong") != 0:
        bad.append("%s chr_wrong=%d cap_wrong=%d first_wide=%d" % (l.split()[0], g("chr_wrong"), g("cap_wrong"), g("first_wide")))
print("== wake sweep (%s): %d loads, %d with wrong bytes or not wide ==" % (mode, len(rows), len(bad)))
for b in bad:
    print("  " + b)
if mode == "old":
    sys.exit(0)
print("== wake: %d failures ==" % (len(bad) + (len(rows) != 125)))
sys.exit(1 if bad or len(rows) != 125 else 0)
