#!/usr/bin/env python3
"""Checks a tb5 run of the synthetic game: the NES picture's place in the view (c) must equal the synthetic camera
minus the view (v) on every frame the wide view shows (one fixed trace-to-log frame offset, found here), and the
tile map must hold the expected map everywhere in the world. usage: check_run.py synthdir run.txt run.tm"""
import re, struct, sys, os

d, log, tm = sys.argv[1:4]
cams = [tuple(map(int, l.split())) for l in open(os.path.join(d, "camera.txt"))]
rows = []
for l in open(log):
    m = re.match(r"(\d+) show=(\d) solid=\d v=(-?\d+),(-?\d+) c=(-?\d+),(-?\d+).*pkg=(\d)", l)
    if m:
        rows.append(tuple(int(x) for x in m.groups()))
shown = [r for r in rows if r[1]]
best = None
for off in range(-3, 6):
    bad = 0
    for f, s, vx, vy, cx, cy, pk in shown:
        k = f - off
        if not 0 <= k < len(cams):
            continue
        x, y = cams[k]
        if ((x - vx) & 0x7FF) != (cx & 0x7FF) or ((y - vy) & 0x7FF) != (cy & 0x7FF):
            bad += 1
    if best is None or bad < best[1]:
        best = (off, bad)
exp = open(os.path.join(d, "expected_tmap.bin"), "rb").read()
got = open(tm, "rb").read()
cells = tile_bad = 0
for i in range(0, len(exp), 2):
    e = struct.unpack_from("<H", exp, i)[0]
    if e:
        cells += 1
        if struct.unpack_from("<H", got, i)[0] != e:
            tile_bad += 1
first = next((r[0] for r in rows if r[1]), None)
print("frames %d, shown %d (first at %s), package mode from frame %s" % (len(rows), len(shown), first,
      next((r[0] for r in rows if r[6]), None)))
print("camera: offset %d, %d of %d shown frames wrong" % (best[0], best[1], len(shown)))
print("tile map: %d of %d world cells wrong" % (tile_bad, cells))
sys.exit(0 if shown and best[1] == 0 and tile_bad == 0 else 1)
