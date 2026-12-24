#!/usr/bin/env python3
"""PocketWIDE NES regression suite: one offline command, from a clean checkout.

  python3 tests/run_suite.py OUT [--quick | --extended] [--seed N] [--only AREA,...]

quick (a few minutes): host tools (scan, identity, packages, staging, make and its refusals, the import draft),
  the decoder image rebuilt from source, packages made from the three facts files and validated, the scale test.
extended (about an hour on one core): quick, plus simulations: the frozen beta 2 wide-view bench built from
  commit d5011b5 (synthetic game, PWIDE DEMO and PWIDE ROOMS run on the core's 6502), the same-ROM swap bench on
  beta 2 (its stale-package steps are expected beta 2 failures), the save/resume benches, the DMA bench, the
  mapper bench, and the hardware-branch benches when their folders exist in this checkout.

Each result is pass, fail, skip (with the reason: a tool or a private file is missing, or a bench lives on
another branch) or xfail (an expected beta 2 failure, with the reason). Results go to OUT/suite.json and one log a
test in OUT/logs. Exit status: 0 when nothing failed unexpectedly, 1 otherwise, 2 for a usage error.
Private inputs (never in the repository): PW_BM_ROM, PW_BM_TRACE, PW_MT_ROM, PW_MT_TRACE run the 2.0 games on the
frozen bench when set; otherwise those tests are skipped as private."""
import argparse, json, os, platform, re, shutil, subprocess, sys, time

R = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BETA2 = "d5011b5"
RESULTS = []


def tool_version(cmd):
    try:
        o = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
        return (o.stdout or o.stderr).strip().splitlines()[0]
    except Exception:
        return None


def prereqs():
    v = {"python": platform.python_version(), "platform": platform.platform()}
    for k, c in (("ghdl", ["ghdl", "--version"]), ("verilator", ["verilator", "--version"]),
                 ("riscv_gcc", ["riscv64-unknown-elf-gcc", "--version"]), ("git", ["git", "--version"])):
        v[k] = tool_version(c) if shutil.which(c[0]) else None
    try:
        import PIL
        v["pillow"] = PIL.__version__
    except Exception:
        v["pillow"] = None
    return v


class Ctx:
    def __init__(self, out, seed):
        self.out, self.seed = out, seed
        self.logs = os.path.join(out, "logs")
        self.work = os.path.join(out, "work")
        os.makedirs(self.logs, exist_ok=True)
        os.makedirs(self.work, exist_ok=True)

    def run(self, name, cmd, cwd=R, timeout=600, env=None):
        e = dict(os.environ)
        e.update(env or {})
        e["PYTHONDONTWRITEBYTECODE"] = "1"
        t = time.time()
        with open(os.path.join(self.logs, name + ".log"), "a") as lf:
            lf.write("$ %s   (in %s)\n" % (" ".join(cmd), cwd))
            lf.flush()
            try:
                p = subprocess.run(cmd, cwd=cwd, env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=timeout)
                lf.write(p.stdout)
                return p.returncode, p.stdout, time.time() - t
            except subprocess.TimeoutExpired as x:
                lf.write((x.stdout or b"").decode() if isinstance(x.stdout, bytes) else (x.stdout or ""))
                lf.write("\nTIMEOUT after %d s\n" % timeout)
                return 124, "TIMEOUT", time.time() - t


def result(tid, area, status, detail, secs=0.0, evidence=None):
    RESULTS.append({"id": tid, "area": area, "status": status, "detail": detail, "seconds": round(secs, 1),
                    "log": "logs/%s.log" % tid, "evidence": evidence})
    print("%-6s %-34s %s" % (status.upper(), tid, detail))


def need(*tools):
    return [t for t in tools if not shutil.which(t)]


# ---------------------------------------------------------------- quick
def t_host(c):
    for tid, script in (("host_pwnes", "tests/host/test_pwnes.py"), ("host_make", "tests/host/test_make.py")):
        rc, out, s = c.run(tid, [sys.executable, "-B", script])
        m = re.findall(r"(\d+) failure", out)
        n = out.count("PASS ")
        result(tid, "host tools", "pass" if rc == 0 else "fail", "%d checks passed, %s failure(s)" % (n, m[-1] if m else "?"), s)


