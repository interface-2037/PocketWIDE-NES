#!/usr/bin/env python3
"""pwnes make / preflight: every refusal names its fact, and good facts build what the decoder expects.
Uses only generated data (the synthetic test game). usage: python tests/host/test_make.py"""
import copy, json, os, shutil, struct, subprocess, sys, tempfile
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, ROOT)
from tools.pwnes import make, nes, decoder, package  # noqa: E402

fails = []
def check(what, ok):
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)

def main():
    t = tempfile.mkdtemp(prefix="pwnes-make-test-")
    try:
        subprocess.run([sys.executable, os.path.join(ROOT, "tests", "synth", "make_synth.py"), t, "10"], check=True, capture_output=True)
        romp = os.path.join(t, "pwtest_vscroll.nes")
        rom = nes.parse_file(romp)
        base = json.load(open(os.path.join(ROOT, "tests", "synth", "pwtest_vscroll.facts.json")))
        r = make.plan(base, rom)
        check("the synthetic game's facts plan cleanly", r["ok"] and not r["problems"])
        def bad(mut, needle, what):
            f = copy.deepcopy(base); mut(f)
            p = make.plan(f, rom)
            check(what, not p["ok"] and any(needle in x for x in p["problems"]))
        bad(lambda f: f["ram"].pop("camera_x"), "ram.camera_x is missing", "missing camera x: refused, names the fact")
        bad(lambda f: f["ram"]["camera_x"].update(lo="unknown"), "placeholder", "a placeholder address is refused")
        bad(lambda f: f["ram"]["camera_x"].update(lo="0x900"), "outside 0..2047", "RAM address past $07FF refused")
        bad(lambda f: f["rom"].update(sha256="0" * 64), "another ROM", "facts for another ROM refused")
        bad(lambda f: f["rom"].update(mapper=4), "rom.mapper says 4", "contradictory mapper refused")
        bad(lambda f: f["evidence"][1].update(confidence="guess"), "only 'guess'", "a guessed critical fact is refused until confirmed")
        bad(lambda f: f["evidence"].pop(1), "evidence for ram.camera_x is missing", "a critical fact with no evidence is refused")
        bad(lambda f: f["map"].update(format="nametable-script"), "needs a decoder of its own", "an unsupported map family says it needs engineering")
        bad(lambda f: f["map"]["levels"][0].update(width_tiles=300), "outside 1..256", "a level wider than the tile map refused")
        bad(lambda f: f["map"]["levels"][0].update(data_bytes="0x9000"), "outside 1..32768", "a window past the PRG copy refused")
        bad(lambda f: f["map"]["levels"][0].update(prg_offset="0x7F00"), "past the end of PRG", "map data past the end of PRG refused")
        bad(lambda f: f["map"]["levels"].append(dict(f["map"]["levels"][0])) or f["ram"].pop("area"), "ram.area is missing",
            "two levels without an area byte refused")
        bad(lambda f: f["view"]["banner"].update(cells=["X" * 70]), "at most 64 cells", "an oversized banner refused")
        bad(lambda f: f["ram"]["camera_x"].update(lo="$(rm -rf /)"), "not a number", "a command in a fact is just a bad value")
        bad(lambda f: f["map"]["rle"].pop("skip"), "map.rle.skip", "a format detail left out is asked for, not assumed")
        # a Windows-port export becomes a draft that asks for what the export doesn't hold, and invents nothing
        imp = json.load(open(os.path.join(ROOT, "docs", "examples", "import-example.json")))
        d = make.from_import(imp, rom)
        p = make.plan(d, rom)
        check("from-import: the example export's draft names the level data it still needs",
              not p["ok"] and any("map.levels is missing" in x for x in p["problems"]) and "levels" not in d["map"])
        check("from-import: camera, area and evidence are carried over as stated",
              d["ram"]["camera_x"] == {"lo": "0x30", "hi": "0x31"} and d["ram"]["area"] == "0x40"
              and {"fact": "ram.camera_x", "how": "RAM watch while walking right: 16-bit pixel counter", "confidence": "verified"} in d["evidence"])
        g = copy.deepcopy(imp); g["evidence"][0]["confidence"] = "guess"
        p = make.plan(make.from_import(g, rom), rom)
        check("from-import: a guessed fact from the export stays a guess and is refused",
              any("ram.camera_x is only 'guess'" in x for x in p["problems"]))
        # the room-based demo's facts: one-byte camera inside a room, two areas in other banks, CHR RAM
        rd = os.path.join(t, "rooms")
        subprocess.run([sys.executable, os.path.join(ROOT, "tests", "rooms", "build_rooms.py"), rd], check=True, capture_output=True)
        rrom = nes.parse_file(os.path.join(rd, "pwide_rooms.nes"))
        rf = json.load(open(os.path.join(ROOT, "tests", "rooms", "pwide_rooms.facts.json")))
        p = make.plan(rf, rrom)
        check("PWIDE ROOMS facts plan cleanly (metatile rooms, room camera, two areas, CHR RAM)",
              p["ok"] and p["params"]["xmask"] == 0xFF and p["params"]["cam_mode"] == 1 and p["chr"]["ram"])
        g = copy.deepcopy(rf); g.pop("camera")
        p = make.plan(g, rrom)
        check("a one-byte camera without the room camera rule is refused",
              any("ram.camera_x.hi is missing" in x for x in p["problems"]))
        g = copy.deepcopy(rf); g["map"]["levels"][1]["width_tiles"] = 100
        p = make.plan(g, rrom)
        check("an area that isn't whole rooms is refused", any("isn't a whole number" in x for x in p["problems"]))
        # the built package carries the decoder and the parameters the plan made
        out = os.path.join(t, "out")
        rep = make.make(os.path.join(ROOT, "tests", "synth", "pwtest_vscroll.facts.json"), romp, out)
        pk = open(os.path.join(out, "pwtest_vscroll.pwp"), "rb").read()
        pr = package.parse(pk)
        img = decoder.image()
        code = pk[pr["header"]["code_off"]:pr["header"]["code_off"] + pr["header"]["code_len"]]
        check("make: package valid for its ROM", rep["ok"] and not package.validate(pk, rom))
        check("make: the program is the shared decoder image + this game's parameters",
              code[:len(img)] == img and code[len(img):len(img) + 4] == b"PWDP")
        check("make: the paint fits the frame budget", rep["estimate"]["paint_frames"] < 120)
        dry = make.make(os.path.join(ROOT, "tests", "synth", "pwtest_vscroll.facts.json"), romp, os.path.join(t, "dry"), dry_run=True)
        check("make --dry-run: same verdict and package hash, nothing written",
              dry["ok"] and dry["package"]["sha256"] == rep["package"]["sha256"] and not os.path.exists(os.path.join(t, "dry")))
        # the committed decoder image is what its source builds (when the toolchain is here)
        if shutil.which("riscv64-unknown-elf-gcc"):
            subprocess.run([os.path.join(ROOT, "sdk", "decoders", "build.sh"), t], check=True, capture_output=True)
            check("sdk/decoders/pwdec.bin is the build of pwdec.c", open(os.path.join(t, "pwdec.bin"), "rb").read() == img)
        else:
            print("SKIP decoder rebuild check: riscv64-unknown-elf-gcc not installed")
    finally:
        shutil.rmtree(t, ignore_errors=True)
    print("%d failure(s)" % len(fails))
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
