#!/usr/bin/env python3
"""check_rtl.py MODEL_LOG MODEL_TM RTL_LOG RTL_TM: a game package on the RTL bench against the core model.

games/check/rtltrace plays a game on the core model and writes the NES's bus events; tb6 (the candidate's real
wv_feed, map CPU and firmware) then plays those same events with the same package. Both log the view at each frame
start (wide or not, solid, view position, where the NES picture sits). The RTL log also counts the frames while the
game is held, so the two are lined up by the shift that matches best. Checks:
  - the same number of wide frames (within 2);
  - at that shift, every frame's view the same, or the same as the model's one frame earlier or later (the two can
    start a frame apart by a fraction of a frame: the NES's place in its frame when the hold ends);
  - the wide-view tile map at the end: the same in every cell.
Prints PASS or FAIL lines and a summary; exit status 1 on any failure."""
import re
import struct
import sys

PAT = re.compile(r"^(\d+) show=(\d) solid=(\d) v=(-?\d+),(-?\d+) c=(-?\d+),(-?\d+)")


def read_log(p):
    out = []
    for ln in open(p):
        m = PAT.match(ln)
        if m:
            g = m.groups()
            out.append((int(g[1]), int(g[2]), int(g[3]), int(g[4]), int(g[5]), int(g[6])))
    return out


def key(s):
    # hidden frames: only "hidden" matters (the position registers keep their last values)
    return s if s[0] else (0,)


def main(a):
    model, rtl = read_log(a[0]), read_log(a[2])
    fails = 0
    mw, rw = sum(s[0] for s in model), sum(s[0] for s in rtl)
    ok = abs(mw - rw) <= 2
    fails += not ok
    print("%s wide frames: model %d, RTL %d" % ("PASS" if ok else "FAIL", mw, rw))
    mk, rk = [key(s) for s in model], [key(s) for s in rtl]
    best = None
    for d in range(0, max(1, len(rk) - len(mk) // 2)):
        n = min(len(mk), len(rk) - d)
        if n <= 0:
            break
        same = sum(1 for i in range(n) if mk[i] == rk[i + d])
        if best is None or same > best[1]:
            best = (d, same, n)
    d, same, n = best
    off = [i for i in range(n) if mk[i] != rk[i + d]]
    loose = [i for i in off if not ((i > 0 and rk[i + d] == mk[i - 1]) or (i + 1 < len(mk) and rk[i + d] == mk[i + 1]))]
    ok = not loose
    fails += not ok
    print("%s view at each frame: %d frames compared (RTL frame = model frame + %d), %d the same, %d one frame early "
          "or late, %d different" % ("PASS" if ok else "FAIL", n, d, same, len(off) - len(loose), len(loose)))
    for i in loose[:8]:
        print("   model frame %d: %s; RTL: %s" % (i, model[i], rtl[i + d]))
    tm = [struct.unpack("<65536H", open(p, "rb").read()) for p in (a[1], a[3])]
    used = sum(1 for x in tm[0] if x & 0x3FF)
    diff = [i for i in range(65536) if (tm[0][i] & 0x3FF) != (tm[1][i] & 0x3FF)]
    ok = not diff
    fails += not ok
    print("%s tile map at the end: %d cells in use, %d different" % ("PASS" if ok else "FAIL", used, len(diff)))
    for i in diff[:8]:
        print("   cell %d,%d: model %03x, RTL %03x" % (i & 255, i >> 8, tm[0][i] & 0x3FF, tm[1][i] & 0x3FF))
    print("== rtl: %d failures ==" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
