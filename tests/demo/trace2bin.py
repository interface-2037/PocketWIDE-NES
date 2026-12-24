#!/usr/bin/env python3
"""tb_t65's text log (type line addr data a10 per line) to the 8-byte trace records the wide-view benches replay."""
import sys, struct
n = 0
with open(sys.argv[1]) as f, open(sys.argv[2], "wb") as o:
    for l in f:
        p = l.split()
        if len(p) != 5 or not p[0].isdigit(): continue
        t, ln, a, d, a10 = map(int, p)
        o.write(struct.pack("<BHHBBB", t, ln, a, d, a10, 0)); n += 1
print(n, "events")