def roms(c):
    """the three original test ROMs, built from source into work/"""
    d = os.path.join(c.work, "roms")
    if os.path.exists(os.path.join(d, "done")):
        return d
    os.makedirs(d, exist_ok=True)
    ok = True
    for tid, cmd in (("rom_demo", [sys.executable, "-B", "tests/demo/build_demo.py", os.path.join(d, "demo")]),
                     ("rom_synth", [sys.executable, "-B", "tests/synth/make_synth.py", os.path.join(d, "synth"), str(600)]),
                     ("rom_rooms", [sys.executable, "-B", "tests/rooms/build_rooms.py", os.path.join(d, "rooms")])):
        os.makedirs(cmd[-1] if tid != "rom_synth" else cmd[-2], exist_ok=True)
        rc, out, s = c.run("build_roms", cmd)
        ok &= rc == 0
    if ok:
        open(os.path.join(d, "done"), "w").write("ok")
    return d if ok else None


def t_make(c):
    d = roms(c)
    if not d:
        result("make_from_facts", "host tools", "fail", "building the test ROMs failed")
        return
    for tid, facts, rom in (("make_demo", "tests/demo/pwide_demo.facts.json", "demo/pwide_demo.nes"),
                            ("make_synth", "tests/synth/pwtest_vscroll.facts.json", "synth/pwtest_vscroll.nes"),
                            ("make_rooms", "tests/rooms/pwide_rooms.facts.json", "rooms/pwide_rooms.nes")):
        o = os.path.join(c.work, tid)
        rom = os.path.join(d, rom)
        rc, out, s = c.run(tid, [sys.executable, "-B", "-m", "tools.pwnes", "make", facts, "--rom", rom, "--out", o,
                                 "--json", "--report", os.path.join(o, "make.json"), "--sd", os.path.join(c.work, "sd-plan")])
        pk = os.path.join(o, os.path.splitext(os.path.basename(rom))[0] + ".pwp")
        rc2, out2, s2 = c.run(tid, [sys.executable, "-B", "-m", "tools.pwnes", "validate", pk, "--rom", rom]) if rc == 0 else (1, "", 0)
        try:
            rep = json.load(open(os.path.join(o, "make.json")))
            det = "%s: %d bytes, %d DMA entries, staging plan %s" % (rep["package"]["file"], rep["package"]["bytes"],
                                                                      rep["package"]["dma_entries"], "ok" if rep.get("staging", {}).get("rc") == 0 else "FAILED")
        except Exception:
            det = "no report"
        result(tid, "host tools", "pass" if rc == 0 and rc2 == 0 else "fail", det, s + s2, "work/%s/make.json" % tid)


def t_scale(c):
    w = os.path.join(c.work, "scale")
    shutil.rmtree(w, ignore_errors=True)
    rc, out, s = c.run("scale", [sys.executable, "-B", "tests/scale/scale_test.py", w, "sdk/decoders/pwdec.bin", "10", "100", "1000"], timeout=900)
    result("scale", "scale", "pass" if rc == 0 else "fail", "synthetic libraries of 10, 100 and 1,000 ROMs: %s" % (
        "all checks passed" if rc == 0 else "see log"), s)


# ---------------------------------------------------------------- extended
def beta2_bench(c, tb="tb5"):
    """the frozen beta 2 wide-view bench: tests/bench/mk.sh on d5011b5's wv_feed/picorv32/wv_comp/firmware"""
    d = os.path.join(c.work, "beta2_" + tb)
    if os.path.exists(os.path.join(d, "obj_dir", tb)):
        return d
    miss = need("verilator", "git")
    if miss:
        return None
    src = os.path.join(c.work, "src_" + BETA2)
    os.makedirs(src, exist_ok=True)
    for f in ("wv_feed.sv", "picorv32.v", "wv_comp.sv", "wv_fw.hex"):
        p = subprocess.run(["git", "show", "%s:target/pocket/%s" % (BETA2, f)], cwd=R, capture_output=True)
        if p.returncode:
            return None
        open(os.path.join(src, f), "wb").write(p.stdout)
    shutil.copy(os.path.join(R, "tests", "bench", tb + ".cpp"), c.work)    # mk.sh builds ../TB.cpp next to the bench folder
    rc, out, s = c.run("build_beta2_" + tb, ["bash", "tests/bench/mk.sh", d, src], env={"TB": tb, "CF": "-DV2"}, timeout=1800)
    return d if rc == 0 and os.path.exists(os.path.join(d, "obj_dir", tb)) else None


