#!/usr/bin/env python3
"""Checks a PWIDE ROOMS run (make_rooms.sh) against references that don't come from the package tools:
  game:   the ROM's own build (build_rooms.py) wrote the expected tile map of each area. The nametables and attribute
          tables the game itself wrote (from the trace) must show exactly that map wherever the screen is, on every
          frame it renders: tiles, palettes, the seam between rooms and the column streaming, in both areas.
  camera: the room number and pixel the game keeps in RAM ($0311/$0312) are the scroll it gives the PPU, every frame.
  bench:  the frozen beta 2 wide-view bench, replaying that trace with the package: the view follows the game's
          camera on every shown frame and keeps to the area; the tile map holds area 0 (run cut before the door) and
          area 1 (whole run) exactly, with the banner, the fill above and below, and the empty columns beside;
          without the package nothing changes.
usage: check_rooms.py OUT            (the make_rooms.sh output folder)
       check_rooms.py --door trace.txt   prints the frame where the game entered area 1"""
import json, os, re, struct, sys

FIRST_MAX = int(os.environ.get("FIRST_MAX", "30"))
BASE = 2          # trace-to-bench frame offset of a replay that adds no frames (check_demo.py, check_run.py)
AREA, ROOM, FINE = 0x310, 0x311, 0x312


def read_trace(path):
    """per frame mark: area, camera (room*256+pixel), the PPU scroll in force, rendering on, and a copy of the
    nametables when the mark came"""
    ram = {}
    sx = ctrl = mask = wtog = 0
    nt = bytearray(2048)
    vaddr = 0
    frames = []
    bus = {"bank_writes": 0, "chr_writes": 0}
    for l in open(path):
        p = l.split()
        if len(p) != 5 or not p[0].isdigit():
            continue
        t, ln, a, d, a10 = map(int, p)
        if t == 4:
            frames.append(dict(area=ram.get(AREA, 0), cam=ram.get(ROOM, 0) * 256 + ram.get(FINE, 0),
                               scroll=sx + 256 * (ctrl & 1), on=bool(mask & 8), nt=bytes(nt)))
        elif t == 1:
            if a == 0x2005:
                if wtog == 0:
                    sx = d
                wtog ^= 1
            elif a == 0x2006:
                wtog ^= 1
            elif a == 0x2000:
                ctrl = d
            elif a == 0x2001:
                mask = d
            elif a < 0x800:
                ram[a] = d
            elif a >= 0x8000:
                bus["bank_writes"] += 1
        elif t == 2:
            a &= 0x3FFF
            if a < 0x2000:
                bus["chr_writes"] += 1
            elif a < 0x3F00:
                nt[(a10 << 10) | (a & 0x3FF)] = d
        # (the game reads $2002 before each PPUADDR pair and scroll pair, and always writes them in pairs)
    return frames, bus


def view_x(cam, wpx, w):
    """the package's view rule (docs/FACTS.md): a level narrower than the view is centred in it, a wider one
    follows the camera, centred on it and held inside the level"""
    return (wpx - w) // 2 if wpx <= w else max(0, min(wpx - w, cam + 128 - w // 2))


def door_frame(frames):
    for k, f in enumerate(frames):
        if f["area"] == 1:
            return k
    return len(frames)


