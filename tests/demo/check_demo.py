#!/usr/bin/env python3
"""Checks the demo's wide-view runs (the frozen beta 2 wide-view bench, tests/bench/tb5.cpp, replaying the trace
that the demo itself wrote while running on the core's 6502).
  camera: the game's camera (RAM $30/$31, which the core captures) must match the scroll the game itself gives the
          PPU each frame ($2005 and PPUCTRL bit 0, from the trace, modulo the 512-pixel nametable pair), and equal the
          view's camera on every shown frame (one fixed trace-to-log frame offset), and the view must follow the
          package's rule (centred, clamped to the 1024-pixel world, 60 lines of banner above).
  tile map: the 128x30 world, the banner on world row -5, sky above and ground below.
  no package: the view never shows and package mode never starts.
usage: check_demo.py trace.txt expected_tmap.bin dock.txt dock.tm hh.txt hh.tm nopkg.txt"""
import re, struct, sys

trace, expf, dlog, dtm, hlog, htm, nlog = sys.argv[1:8]
import os
FIRST_MAX = int(os.environ.get("FIRST_MAX", "30"))   # frames from the ROM to the first wide frame
# the scroll the game set, frame by frame
scroll, cams, sx, ctrl, wtog, frame = [], [], 0, 0, 0, 0
cam_ram = {}
for l in open(trace):
    p = l.split()
    if len(p) != 5: continue
    t, ln, a, d, a10 = map(int, p)
    if t == 4:
        scroll.append(sx + 256 * (ctrl & 1)); frame += 1
        cams.append(cam_ram.get(0x30, 0) | cam_ram.get(0x31, 0) << 8)
    elif t == 1:
        if a == 0x2005:
            if wtog == 0: sx = d
            wtog ^= 1
        elif a == 0x2002 - 0: pass
        elif a == 0x2000: ctrl = d
        elif a in (0x30, 0x31): cam_ram[a] = d
    # a read of $2002 resets the toggle; the demo reads it in its NMI before the scroll writes (not in the
    # write trace), and always writes the scroll in pairs, so the toggle stays in step.
fails = 0
def check(ok, what):
    global fails
    print(("  PASS " if ok else "  FAIL ") + what); fails += not ok

def rows(log):
    out = []
    for l in open(log):
        m = re.match(r"(\d+) show=(\d) solid=\d v=(-?\d+),(-?\d+) c=(-?\d+),(-?\d+).*pkg=(\d)", l)
        if m: out.append(tuple(int(x) for x in m.groups()))
    return out

def camera(log, w, name):
    r = rows(log); shown = [x for x in r if x[1]]
    best = None
    for off in range(-3, 6):
        bad = n = 0
        for f, s, vx, vy, cx, cy, pk in shown:
            k = f - off
            if not 0 <= k < len(scroll): continue
            n += 1; cam = cams[k]
            if vx + cx != cam or cy != 60 or vy != -60: bad += 1
            elif vx != max(0, min(1024 - w, cam + 128 - w // 2)): bad += 1
        if best is None or bad < best[1]: best = (off, bad, n)
    moved = len(set(x[2] for x in shown))
    check(shown and shown[0][0] <= FIRST_MAX and len(shown) >= len(r) - FIRST_MAX, f"{name}: the wide view shows on {len(shown)} of {len(r)} frames (from frame {shown[0][0] if shown else '-'}; at most {FIRST_MAX} allowed)")
    check(best[1] == 0, f"{name}: the view follows the game's own scroll on every shown frame ({best[1]} of {best[2]} wrong, offset {best[0]})")
    check(moved > 100, f"{name}: the view moved through {moved} positions, {min(x[2] for x in shown)} to {max(x[2] for x in shown)} pixels")
    return shown

exp = open(expf, "rb").read()
def tmap(tm, name):
    got = open(tm, "rb").read()
    g = lambda x, y: struct.unpack_from("<H", got, 2 * ((y & 255) * 256 + (x & 255)))[0]
    e = lambda x, y: struct.unpack_from("<H", exp, 2 * (y * 256 + x))[0]
    world_bad = sum(g(x, y) != e(x, y) for y in range(30) for x in range(128))
    check(world_bad == 0, f"{name}: tile map holds the 128x30 world ({world_bad} of 3840 cells wrong)")
    msg = "PACKAGE LOADED"
    ban_bad = 0
    for x0 in range(0, 256, 20):
        want = [(x0, 0x312)] + [(x0 + 2 + i, 0x300 | ord(c)) for i, c in enumerate(msg)] + [(x0 + 17, 0x312)]
        ban_bad += sum(g(x, -5) != v for x, v in want if x < 256)   # a repeat that runs past the right edge is cut there
    check(ban_bad == 0, f"{name}: the PACKAGE LOADED banner is on world row -5 across the width ({ban_bad} cells wrong)")
    sky = sum(g(x, y) != 0x000 for x in range(256) for y in range(-40, -6)) 
    dirt = sum(g(x, y) != 0x209 for x in range(256) for y in range(30, 70))
    check(sky == 0 and dirt == 0, f"{name}: sky above the world and ground below it ({sky + dirt} cells wrong)")

print("traced %d frames: camera %d to %d" % (len(scroll), min(cams), max(cams)))
# the camera the view follows (RAM $30/$31, what the core captures) is the scroll the game gives the PPU, frame by frame
# (the vblank mark comes before the NMI that writes the scroll, so a frame's scroll is the camera the game had
# reached when the previous frame's mark came)
sbad = sum((cams[k - 1] & 511) != scroll[k] for k in range(2, len(scroll)))
check(sbad == 0, f"the game's camera is the scroll it writes to the PPU ($2005, PPUCTRL bit 0) on every frame ({sbad} of {len(scroll) - 2} differ)")
camera(dlog, 640, "docked")
tmap(dtm, "docked")
camera(hlog, 400, "handheld")
tmap(htm, "handheld")
r = rows(nlog)
check(len(r) > 400 and not any(x[1] for x in r) and not any(x[6] for x in r),
      f"no package: the NES picture alone on all {len(r)} frames (no wide view, no package mode)")
print(f"== demo: {fails} failures ==")
sys.exit(1 if fails else 0)