def cand_bench(c, tb):
    """this checkout's own wide-view bench (the candidate: package hold, slot-13 freshness), if it has them"""
    src_dir = os.path.join(R, "target", "pocket")
    if "pk_hold" not in open(os.path.join(src_dir, "wv_feed.sv")).read():   # (DMSTALL: resume_port's R1 rule)
        return None
    d = os.path.join(c.work, "cand_" + tb)
    if os.path.exists(os.path.join(d, "obj_dir", tb)):
        return d
    if need("verilator", "riscv64-unknown-elf-nm"):
        return None
    nm = subprocess.run(["riscv64-unknown-elf-nm", os.path.join(R, "src", "fw", "fw.elf")], capture_output=True, text=True).stdout
    m = re.search(r"^([0-9a-f]+) [BbDd] pkg_status$", nm, re.M)
    if not m:
        return None
    shutil.copy(os.path.join(R, "tests", "bench", tb + ".cpp"), c.work)
    rc, out, s = c.run("build_cand_" + tb, ["bash", "tests/bench/mk.sh", d, src_dir],
                       env={"TB": tb, "CF": "-DV2 -DCAND -DHOLD -DDMSTALL -DFWPS=0x%s -Os" % m.group(1)}, timeout=1800)
    return d if rc == 0 and os.path.exists(os.path.join(d, "obj_dir", tb)) else None


def t_order(c):
    """every way a cartridge reaches the core, in the Pocket's own load order (tests/order)"""
    rooms, demo = os.path.join(c.work, "rooms"), os.path.join(c.work, "demo")
    if not (os.path.exists(os.path.join(rooms, "pkg", "pwide_rooms.pwp")) and os.path.exists(os.path.join(demo, "demo.trace"))):
        result("order", "load order", "skip", "needs the rooms and demo runs")
        return
    b2 = beta2_bench(c, "tb6")
    if b2:
        o = os.path.join(c.work, "order_beta2")
        c.run("order_beta2", ["sh", "tests/order/run_order.sh", b2, rooms, demo, o], timeout=5400)
        rc, out, s = c.run("order_beta2", [sys.executable, "-B", "tests/order/check_order.py", o, "beta2"])
        x = out.count("XFAIL")
        result("order_beta2_rooms", "load order", "xfail" if "XFAIL beta 2, real order" in out else "fail",
               "expected beta 2 failure, real order (slot 0, 10, 12, 10, 13, 008F): PWIDE ROOMS loads its package but "
               "isn't wide until it writes its area again (as on the author's Pocket)", s, "work/order_beta2/summary.txt")
    cb = cand_bench(c, "tb6")
    if not cb:
        result("order_cand", "load order", "skip", "no package hold in this checkout (branch v3-beta3-candidate has it)")
        return
    o = os.path.join(c.work, "order_cand")
    rc, out, s = c.run("order_cand", ["sh", "tests/order/run_order.sh", cb, rooms, demo, o], timeout=5400)
    rc, out, s2 = c.run("order_cand", [sys.executable, "-B", "tests/order/check_order.py", o, "cand", rooms])
    f = re.findall(r"== order: (\d+) failures ==", out)
    result("order_cand", "load order", "pass" if f == ["0"] else "fail",
           "candidate, real order: power-on, same ROM without a package, Load Cartridge, Start fresh, auto-resume, wake, "
           "64 KB package, another ROM with and without a package, a built-in game, no 008F (%d PASS lines, %s failures; "
           "simulation only)" % (out.count("PASS"), f[0] if f else "?"), s + s2, "work/order_cand/summary.txt")


