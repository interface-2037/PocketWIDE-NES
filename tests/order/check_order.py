#!/usr/bin/env python3
"""check_order.py OUT MODE [ROOMSDIR]: checks run_order.sh's summary. MODE cand: the candidate (package hold) must
pass every load; MODE beta2: prints what the frozen beta 2 does and the two known beta 2 failures as XFAIL lines
(rooms never goes wide in the real order; the same ROM without a package keeps the old one).
With ROOMSDIR (cand), step 1's tile map and every shown view position must equal the package-first reference
(make_rooms.sh's run/dock.tm and run/dock.txt, the frozen beta 2 bench with the package written before the ROM)."""
import os, re, sys

o, mode = sys.argv[1], sys.argv[2]
rows = {}
for l in open(os.path.join(o, "summary.txt")):
    m = re.match(r"(\d\d_\w+)\s+slot13_bytes=(\d+)\S*\s+first_pkg_on=(-?\d+)\s+first_wide=(-?\d+)\s+shown=(\d+)\s*/(\d+)\s+"
                 r"pkg_on_end=(\d) fw_pkg_status=(\d+) dma_words=(\d+) paused_ms=(\d+)(.*)", l)
    if m:
        g = m.groups()
        rows[g[0][:2]] = dict(name=g[0], wide=int(g[3]), shown=int(g[4]), on=int(g[6]), st=int(g[7]), ms=int(g[9]),
                              builtin_hold="HOLD_ON_BUILTIN_GAME" in g[10])
fails = 0


def check(ok, what, xfail=False):
    global fails
    if xfail:
        print("  %s %s" % ("XFAIL" if ok else "UNEXPECTED-PASS", what))
        return
    print("  %s %s" % ("PASS" if ok else "FAIL", what))
    fails += not ok


def wide(k):
    r = rows.get(k)
    return bool(r) and r["wide"] >= 0 and r["shown"] > 0 and r["st"] == 7


print("== order (%s): %d loads ==" % (mode, len(rows)))
for k in sorted(rows):
    r = rows[k]
    print("  %s wide_from=%d shown=%d package_status=%d paused=%d ms" % (r["name"], r["wide"], r["shown"], r["st"], r["ms"]))
if mode == "beta2":
    # rooms writes its area once at boot and again only at the door (about frame 450 of the trace): until then
    # beta 2 shows nothing, and in a 300-frame load (step 11) nothing at all
    late = lambda k: rows[k]["wide"] < 0 or rows[k]["wide"] > 300
    check(len(rows) == 12 and late("01") and late("11"),
          "beta 2, real order: PWIDE ROOMS loads its package but isn't wide until it writes its area again", True)
    check(len(rows) == 12 and rows["02"]["st"] == 7, "beta 2: the same ROM with no package keeps the old one", True)
    sys.exit(0)
check(len(rows) == 12, "all 12 loads ran")
if len(rows) == 12:
    check(wide("01"), "power-on: rooms goes wide with its package")
    check(rows["02"]["st"] != 7 and rows["02"]["on"] == 0 and rows["02"]["ms"] < 400,
          "same ROM, no package: the old package is refused and the game goes within the slot time")
    check(wide("03"), "Load Cartridge: rooms goes wide again")
    check(wide("04") and rows["04"]["ms"] == 0, "Start fresh: still wide, no new hold")
    check(wide("05"), "auto-resume: the state loads after the package, wide")
    check(wide("06"), "wake: the Pocket's own state load, wide")
    check(wide("07") and rows["07"]["ms"] < 3000, "64 KB package: wide, held %d ms (limit 5000)" % rows["07"]["ms"])
    check(rows["08"]["on"] == 0 and rows["08"]["ms"] < 400, "another ROM, no package: nothing loads, the game goes at once")
    check(wide("09"), "another ROM with its package: wide")
    check(rows["10"]["ms"] == 0 and not rows["10"]["builtin_hold"] and rows["10"]["on"] == 0,
          "built-in game (Blaster Master id): never held, no package")
    check(wide("11"), "rooms after another game: wide")
    check(rows["12"]["on"] == 0 and 4900 <= rows["12"]["ms"] <= 5100, "no 008F: the hold ends by its 5 s limit (%d ms)" % rows["12"]["ms"])
    check(not any(r["builtin_hold"] for r in rows.values()), "no hold ever reaches a built-in game")
if len(sys.argv) > 3 and os.path.exists(os.path.join(o, "01.tm")):
    rd = sys.argv[3]
    check(open(os.path.join(o, "01.tm"), "rb").read() == open(os.path.join(rd, "run", "dock.tm"), "rb").read(),
          "power-on, real order: the tile map equals the package-first reference")
    pos = lambda p: [re.search(r"v=\S+ c=\S+", l).group(0) for l in open(p) if " show=1" in l]
    a, b = pos(os.path.join(o, "01.txt")), pos(os.path.join(rd, "run", "dock.txt"))
    n = min(len(a), len(b))
    check(n > 1000 and a[:n] == b[:n] and abs(len(a) - len(b)) <= 2,
          "power-on, real order: all %d shown view positions equal the reference (%d there)" % (len(a), len(b)))
print("== order: %d failures ==" % fails)
sys.exit(1 if fails else 0)
