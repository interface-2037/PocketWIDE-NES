#!/usr/bin/env python3
"""Host tool tests. Needs no ROM: uses the synthetic test game from tests/synth/make_synth.py and a code blob.
Run: python3 tests/host/test_pwnes.py   (exit 0 = all pass)"""
import json, os, shutil, struct, subprocess, sys, tempfile, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, ROOT)
from tools.pwnes import nes, package, importer, coverage  # noqa: E402

fails = []


def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok:
        fails.append(name)


def cli(*args):
    return subprocess.run([sys.executable, "-m", "tools.pwnes"] + list(args), cwd=ROOT, capture_output=True, text=True)


def main():
    t = tempfile.mkdtemp(prefix="pwnes-test-")
    try:
        subprocess.run([sys.executable, os.path.join(ROOT, "tests", "synth", "make_synth.py"), t, "10"], check=True,
                       capture_output=True)
        romp = os.path.join(t, "pwtest_vscroll.nes")
        raw = open(romp, "rb").read()
        r = nes.parse(raw, romp)
        check("synthetic ROM parses as NROM 32K/8K", (r.mapper, r.prg_bytes, r.chr_bytes) == (0, 32768, 8192))
        prg = raw[16:16 + 32768]
        check("device fingerprint is rol5-xor over all PRG",
              r.device_fp == "%08X" % nes.rol5_xor(prg) or r.device_fp.upper() == ("%08X" % nes.rol5_xor(prg)))

        # header variants of the same dump keep the host identity
        dirty = bytearray(raw); dirty[7:16] = b"DiskDude!"
        trn = raw[:6] + bytes([raw[6] | 4]) + raw[7:16] + b"\xAA" * 512 + raw[16:]
        n2 = bytearray(raw); n2[7] = (n2[7] & 0xF3) | 0x08
        same = [nes.parse(bytes(x), "v") for x in (dirty, trn, n2)]
        check("dirty header, trainer and NES 2.0 header: same sha256", all(s.sha256 == r.sha256 for s in same))
        check("dirty header detected", same[0].header_dirty)
        rev = bytearray(raw); rev[16 + 100] ^= 1
        check("one PRG bit changed: different identity", nes.parse(bytes(rev), "r").sha256 != r.sha256
              and nes.parse(bytes(rev), "r").device_fp != r.device_fp)
        check("not an NES file rejected", _raises(lambda: nes.parse(b"hello" * 10, "x")))

        # package build / validate
        prof = json.load(open(os.path.join(ROOT, "tests", "synth", "profile.json")))
        man = dict(prof["package"])
        man["identity"] = {"device_fp": r.device_fp, "prg_bytes": r.prg_bytes, "chr_bytes": r.chr_bytes,
                           "mapper": r.mapper, "submapper": r.submapper, "sha256": r.sha256}
        code = struct.pack("<I", 0x0000006F) * 16  # rv32i "j ." loop
        pkg = package.build(man, code)
        check("package builds and validates against its ROM", package.validate(pkg, r) == [])
        other = nes.parse(bytes(rev), "r")
        check("package refused for another revision", any("finger" in p.lower() or "not this" in p.lower()
                                                          or "identity" in p.lower() for p in package.validate(pkg, other)))
        bad = bytearray(pkg); bad[-1] ^= 0xFF
        check("corrupt byte: CRC failure", any("crc" in p.lower() for p in package.validate(bytes(bad), r)))
        check("truncated: refused", package.validate(pkg[:100], r) != [])
        big = dict(man); big["wide_view"] = dict(man["wide_view"])
        big["wide_view"]["dma"] = [{"src": "0x0", "dst": "0xBFF0", "len": "0x100", "to": "prg"}]
        check("DMA past the 48 KB copy refused", _raises(lambda: package.build(big, code))
              or package.validate(package.build(big, code), r) != [])
        h = package.parse(pkg)["header"]
        check("CRC field is zlib crc32 of the body", h["crc32"] == zlib.crc32(pkg[64:]) & 0xFFFFFFFF)

        # import contract example
        ex = json.load(open(os.path.join(ROOT, "docs", "examples", "import-example.json")))
        check("import example has no problems", importer.check_facts(ex) == [])
        d = importer.draft_profile(r, ex)
        check("draft from the import example reproduces the hand profile's captures",
              d["package"]["wide_view"]["capture"] == prof["package"]["wide_view"]["capture"])
        check("bad import facts reported", len(importer.check_facts({"schema": "x", "ram": {"area": 4096, "scroll": [1, 2, 3, 4]},
                                                                     "evidence": [{"fact": "a"}]})) >= 4)

        # CLI: scan, build, validate, stage dry run
        s = cli("scan", t, "--out", os.path.join(t, "inv.json"))
        check("cli scan", s.returncode == 0 and os.path.exists(os.path.join(t, "inv.json")))
        inv = open(os.path.join(t, "inv.json")).read()
        check("inventory holds no ROM bytes (no PRG run)", prg[:64].hex() not in inv)
        open(os.path.join(t, "code.bin"), "wb").write(code)
        pdir = os.path.join(t, "pk"); os.makedirs(pdir)
        b = cli("build", os.path.join(ROOT, "tests", "synth", "profile.json"), "--rom", romp, "--program",
                os.path.join(t, "code.bin"), "-o", os.path.join(pdir, "pwtest_vscroll.pwp"))
        check("cli build", b.returncode == 0)
        v = cli("validate", os.path.join(pdir, "pwtest_vscroll.pwp"), "--rom", romp)
        check("cli validate", v.returncode == 0 and "ok" in v.stdout)
        sd = os.path.join(t, "sd")
        st = cli("stage", "--sd", sd, "--packages", pdir, "--inventory", os.path.join(t, "inv.json"), "--dry-run")
        check("cli stage --dry-run writes nothing", st.returncode == 0 and not os.path.exists(sd))
        st = cli("stage", "--sd", sd, "--packages", pdir, "--inventory", os.path.join(t, "inv.json"))
        staged = [os.path.join(dp, f) for dp, _, fs in os.walk(sd) for f in fs]
        check("cli stage copies only .pwp files", st.returncode == 0 and staged and all(f.endswith(".pwp") for f in staged))

        check("package carries the ROM's SHA-256 (host identity)", package.parse(pkg).get("host_sha256") == r.sha256)
        old = dict(man); old["identity"] = dict(man["identity"]); del old["identity"]["sha256"]
        check("a package without host identity is flagged", any("host identity" in p for p in package.validate(package.build(old, code), r)))

        # identity and staging safety (review findings, Dec 22)
        twin = bytearray(raw); twin[16 + 0x2000] ^= 0x5A; twin[16 + 0x2000 + 32] ^= 0x5A   # rol5 repeats every 32 bytes
        rt = nes.parse(bytes(twin), "twin")
        check("twin ROM: same device fingerprint and sizes, different SHA-256",
              rt.device_fp == r.device_fp and rt.prg_bytes == r.prg_bytes and rt.sha256 != r.sha256)
        check("a package for the ROM is refused for its twin", any("another ROM" in p for p in package.validate(pkg, rt)))
        os.makedirs(os.path.join(t, "lib", "a")); os.makedirs(os.path.join(t, "lib", "b"))
        open(os.path.join(t, "lib", "a", "Game.nes"), "wb").write(raw)
        open(os.path.join(t, "lib", "b", "Twin.nes"), "wb").write(bytes(twin))
        cli("scan", os.path.join(t, "lib"), "--out", os.path.join(t, "inv2.json"))
        pd2 = os.path.join(t, "pk2"); os.makedirs(pd2)
        open(os.path.join(pd2, "game.pwp"), "wb").write(pkg)
        sd2 = os.path.join(t, "sd2")
        st = cli("stage", "--sd", sd2, "--packages", pd2, "--inventory", os.path.join(t, "inv2.json"))
        dst_dir = os.path.join(sd2, "Saves", "pocketwide_nes", "common")   # beta3: slot 13 parameters 0xC
        got = sorted(os.listdir(dst_dir)) if os.path.isdir(dst_dir) else []
        check("staging: the twin ROM gets no package, the right ROM does", st.returncode == 0 and got == ["Game.pwp"])
        check("staging: the twin is named in a note", "Twin.nes" in st.stdout and "can't tell them apart" in st.stdout)
        bad_prof = json.load(open(os.path.join(ROOT, "tests", "synth", "profile.json")))
        bad_prof["identity"]["sha256"] = [rt.sha256]
        open(os.path.join(t, "wrong_profile.json"), "w").write(json.dumps(bad_prof))
        b2 = cli("build", os.path.join(t, "wrong_profile.json"), "--rom", romp, "--program", os.path.join(t, "code.bin"),
                 "-o", os.path.join(t, "wrong.pwp"))
        check("build refuses a profile made for another ROM", b2.returncode != 0 and "another ROM" in b2.stderr
              and not os.path.exists(os.path.join(t, "wrong.pwp")))
        nop = json.load(open(os.path.join(ROOT, "tests", "synth", "profile.json"))); nop["identity"].pop("sha256")
        open(os.path.join(t, "noid_profile.json"), "w").write(json.dumps(nop))
        b3 = cli("build", os.path.join(t, "noid_profile.json"), "--rom", romp, "--program", os.path.join(t, "code.bin"), "-o", os.path.join(t, "noid.pwp"))
        check("build refuses a profile that names no ROM", b3.returncode != 0 and "names no ROM" in b3.stderr)
        # two different games with the same file name in two folders
        os.makedirs(os.path.join(t, "lib3", "x")); os.makedirs(os.path.join(t, "lib3", "y"))
        open(os.path.join(t, "lib3", "x", "Same.nes"), "wb").write(raw)
        open(os.path.join(t, "lib3", "y", "Same.nes"), "wb").write(bytes(twin))
        cli("scan", os.path.join(t, "lib3"), "--out", os.path.join(t, "inv3.json"))
        mt = dict(man); mt["identity"] = dict(man["identity"]); mt["identity"]["sha256"] = rt.sha256
        open(os.path.join(pd2, "twin.pwp"), "wb").write(package.build(mt, code))
        sd3 = os.path.join(t, "sd3")
        st3 = cli("stage", "--sd", sd3, "--packages", pd2, "--inventory", os.path.join(t, "inv3.json"))
        check("staging refuses two games that would share one file name, and writes nothing",
              st3.returncode != 0 and "same file name" in st3.stderr and not os.path.exists(sd3))
        # an existing, different file at the destination
        os.makedirs(dst_dir, exist_ok=True)
        open(os.path.join(dst_dir, "Game.pwp"), "wb").write(b"someone's own file")
        os.remove(os.path.join(pd2, "twin.pwp"))
        st4 = cli("stage", "--sd", sd2, "--packages", pd2, "--inventory", os.path.join(t, "inv2.json"))
        check("staging leaves an existing different file alone without --replace",
              st4.returncode != 0 and open(os.path.join(dst_dir, "Game.pwp"), "rb").read() == b"someone's own file")
        st5 = cli("stage", "--sd", sd2, "--packages", pd2, "--inventory", os.path.join(t, "inv2.json"), "--replace")
        check("--replace updates it, with no temporary file left",
              st5.returncode == 0 and open(os.path.join(dst_dir, "Game.pwp"), "rb").read() == pkg
              and not [f for f in os.listdir(dst_dir) if f.endswith(".pwnes-tmp")])
        open(os.path.join(pd2, "old.pwp"), "wb").write(package.build(old, code))
        st6 = cli("stage", "--sd", sd2, "--packages", pd2, "--inventory", os.path.join(t, "inv2.json"))
        check("staging refuses a package without host identity", st6.returncode != 0 and "no host identity" in st6.stderr)

        # Phase 2: staging that stops part way, leftovers of a cut-off staging, stale packages, dry-run parity
        os.remove(os.path.join(pd2, "old.pwp"))
        import hashlib
        def tree(d):
            return {os.path.relpath(os.path.join(dp, f), d): hashlib.sha256(open(os.path.join(dp, f), "rb").read()).hexdigest()
                    for dp, _, fs in os.walk(d) for f in fs}
        def variant(i):
            v = bytearray(raw); v[16 + 0x100 + i] ^= 0x33
            rv = nes.parse(bytes(v), "v%d" % i)
            mv = dict(man); mv["identity"] = {"device_fp": rv.device_fp, "prg_bytes": rv.prg_bytes, "chr_bytes": rv.chr_bytes,
                                             "mapper": rv.mapper, "sha256": rv.sha256}
            return bytes(v), package.build(mv, code), package.build(mv, code + struct.pack("<I", 0x13) * 4)
        lib4 = os.path.join(t, "lib4"); os.makedirs(lib4); pk4 = os.path.join(t, "pk4"); os.makedirs(pk4)
        sd4 = os.path.join(t, "sd4"); d4 = os.path.join(sd4, "Saves", "pocketwide_nes", "common")
        new4 = {}
        for i, nm in enumerate(["Alpha", "Beta", "Gamma"]):
            v, p_old, p_new = variant(i)
            open(os.path.join(lib4, nm + ".nes"), "wb").write(v)
            open(os.path.join(pk4, nm.lower() + ".pwp"), "wb").write(p_new)
            new4[nm] = p_new
            if nm != "Gamma":
                os.makedirs(d4, exist_ok=True); open(os.path.join(d4, nm + ".pwp"), "wb").write(p_old)
        os.makedirs(d4, exist_ok=True)     # the packages now sit beside the saves: those must never change
        open(os.path.join(d4, "Alpha.sav"), "wb").write(b"save data")
        open(os.path.join(d4, "Alpha.resume"), "wb").write(b"resume data")
        open(os.path.join(d4, "Beta.nes"), "wb").write(b"a ROM someone keeps here")
        open(os.path.join(d4, "notes.txt"), "w").write("someone's notes")
        cli("scan", lib4, "--out", os.path.join(t, "inv4.json"))
        before = tree(sd4)
        dry = cli("stage", "--sd", sd4, "--packages", pk4, "--inventory", os.path.join(t, "inv4.json"), "--replace", "--dry-run")
        env = dict(os.environ, PWNES_TEST_FAIL_AFTER="2")
        cut = subprocess.run([sys.executable, "-m", "tools.pwnes", "stage", "--sd", sd4, "--packages", pk4, "--inventory",
                              os.path.join(t, "inv4.json"), "--replace"], cwd=ROOT, capture_output=True, text=True, env=env)
        check("staging stopped after 2 of 3 files: reported as such, and every file is back as it was",
              cut.returncode != 0 and "2 of 3 file(s) had been placed and 2 were put back" in cut.stderr and tree(sd4) == before)
        full = cli("stage", "--sd", sd4, "--packages", pk4, "--inventory", os.path.join(t, "inv4.json"), "--replace")
        got4 = {n: open(os.path.join(d4, n + ".pwp"), "rb").read() for n in new4}
        check("the same command again stages all three", full.returncode == 0 and got4 == new4)
        check("dry run lists exactly the copies the real run made",
              sorted(l.replace("would copy ", "copy ") for l in dry.stdout.splitlines() if l.startswith("would copy")) ==
              sorted(l for l in full.stdout.splitlines() if l.startswith("copy ")))
        after = tree(sd4)
        check("staging left the saves, resume file, a ROM and unrelated files alone, and no temporary files",
              all(after["Saves/pocketwide_nes/common/" + n] == before["Saves/pocketwide_nes/common/" + n]
                  for n in ("Alpha.sav", "Alpha.resume", "Beta.nes"))
              and after[os.path.relpath(os.path.join(d4, "notes.txt"), sd4)] == before[os.path.relpath(os.path.join(d4, "notes.txt"), sd4)]
              and not [k for k in after if ".pwnes-" in k])
        # a staging cut off by power: Beta moved aside, its new copy never placed
        os.replace(os.path.join(d4, "Beta.pwp"), os.path.join(d4, "Beta.pwp.pwnes-bak"))
        open(os.path.join(d4, "Gamma.pwp.pwnes-tmp"), "wb").write(b"half")
        rec = cli("stage", "--sd", sd4, "--packages", pk4, "--inventory", os.path.join(t, "inv4.json"))
        check("the next run recovers a cut-off staging: the moved-aside file back, the half-written one dropped",
              rec.returncode == 0 and open(os.path.join(d4, "Beta.pwp"), "rb").read() == new4["Beta"]
              and not [f for f in os.listdir(d4) if ".pwnes-" in f])
        # another ROM takes Alpha's file name; Alpha's package is still on the card
        v9 = bytearray(raw); v9[16 + 0x200] ^= 0x77
        open(os.path.join(lib4, "Alpha.nes"), "wb").write(bytes(v9))
        cli("scan", lib4, "--out", os.path.join(t, "inv5.json"))
        os.remove(os.path.join(pk4, "alpha.pwp"))
        st7 = cli("stage", "--sd", sd4, "--packages", pk4, "--inventory", os.path.join(t, "inv5.json"))
        check("a package left for the ROM that used to have that name is reported stale",
              st7.returncode == 0 and "stale:" in st7.stdout and "Alpha.pwp" in st7.stdout and os.path.exists(os.path.join(d4, "Alpha.pwp")))
        st8 = cli("stage", "--sd", sd4, "--packages", pk4, "--inventory", os.path.join(t, "inv5.json"), "--prune-stale")
        check("--prune-stale moves it aside, recoverable", st8.returncode == 0 and not os.path.exists(os.path.join(d4, "Alpha.pwp"))
              and open(os.path.join(d4, "Alpha.pwp.stale"), "rb").read() == new4["Alpha"])
        # case-insensitive file systems: GAME.nes and game.nes are one file on the card
        lib6 = os.path.join(t, "lib6"); os.makedirs(os.path.join(lib6, "x")); os.makedirs(os.path.join(lib6, "y"))
        va, pa, _ = variant(5); vb, pb, _ = variant(6)
        open(os.path.join(lib6, "x", "GAME.nes"), "wb").write(va); open(os.path.join(lib6, "y", "game.nes"), "wb").write(vb)
        pk6 = os.path.join(t, "pk6"); os.makedirs(pk6)
        open(os.path.join(pk6, "a.pwp"), "wb").write(pa); open(os.path.join(pk6, "b.pwp"), "wb").write(pb)
        cli("scan", lib6, "--out", os.path.join(t, "inv6.json"))
        st9 = cli("stage", "--sd", os.path.join(t, "sd6"), "--packages", pk6, "--inventory", os.path.join(t, "inv6.json"))
        check("GAME.nes and game.nes (different games) collide on the card: refused, nothing written",
              st9.returncode != 0 and "same file name" in st9.stderr and not os.path.exists(os.path.join(t, "sd6")))

        # beta3: packages follow the ROM's subfolders under /Assets/pocketwide_nes/common
        sd7 = os.path.join(t, "sd7"); rom_dir = os.path.join(sd7, "Assets", "pocketwide_nes", "common", "Homebrew", "Rooms")
        os.makedirs(rom_dir); open(os.path.join(rom_dir, "Game.nes"), "wb").write(raw)
        old_dir = os.path.join(sd7, "Assets", "pocketwide_nes", "Interface2037.PocketWIDENES"); os.makedirs(old_dir)
        open(os.path.join(old_dir, "Game.pwp"), "wb").write(pkg)
        cli("scan", os.path.join(sd7, "Assets", "pocketwide_nes", "common"), "--out", os.path.join(t, "inv7.json"))
        st10 = cli("stage", "--sd", sd7, "--packages", pd2, "--inventory", os.path.join(t, "inv7.json"))
        want = os.path.join(sd7, "Saves", "pocketwide_nes", "common", "Homebrew", "Rooms", "Game.pwp")
        check("a ROM scanned on the card in Homebrew/Rooms: its package goes to Saves/pocketwide_nes/common/Homebrew/Rooms",
              st10.returncode == 0 and os.path.exists(want) and open(want, "rb").read() == pkg)
        check("the beta2 package folder is reported and left as it is",
              "doesn't read that folder" in st10.stdout and open(os.path.join(old_dir, "Game.pwp"), "rb").read() == pkg)
        check("the ROM on the card is untouched", open(os.path.join(rom_dir, "Game.nes"), "rb").read() == raw)
        sd8 = os.path.join(t, "sd8"); os.makedirs(os.path.join(sd8, "Assets", "pocketwide_nes", "common", "Sub"))
        open(os.path.join(sd8, "Assets", "pocketwide_nes", "common", "Sub", "Game.nes"), "wb").write(b"x")   # only its name is used
        st11 = cli("stage", "--sd", sd8, "--packages", pd2, "--inventory", os.path.join(t, "inv2.json"))
        check("a ROM scanned on the PC: the folder of the file with its name on the card is used",
              st11.returncode == 0 and os.path.exists(os.path.join(sd8, "Saves", "pocketwide_nes", "common", "Sub", "Game.pwp")))
        os.makedirs(os.path.join(sd8, "Assets", "pocketwide_nes", "common", "Other"))
        open(os.path.join(sd8, "Assets", "pocketwide_nes", "common", "Other", "Game.nes"), "wb").write(b"y")
        st12 = cli("stage", "--sd", sd8, "--packages", pd2, "--inventory", os.path.join(t, "inv2.json"), "--dry-run")
        check("two files with its name on the card: refused, asks for a scan of the card",
              st12.returncode != 0 and "scan the card" in st12.stderr)

        # review R3: a scan of a backup (ROM in Old/) staged to a card where the ROM is in New/
        bk = os.path.join(t, "backup", "Assets", "pocketwide_nes", "common", "Old"); os.makedirs(bk)
        open(os.path.join(bk, "Game.nes"), "wb").write(raw)
        cli("scan", os.path.join(t, "backup"), "--out", os.path.join(t, "inv9.json"))
        sd9 = os.path.join(t, "sd9"); os.makedirs(os.path.join(sd9, "Assets", "pocketwide_nes", "common", "New"))
        open(os.path.join(sd9, "Assets", "pocketwide_nes", "common", "New", "Game.nes"), "wb").write(raw)
        st13 = cli("stage", "--sd", sd9, "--packages", pd2, "--inventory", os.path.join(t, "inv9.json"))
        check("a backup's scan: the package goes where the ROM is on this card (New), not the backup's folder (Old)",
              st13.returncode == 0 and os.path.exists(os.path.join(sd9, "Saves", "pocketwide_nes", "common", "New", "Game.pwp"))
              and not os.path.exists(os.path.join(sd9, "Saves", "pocketwide_nes", "common", "Old")))

        # coverage table from cart.sv
        upstream, enabled, _mods = coverage.scan_cart_sv(os.path.join(ROOT, "rtl", "upstream", "cart.sv"))
        check("coverage: cart.sv scan finds the upstream mappers", len(upstream) >= 100 and 1 in upstream and 4 in upstream)
        check("coverage: build whitelist is NROM, MMC1, UxROM, CNROM, MMC3 and the rest of the 3.0 set",
              enabled == [0, 1, 2, 3, 4, 7, 9, 10, 66, 94, 118, 119, 180, 206])
        c = coverage.import_nes20db(os.path.join(ROOT, "tests", "host", "sample-nes20db.xml"))
        check("offline database import: duplicate dump counted once, VS excluded",
              c["per_mapper"] == {"0": 1, "1": 1, "4": 1, "5": 1, "999": 1})
        cr = cli("coverage", "--nes20db", os.path.join(ROOT, "tests", "host", "sample-nes20db.xml"))
        check("cli coverage with an offline database", cr.returncode == 0 and "cover 3 (60.0%)" in cr.stdout)

        # pkg/setup/setup.py (release zip): a package goes under the ROM's own name, in the ROM's subfolder, by checksum
        import hashlib
        card = os.path.join(t, "card"); sd = os.path.join(card, "PocketWIDE-NES-setup")
        os.makedirs(os.path.join(sd, "packages")); os.makedirs(os.path.join(card, "Assets", "pocketwide_nes", "common", "My games"))
        shutil.copy(os.path.join(ROOT, "pkg", "setup", "setup.py"), sd)
        rom = b"NES\x1a" + bytes(12) + bytes(range(256)) * 64
        other = b"NES\x1a" + bytes(12) + bytes(255 - (i % 256) for i in range(16384))
        open(os.path.join(sd, "games.txt"), "w").write("# test\nTest Game (World)|%d|%s\n" % (len(rom), hashlib.sha256(rom[16:]).hexdigest()))
        open(os.path.join(sd, "packages", "Test Game (World).pwp"), "wb").write(b"PKG")
        g = os.path.join(card, "Assets", "pocketwide_nes", "common")
        open(os.path.join(g, "My games", "mine.nes"), "wb").write(rom)
        open(os.path.join(g, "other.nes"), "wb").write(other)
        open(os.path.join(g, "._mine.nes"), "wb").write(rom)
        sp = subprocess.run([sys.executable, "-I", os.path.join(sd, "setup.py")], capture_output=True, text=True)
        out = os.path.join(card, "Saves", "pocketwide_nes", "common")
        made = sorted(os.path.relpath(os.path.join(a, f), out) for a, _, fs in os.walk(out) for f in fs) if os.path.isdir(out) else []
        check("setup.py: the package is copied under the ROM's name in its subfolder, nothing else is written",
              sp.returncode == 0 and made == [os.path.join("My games", "mine.pwp")]
              and open(os.path.join(out, "My games", "mine.pwp"), "rb").read() == b"PKG" and "1 of 1" in sp.stdout)
    finally:
        shutil.rmtree(t, ignore_errors=True)
    print("%d failure(s)" % len(fails))
    return 1 if fails else 0


def _raises(f):
    try:
        f()
    except Exception:
        return True
    return False


if __name__ == "__main__":
    sys.exit(main())