def t_wake(c):
    """review R2: a wake's state load anywhere in the package check, on the candidate bench (tests/order)"""
    rooms = os.path.join(c.work, "rooms")
    cb = cand_bench(c, "tb6")
    if not cb or not os.path.exists(os.path.join(rooms, "pkg", "pwide_rooms.pwp")):
        result("wake_sweep", "load order", "skip", "needs the candidate bench and the rooms run")
        return
    o = os.path.join(c.work, "wake_sweep")
    c.run("wake_sweep", ["sh", "tests/order/run_wake_sweep.sh", cb, rooms, o], timeout=7200)
    rc, out, s = c.run("wake_sweep", [sys.executable, "-B", "tests/order/check_wake.py", o])
    f = re.findall(r"== wake: (\d+) failures ==", out)
    result("wake_sweep", "load order", "pass" if f == ["0"] else "fail",
           "candidate: a wake's state load 0-150 ms (3 ms steps) after all complete, and across a 64 KB package's check: "
           "every load wide, CHR copy and captures equal the game's memory (%s failures)" % (f[0] if f else "?"), s,
           "work/wake_sweep/summary.txt")


def t_pictures_cand(c):
    """the demo, rooms and synthetic picture checks again on the candidate bench, in the real load order"""
    cb = cand_bench(c, "tb5")
    if not cb:
        result("pictures_cand", "load order", "skip", "no package hold in this checkout")
        return
    for what, src, pat in (("rooms", "rooms", r"== rooms: (\d+) failures =="), ("demo", "demo", r"== demo: (\d+) failures =="),
                           ("synth", "synthrun", None)):
        sd = os.path.join(c.work, src)
        if not os.path.isdir(sd):
            result("pictures_cand_" + what, "load order", "skip", "needs the %s run" % what)
            continue
        o = os.path.join(c.work, "cand_" + what)
        rc, out, s = c.run("pictures_cand_" + what, ["sh", "tests/order/pictures.sh", cb, what, sd, o], timeout=7200)
        if pat:
            f = re.findall(pat, out)
            ok = rc == 0 and f == ["0"]
            det = "%s failures" % (f[0] if f else "no check output")
        else:
            bad, n = synth_verdict(out)
            ok, det = not bad and n == 9, "3 good packages show, 6 bad or missing never do%s" % (" (wrong: %s)" % ", ".join(bad) if bad else "")
        result("pictures_cand_" + what, "load order", "pass" if ok else "fail",
               "%s picture check on the candidate bench, real order (package after the ROM, game held until it runs): %s"
               % (what, det), s)


def t_synth_bench(c):
    b = beta2_bench(c)
    if not b:
        result("bench_synth", "package loading", "skip", "verilator or git missing, or the beta 2 bench didn't build")
        return
    sd = os.path.join(c.work, "synthrun")
    os.makedirs(sd, exist_ok=True)
    c.run("bench_synth", [sys.executable, "-B", "tests/synth/make_synth.py", sd, "600"])
    rc, out, s = c.run("bench_synth", ["sh", "tests/synth/make_packages.sh", sd], timeout=1800)
    rc, out, s2 = c.run("bench_synth", ["sh", "tests/synth/run_suite.sh", b, sd], env={"PKGFIRST": "1"}, timeout=3600)
    bad, n = synth_verdict(out)
    result("bench_synth", "package loading", "pass" if not bad and n == 9 else "fail",
           "synthetic game on the frozen beta 2 bench (package written first): 3 good packages show (also late and with "
           "slow DMA), 6 bad or missing ones never do%s" % (" (wrong: %s)" % ", ".join(bad) if bad else ""), s + s2)


def synth_verdict(out):
    got = dict((m.group(1), int(m.group(2))) for m in re.finditer(r"^(\w+): .* shown=(\d+)", out, re.M))
    want_on, want_off = ("vscroll", "late", "slowdma"), ("nopkg", "badcrc", "badrange", "trunc", "wrongrom", "hang")
    return [k for k in want_on if got.get(k, 0) == 0] + [k for k in want_off if got.get(k, 1) != 0], len(got)