def main(out):
    fails = []
    def check(ok, what):
        print(("  PASS " if ok else "  FAIL ") + what)
        if not ok:
            fails.append(what)
    lay = json.load(open(os.path.join(out, "layout.json")))
    exp = [open(os.path.join(out, "expected_area%d.bin" % a), "rb").read() for a in (0, 1)]
    W = [a["width_tiles"] for a in lay["areas"]]
    e = lambda a, x, y: struct.unpack_from("<H", exp[a], 2 * (y * 256 + x))[0]
    frames, bus = read_trace(os.path.join(out, "ghdl", "trace.txt"))
    most = int(0.8 * lay.get("frames", len(frames)))     # frames that must render and show (load, door and start aside)
    log = open(os.path.join(out, "ghdl", "run.log")).read()
    print("traced %d frames; area 0 until frame %d; camera %d to %d" % (
        len(frames), door_frame(frames), min(f["cam"] for f in frames), max(f["cam"] for f in frames)))
    check("bus conflict" not in log and bus["bank_writes"] > 0,
          "UxROM: %d bank switches, none with a bus conflict" % bus["bank_writes"])
    check(bus["chr_writes"] == 8192, "the art goes into CHR RAM at power-on (%d of 8192 bytes)" % bus["chr_writes"])
    areas = sorted(set(f["area"] for f in frames))
    check(areas == [0, 1], "the run visits both areas (%s)" % areas)
    # camera = the scroll the game writes (the NMI writes the camera the previous frame reached)
    sbad = n = 0
    for k in range(2, len(frames)):
        if frames[k]["on"] and frames[k - 1]["on"] and frames[k]["area"] == frames[k - 1]["area"]:
            n += 1
            sbad += (frames[k - 1]["cam"] & 511) != frames[k]["scroll"]
    check(sbad == 0 and n > most, "the game's room + pixel camera is the scroll it gives the PPU ($2005, PPUCTRL bit 0) "
          "on every rendered frame (%d of %d differ)" % (sbad, n))
    # what the game itself has in the nametables, wherever the screen is
    tbad = pbad = n = 0
    seen = [set(), set()]
    for k in range(2, len(frames)):
        f, prev = frames[k], frames[k - 1]
        if not (f["on"] and prev["on"]) or f["area"] != prev["area"]:
            continue
        a, cam = f["area"], prev["cam"]
        n += 1
        for i in range(33):
            x = (cam >> 3) + i
            if x >= W[a]:
                break
            seen[a].add(x)
            col = x & 63
            base = (col >> 5) << 10
            for y in range(30):
                want = e(a, x, y)
                got_t = f["nt"][base + y * 32 + (col & 31)]
                ab = f["nt"][base + 0x3C0 + (y >> 2) * 8 + ((col & 31) >> 2)]
                got_p = ab >> (((y >> 1) & 1) * 4 + ((col >> 1) & 1) * 2) & 3
                tbad += got_t != (want & 0xFF)
                pbad += got_p != (want >> 8)
    check(tbad == 0 and pbad == 0 and n > most,
          "the screen the game draws matches the ROM build's map on %d frames: %d tiles and %d palettes wrong" % (n, tbad, pbad))
    check(len(seen[0]) == W[0] and len(seen[1]) >= W[1] // 2,
          "the screen passed over %d of %d columns of MEADOW (every room seam) and %d of %d of CAVERN" % (
              len(seen[0]), W[0], len(seen[1]), W[1]))
    # the bench
    def rows(name):
        r = []
        for l in open(os.path.join(out, "run", name + ".txt")):
            m = re.match(r"(\d+) show=(\d) solid=\d v=(-?\d+),(-?\d+) c=(-?\d+),(-?\d+).*pkg=(\d)", l)
            if m:
                r.append(tuple(int(x) for x in m.groups()))
        return r
    def view(name, w):
        r = rows(name)
        shown = [x for x in r if x[1]]
        # The bench replays the trace event by event, timed by each event's scan line. When a trace frame's events
        # take the replay longer than one frame (power-on, an area load, and some frames of dense writes), the
        # device runs an extra frame with nothing new: the bench then has more frames than the trace, and the view
        # shows the same camera twice. So the trace-to-bench frame offset starts at the first shown frame, may grow
        # by one at any frame (counted as a stall) or jump over a hidden stretch, and must never go back. A stall
        # is accepted only where the offset's growth adds up to the bench's extra frames (checked below).
        def ok(row, k):
            fr_, s_, vx, vy, cx, cy, pk = row
            if not 1 <= k < len(frames):
                return False
            cam, a = frames[k]["cam"], frames[k]["area"]
            return vx + cx == cam and cy == 60 and vy == -60 and vx == view_x(cam, W[a] * 8, w)
        def walk(o0):
            off, stalls, jumps, bad, cnt, prev = o0, 0, 0, 0, 0, None
            for row in r:
                if not row[1]:
                    continue
                cnt += 1
                f = row[0]
                if prev is not None and f != prev + 1:
                    hit = next((o for o in range(off, off + 60) if ok(row, f - o)), None)
                    if hit is None:
                        bad += 1
                    else:
                        jumps += hit != off
                        off = hit
                elif ok(row, f - off):
                    pass
                elif ok(row, f - off - 1):
                    off += 1
                    stalls += 1
                else:
                    bad += 1
                prev = f
            return (bad, stalls, o0, off, jumps, cnt)
        bad, stalls, off0, off, jumps, cnt = min(walk(o) for o in range(-3, 40))   # fewest wrong, then fewest stalls
        extra = len(r) - 1 - len(frames)          # the bench runs one idle frame after the trace ends
        best = ("%s to %s (%d stalls, %d jumps over hidden frames); bench %d frames, trace %d" % (
            off0, off, stalls, jumps, len(r), len(frames)), bad, cnt)
        # With no extra replay frames the view shows the camera the game reached BASE trace frames earlier (PWIDE DEMO
        # and the synthetic game: 2). Extra frames can come before the first shown frame (power-on) or after it.
        check(off is not None and off - BASE == extra,
              "%s: the view lags the game by %d frames plus the bench's extra replay frames, nothing else (offset %s to %s, "
              "%d extra frames)" % (name, BASE, off0, off, extra))
        # in the game's own frames: the bench frames minus the replay frames added at power-on (off0 - BASE)
        boot = (off0 - BASE) if off0 is not None else 0
        first = shown[0][0] - boot if shown else None
        hidden = [x[0] - boot for x in r if not x[1] and x[0] - boot > FIRST_MAX]
        dk = door_frame(frames)
        check(shown and first <= FIRST_MAX and all(dk - 5 <= h <= dk + 60 for h in hidden),
              "%s: wide view from game frame %s (bench frame %s; at most %d allowed); hidden after that only while the "
              "game changes area (%d frames, around game frame %d)" % (name, first, shown[0][0] if shown else "-", FIRST_MAX, len(hidden), dk))
        check(best[1] == 0 and best[2] > most, "%s: the view follows the game's room camera on every shown frame "
              "(%d of %d wrong; trace-to-bench offset %s) and stays inside the area" % (name, best[1], best[2], best[0]))
        return r
    def tmap(name, a):
        got = open(os.path.join(out, "run", name + ".tm"), "rb").read()
        g = lambda x, y: struct.unpack_from("<H", got, 2 * ((y & 255) * 256 + (x & 255)))[0]
        bad = sum(g(x, y) != e(a, x, y) for y in range(30) for x in range(W[a]))
        check(bad == 0, "%s: the tile map holds area %d, %d x 30, exactly (%d of %d cells wrong)" % (name, a, W[a], bad, W[a] * 30))
        msg = "PACKAGE LOADED"
        ban = 0
        for x0 in range(0, 256, 24):
            want = [(x0, 15)] + [(x0 + 2 + i, ord(c)) for i, c in enumerate(msg)] + [(x0 + 17, 15)]
            ban += sum(g(x, -4) != v for x, v in want if x < 256)
        check(ban == 0, "%s: the PACKAGE LOADED banner on row -4 across the width (%d cells wrong)" % (name, ban))
        banner_x = set()
        for x0 in range(0, 256, 24):
            banner_x |= {x0} | {x0 + 2 + i for i in range(len(msg))} | {x0 + 17}
        fill = sum(g(x, y) != 0 for x in range(256) for y in range(-40, 0) if not (y == -4 and x in banner_x))
        fill += sum(g(x, y) != 0x204 for x in range(256) for y in range(30, 70))
        fill += sum(g(x, y) != 0 for x in range(W[a], 256) for y in range(30))
        check(fill == 0, "%s: the fill above, below and beside the area (%d cells wrong)" % (name, fill))
    view("dock", 640)
    tmap("dock", 1)
    view("hh", 400)
    tmap("hh", 1)
    tmap("a0", 0)
    r = rows("nopkg")
    check(len(r) > most and not any(x[1] for x in r) and not any(x[6] for x in r),
          "no package: the NES picture alone on all %d frames (no wide view, no package mode)" % len(r))
    print("== rooms: %d failures ==" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    if sys.argv[1] == "--door":
        print(door_frame(read_trace(sys.argv[2])[0]))
        sys.exit(0)
    sys.exit(main(sys.argv[1]))