def t_demo(c):
    if need("ghdl", "riscv64-unknown-elf-gcc"):
        result("demo", "package loading", "skip", "needs ghdl and riscv64-unknown-elf-gcc")
        return
    b = beta2_bench(c)
    o = os.path.join(c.work, "demo")
    rc, out, s = c.run("demo", ["bash", "tests/demo/make_demo.sh", o, "920"], env={"BENCH": b or "", "PKGFIRST": "1"}, timeout=5400)
    fails = re.findall(r"== demo: (\d+) failures ==", out)
    st = "pass" if rc == 0 and fails == ["0"] else ("skip" if not b else "fail")
    result("demo", "package loading", st, "PWIDE DEMO (hand-written package) on the 6502 and the beta 2 bench: %s" % (
        "%s failures" % fails[0] if fails else "no check output"), s, "work/demo/run/check.txt")
    if b and rc == 0:
        # the same game, its package made by `pwnes make` from the facts file
        pk = os.path.join(c.work, "make_demo", "pwide_demo.pwp")
        if os.path.exists(pk):
            run = os.path.join(o, "run_facts")
            os.makedirs(run, exist_ok=True)
            cmds = []
            for name, extra in (("dock", {}), ("hh", {"HANDHELD": "1"})):
                c.run("demo_facts", [os.path.join(b, "obj_dir", "tb5"), os.path.join(o, "pwide_demo.nes"), "0", os.path.join(o, "demo.trace"),
                                     os.path.join(run, name + ".txt"), os.path.join(run, name + ".tm")], cwd=b,
                      env=dict(extra, LOGPKG="1", PKG=pk, PKGFIRST="1"), timeout=1800)
            rc2, out2, s2 = c.run("demo_facts", [sys.executable, "-B", "tests/demo/check_demo.py", os.path.join(o, "ghdl", "trace.txt"),
                                                 os.path.join(o, "expected_tmap.bin"), os.path.join(run, "dock.txt"), os.path.join(run, "dock.tm"),
                                                 os.path.join(run, "hh.txt"), os.path.join(run, "hh.tm"), os.path.join(o, "run", "nopkg.txt")])
            f2 = re.findall(r"== demo: (\d+) failures ==", out2)
            result("demo_from_facts", "package loading", "pass" if f2 == ["0"] else "fail",
                   "PWIDE DEMO with the package `pwnes make` built from its facts: %s failures" % (f2[0] if f2 else "?"), s2)


def t_rooms(c):
    if need("ghdl"):
        result("rooms", "package loading", "skip", "needs ghdl")
        return
    b = beta2_bench(c)
    o = os.path.join(c.work, "rooms")
    rc, out, s = c.run("rooms", ["bash", "tests/rooms/make_rooms.sh", o], env={"BENCH": b or "", "PKGFIRST": "1"}, timeout=7200)
    fails = re.findall(r"== rooms: (\d+) failures ==", out)
    st = "pass" if rc == 0 and fails == ["0"] else ("skip" if not b else "fail")
    result("rooms", "package loading", st, "PWIDE ROOMS (package from facts) on the 6502 and the beta 2 bench: %s" % (
        "%s failures" % fails[0] if fails else "no check output"), s, "work/rooms/run/check.txt")


def t_swap(c):
    b = beta2_bench(c, "tb6")
    demo, synth = os.path.join(c.work, "demo"), os.path.join(c.work, "synthrun")
    if not b or not os.path.exists(os.path.join(demo, "demo.trace")) or not os.path.exists(os.path.join(synth, "vscroll.pwp")):
        result("swap_beta2", "identity and saves", "skip", "needs the tb6 bench, the demo run and the synthetic packages")
        return
    o = os.path.join(c.work, "swap")
    rc, out, s = c.run("swap_beta2", ["sh", "tests/swap/run_swap.sh", b, demo, synth, o], timeout=3600)
    st = {}
    for l in out.splitlines():
        m = re.match(r"\s*(\S+)\s.*status[= ](\d+)", l)
        if m:
            st[m.group(1)] = int(m.group(2))
    stale = [k for k in ("3_same_rom_no_pkg", "5_back_demo_no_pkg", "6_trunc_same_prefix", "6b_cut_off_transfer") if st.get(k) == 7]
    good = st.get("2_valid_pkg") == 7 and st.get("4_other_rom_no_pkg") in (5, 0, 1) and st.get("2r_valid_again") == 7
    result("swap_beta2_valid", "identity and saves", "pass" if good else "fail",
           "beta 2: valid packages load, another ROM drops it (steps 2, 4, 2r)", s, "work/swap/summary.txt")
    result("swap_beta2_stale", "identity and saves", "xfail" if len(stale) == 4 else "fail",
           "expected beta 2 failure: a package stays after the same ROM reloads without one (%d of 4 steps); "
           "fixed on v3-beta3-candidate (not built)" % len(stale), 0, "work/swap/summary.txt")
    cb = cand_bench(c, "tb6")
    if cb:
        o = os.path.join(c.work, "swap_cand")
        rc, out, s = c.run("swap_cand", ["sh", "tests/swap/run_swap.sh", cb, demo, synth, o], timeout=3600)
        st = {}
        for l in out.splitlines():
            m = re.match(r"\s*(\S+)\s.*status[= ](\d+)", l)
            if m:
                st[m.group(1)] = int(m.group(2))
        fresh_ok = all(st.get(k) not in (None, 7) for k in ("3_same_rom_no_pkg", "5_back_demo_no_pkg", "6_trunc_same_prefix", "6b_cut_off_transfer"))
        good = st.get("2_valid_pkg") == 7 and st.get("2r_valid_again") == 7
        result("swap_cand", "identity and saves", "pass" if fresh_ok and good else "fail",
               "candidate, real order: valid packages load; the same ROM without one, a shorter file and a cut-off "
               "transfer are all refused (freshness fix and package hold together)", s, "work/swap_cand/summary.txt")


def t_resume(c):
    if need("verilator"):
        result("resume", "identity and saves", "skip", "needs verilator")
        return
    rc, out, s = c.run("resume", ["sh", "tests/bench/mk_resume.sh"], timeout=3600)
    if rc:
        result("resume", "identity and saves", "fail", "the resume benches didn't build", s)
        return
    w = os.path.join(R, "tests", "bench", "work")
    tot = bad = 0
    for g in ("bm", "mt", "g3", "g1"):
        rc, out, s2 = c.run("resume", ["bash", "../runall.sh", g], cwd=w, timeout=3600)
        tot += out.count("PASS"); bad += out.count("FAIL") + out.count("TIMEOUT")
        s += s2
    result("resume", "identity and saves", "pass" if bad == 0 and tot > 0 else "fail",
           "auto-resume, Swap & Resume, sleep/wake for 4 board kinds: %d checks passed, %d failed" % (tot, bad), s)
    tot = bad = 0
    for seed in (c.seed, c.seed + 1, c.seed + 2):
        rc, out, s2 = c.run("dma", [os.path.join(w, "obj_dm", "sim_dm"), "+verilator+seed+%d" % seed], cwd=w, timeout=1800)
        tot += 1; bad += rc != 0 or "FAIL" in out
        s += s2
    result("dma", "package loading", "pass" if bad == 0 else "fail",
           "package writes, DMA reads and resume traffic mixed, seeds %d-%d: %d of %d runs clean" % (c.seed, c.seed + 2, tot - bad, tot), s)


def t_mappers(c):
    if need("verilator"):
        result("mappers", "scale", "skip", "needs verilator")
        return
    rc, out, s = c.run("mappers", ["sh", "tests/mappers/mk.sh"], env={"SEED": str(c.seed)}, timeout=3600)
    result("mappers", "scale", "pass" if rc == 0 else "fail", "mapper bench, every module in the build (seed %d)" % c.seed, s)


def t_hw(c):
    for tid, d, what in (("hw_fp", "tests/hw/fp", "resume identity over PRG and CHR"),
                         ("hw_pksess", "tests/hw/pksess", "candidate: the loader takes only a package written in this load"),
                         ("hw_layout", "tests/hw/layout", "save layouts cover every byte of cart memory")):
        p = os.path.join(R, d)
        if not os.path.isdir(p):
            result(tid, "identity and saves", "skip", "%s: lives on branch v3-hw-next / v3-pkg-session, not in this checkout" % what)
            continue
        rc, out, s = c.run(tid, ["bash", os.path.join(d, "run.sh")], timeout=1800)
        fails = re.findall(r"== [\w ]+: (\d+) failures? ==", out)
        if tid == "hw_layout" and rc == 0:
            lay = os.path.join(c.work, "layout_run.txt")
            open(lay, "w").write(out)
            rc, out2, s2 = c.run(tid, [sys.executable, "-B", os.path.join(d, "memory_cover.py"), lay, os.path.join(d, "cases.txt")])
            s += s2
            m = re.search(r"== memory cover: (\d+) header", out2)
            rc = rc or not m or m.group(1) != "0"
        result(tid, "identity and saves", "pass" if rc == 0 and fails and set(fails) == {"0"} else "fail",
               "%s (candidate simulation only): %d PASS lines" % (what, out.count("PASS")), s)


def t_legacy(c):
    """Blaster Master and Metroid (private ROMs and traces): the built-in wide view on the frozen beta 2
    bench, and on the candidate bench every frame line and the tile map must be the same as on beta 2."""
    b = beta2_bench(c) if os.environ.get("PW_BM_ROM") or os.environ.get("PW_MT_ROM") else None
    cb = cand_bench(c, "tb5") if b else None
    for tid, g, rk, tk in (("legacy_bm", 1, "PW_BM_ROM", "PW_BM_TRACE"), ("legacy_mt", 2, "PW_MT_ROM", "PW_MT_TRACE")):
        rom, tr = os.environ.get(rk), os.environ.get(tk)
        if not (rom and tr and b):
            result(tid, "legacy BM/MT", "skip", "private: set %s and %s on your own PC (ROMs and traces stay off the repo)" % (rk, tk))
            continue
        loads = os.environ.get(tk.replace("TRACE", "LOADS"), "")       # e.g. PW_MT_LOADS=1500:800: a state load too
        o = os.path.join(c.work, tid)
        os.makedirs(o, exist_ok=True)
        env = {"LOADS": loads} if loads else None
        rc, out, s = c.run(tid, [os.path.join(b, "obj_dir", "tb5"), rom, str(g), tr, os.path.join(o, "run.txt"), os.path.join(o, "run.tm")],
                           cwd=b, timeout=3600, env=env)
        shown = sum(1 for l in open(os.path.join(o, "run.txt")) if " show=1" in l) if rc == 0 else 0
        result(tid, "legacy BM/MT", "pass" if rc == 0 and shown > 0 else "fail",
               "built-in wide view on the frozen beta 2 bench: %d frames shown" % shown, s)
        if cb and rc == 0:
            rc2, out2, s2 = c.run(tid + "_cand", [os.path.join(cb, "obj_dir", "tb5"), rom, str(g), tr, os.path.join(o, "cand.txt"),
                                                  os.path.join(o, "cand.tm")], cwd=cb, timeout=3600, env=env)
            same = rc2 == 0 and open(os.path.join(o, "run.txt"), "rb").read() == open(os.path.join(o, "cand.txt"), "rb").read() \
                and open(os.path.join(o, "run.tm"), "rb").read() == open(os.path.join(o, "cand.tm"), "rb").read()
            result(tid + "_cand", "legacy BM/MT", "pass" if same and "paused_ms=0" in out2 else "fail",
                   "candidate bench: every frame line and the tile map equal beta 2's%s, never held" % (
                       " (with a state load)" if loads else ""), s2)


def t_synth_core(c):
    """the whole core through Quartus analysis and synthesis (quartus_map): the benches elaborate parts of the core,
    never core_top.v itself, so a declaration or port error there passed them (beta3 build of 3583036, Dec 23)"""
    qmap = shutil.which("quartus_map")
    dock = shutil.which("docker") and subprocess.run(["docker", "image", "inspect", "raetro/quartus:21.1"],
                                                     capture_output=True).returncode == 0
    if not (qmap or dock):
        result("synth_core", "build", "skip", "needs quartus_map on PATH or docker with raetro/quartus:21.1")
        return
    o = os.path.join(c.work, "synth_core")
    shutil.rmtree(o, ignore_errors=True)
    files = subprocess.run(["git", "ls-files", "-z"], cwd=R, capture_output=True).stdout.split(b"\0")
    for f in files:                                  # the checkout's own files, working tree as it is
        f = f.decode()
        if f and os.path.isfile(os.path.join(R, f)):
            os.makedirs(os.path.dirname(os.path.join(o, f)) or o, exist_ok=True)
            shutil.copy(os.path.join(R, f), os.path.join(o, f))
    cmd = [qmap, "nes_pocket"] if qmap else ["docker", "run", "--rm", "-v", o + ":/build", "-w", "/build/projects",
                                             "raetro/quartus:21.1", "quartus_map", "nes_pocket"]
    rc, out, s = c.run("synth_core", cmd, cwd=os.path.join(o, "projects"), timeout=3600)
    m = re.search(r"Analysis & Synthesis was (\w+)\. (\d+) errors?, (\d+) warnings?", out)
    ok = rc == 0 and m and m.group(1) == "successful" and m.group(2) == "0"
    errs = [l.strip() for l in out.splitlines() if l.startswith("Error (")][:3]
    result("synth_core", "build", "pass" if ok else "fail",
           "Quartus analysis and synthesis of the whole core: %s%s" % (
               "%s, %s errors, %s warnings" % m.groups() if m else "no summary", ("; " + " | ".join(errs)) if errs else ""), s)


QUICK = [t_host, t_make, t_scale]
EXTENDED = QUICK + [t_synth_bench, t_demo, t_rooms, t_swap, t_order, t_wake, t_pictures_cand, t_resume, t_mappers, t_hw, t_legacy, t_synth_core]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--quick", action="store_true")
    g.add_argument("--extended", action="store_true")
    ap.add_argument("--seed", type=int, default=1)
    a = ap.parse_args()
    mode = "extended" if a.extended else "quick"
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    c = Ctx(out, a.seed)
    env = prereqs()
    rev = subprocess.run(["git", "rev-parse", "HEAD"], cwd=R, capture_output=True, text=True).stdout.strip() if shutil.which("git") else None
    dirty = bool(subprocess.run(["git", "status", "--porcelain"], cwd=R, capture_output=True, text=True).stdout.strip()) if rev else None
    print("PocketWIDE NES suite, %s mode, revision %s%s, seed %d" % (mode, rev or "?", " (uncommitted changes)" if dirty else "", a.seed))
    for k, v in env.items():
        print("  %-10s %s" % (k, v or "not installed"))
    t0 = time.time()
    for f in (EXTENDED if mode == "extended" else QUICK):
        try:
            f(c)
        except Exception as x:
            result(f.__name__, "suite", "fail", "the suite itself failed here: %r" % x)
    counts = {k: sum(r["status"] == k for r in RESULTS) for k in ("pass", "fail", "skip", "xfail")}
    rep = {"schema": "pwnes-suite/1", "mode": mode, "revision": rev, "uncommitted_changes": dirty, "seed": a.seed,
           "beta2_bench_commit": BETA2, "environment": env, "seconds": round(time.time() - t0, 1), "counts": counts,
           "exit_status": 1 if counts["fail"] else 0, "results": RESULTS}
    json.dump(rep, open(os.path.join(out, "suite.json"), "w"), indent=1)
    print("== %s: %d passed, %d failed, %d skipped, %d expected beta 2 failures (%.0f s); %s ==" % (
        mode, counts["pass"], counts["fail"], counts["skip"], counts["xfail"], rep["seconds"], os.path.join(out, "suite.json")))
    return rep["exit_status"]


if __name__ == "__main__":
    sys.exit(main())
