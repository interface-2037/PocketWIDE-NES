#!/usr/bin/env python3
"""Builds the beta3 SD test kit (no core inside: the beta3 core was built on Dec 23, 2026 from commit 3bb7796).
Every ROM in it is original (tests/rooms, tests/demo) and every package is made by `pwnes make` from a facts file.
Packages go in Saves/pocketwide_nes/common, in the ROM's own subfolders (slot 13 parameters 0xC).

  default install (Assets/ and Saves/):
    pwide_rooms.nes + .pwp         PWIDE ROOMS with its package: wide view, banner "PACKAGE LOADED" (start-order fix)
    pwide_rooms_same_bytes.nes     the very same ROM bytes, no package: the normal picture (stale-package fix)
    pwide_rooms_normal.nes         the same game with one changed title ("NORMAL VIEW"), no package: the normal picture
    Homebrew/pwide_demo.nes + .pwp PWIDE DEMO in a subfolder, its package in the same subfolder under Saves
  optional-negative-tests/Assets/ and Saves/  (copy only if you want them; each must show the normal picture)
    neg_bad_crc.nes + .pwp         its own package with one byte changed (the core's CRC check refuses it)
    neg_wrong_game.nes + .pwp      PWIDE ROOMS's package under another game's name (the identity check refuses it)
    neg_truncated.nes + .pwp       its own package cut in half (refused)

usage: make_kit.py OUT       (writes OUT/kit/... and OUT/<zip>)"""
import copy, hashlib, json, os, shutil, subprocess, sys, zipfile

R = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, R)
sys.path.insert(0, os.path.join(R, "tests", "rooms"))
sys.path.insert(0, os.path.join(R, "tests", "demo"))
import build_rooms  # noqa: E402
from tools.pwnes import make, nes  # noqa: E402

ZIPNAME = "PocketWIDE-NES-beta3-SD-test-kit_2026-12-23.zip"
# beta3: slot 13 has parameters 0xC, so the Pocket looks for a package in /Saves/pocketwide_nes/common, in the
# same subfolders as the ROM under /Assets/pocketwide_nes/common, named after the ROM
PKGDIR = "Saves/pocketwide_nes/common"
ROMDIR = "Assets/pocketwide_nes/common"
SUB = "Homebrew"            # one game in a subfolder, to show the package follows it


def titled(title):
    s = copy.deepcopy(build_rooms.DEFAULT)
    s["areas"][0]["rooms"][0][1][0] = ["text", 2, 6, title]
    return s


def rooms_variant(work, name, title):
    d = os.path.join(work, name)
    build_rooms.build(d, titled(title) if title else build_rooms.DEFAULT)
    return d


def facts_for(d, base):
    """the committed facts with this build's identity and table size (for the kit's own fixtures)"""
    f = json.load(open(base))
    lay = json.load(open(os.path.join(d, "layout.json")))
    f["rom"]["sha256"] = nes.parse_file(os.path.join(d, "pwide_rooms.nes")).sha256
    f["map"]["metatiles"]["count"] = lay["metatiles"]
    return f


def build_pkg(facts, rom, out, name):
    fp = os.path.join(out, name + ".facts.json")
    json.dump(facts, open(fp, "w"), indent=1)
    shutil.copy(rom, os.path.join(out, name + ".nes"))
    rep = make.make(fp, os.path.join(out, name + ".nes"), out)
    if not rep.get("ok"):
        raise SystemExit("make refused %s: %s" % (name, rep.get("problems")))
    return os.path.join(out, name + ".pwp")


def render(d, area, path):
    """the wide strip this area should show, drawn from the ROM build's expected map, art and palette"""
    from PIL import Image
    src_r = open(os.path.join(R, "tests", "demo", "render_demo.py")).read()     # its NES palette table (no import:
    a = src_r.index("PAL = [")                                                  # render_demo.py runs on import)
    PAL = [int(x, 0) for x in src_r[a + 7:src_r.index("]", a)].replace("\n", "").split(",") if x.strip()]
    rgb = lambda c: ((PAL[c & 63] >> 16) & 255, (PAL[c & 63] >> 8) & 255, PAL[c & 63] & 255)
    import struct
    rom = open(os.path.join(d, "pwide_rooms.nes"), "rb").read()
    chr_ = rom[16:16 + 0x2000]
    src = open(os.path.join(R, "tests", "rooms", "rooms.s")).read()
    pal = []
    for l in src[src.index("palettes:"):].splitlines()[1:5]:
        pal += [int(x.strip().lstrip("$"), 16) for x in l.replace(".byte", "").split(",")]
    exp = open(os.path.join(d, "expected_area%d.bin" % area), "rb").read()
    w = json.load(open(os.path.join(d, "layout.json")))["areas"][area]["width_tiles"]
    img = Image.new("RGB", (w * 8, 240))
    px = img.load()
    for ty in range(30):
        for tx in range(w):
            v = struct.unpack_from("<H", exp, 2 * (ty * 256 + tx))[0]
            t, p = v & 0xFF, v >> 8
            for y in range(8):
                lo, hi = chr_[t * 16 + y], chr_[t * 16 + 8 + y]
                for x in range(8):
                    c = (lo >> (7 - x) & 1) | ((hi >> (7 - x) & 1) << 1)
                    col = pal[area * 32 + (p * 4 + c if c else 0)]
                    px[tx * 8 + x, ty * 8 + y] = rgb(col)
    img.save(path)


README = """PocketWIDE NES beta3 SD test kit
===============================

For the beta3 core, Interface2037.PocketWIDENES_3.0.0-beta3_2026-12-23.zip (built Dec 23, 2026 from commit 3bb7796).
The core is not in this kit. Everything here is original homebrew (no game data). Nothing here has run on a Pocket yet.

What changed since the Phase 2 kit: the packages now go in Saves/pocketwide_nes/common (the Pocket looks there
with the package slot set to 0xC, as your debug logs showed), in the same subfolders as the ROM. And the core now
holds a game without a built-in wide view for a moment until its package is running, so PWIDE ROOMS goes wide.

Five-minute test
----------------
1. Back up (1 minute): copy Assets/pocketwide_nes/, Saves/pocketwide_nes/ and
   Settings/Interface2037.PocketWIDENES/ from the card to your PC, if they exist.
2. Install: copy this kit's Assets and Saves folders to the root of the card, merging. It adds 4 ROMs and 2
   packages (list below) and replaces no file of yours. Your saves in Saves/pocketwide_nes/common stay as they are.
3. PWIDE ROOMS from power-on (the start-order fix): open PocketWIDE NES, load pwide_rooms.nes. Expect a black
   screen for well under a second, then "* PACKAGE LOADED *" above the game and the meadow continuing left and
   right (pictures/expected-meadow.png) right from the first room. Walk right through the door: CAVERN, wide too.
4. Same-ROM swap (the stale-package fix): Load Cartridge, pwide_rooms_same_bytes.nes. It is the very same ROM
   bytes with no package of its own. Expect the plain NES picture: no banner, no wide view. Then load
   pwide_rooms.nes again: wide again.
5. Subfolder: load Homebrew/pwide_demo.nes. Expect the banner and the wide view (its package is in
   Saves/pocketwide_nes/common/Homebrew).
6. No package: load pwide_rooms_normal.nes. Expect the plain picture at once (no wait): its first room says
   NORMAL VIEW.
7. Resume and sleep: in pwide_rooms walk a few rooms, sleep the Pocket, wake it: same room, wide. Quit to the menu,
   open the core again with pwide_rooms: the resume brings you back to that room, wide.
8. Your own games: Blaster Master and Metroid as usual. They must look and resume exactly as in 2.0.

If something goes wrong
-----------------------
- No banner on pwide_rooms: check Saves/pocketwide_nes/common/pwide_rooms.pwp is there. If it is, please send the
  Pocket's debug log for that load.
- Banner but no wide view: the start-order fix didn't work on the device: please report it with the debug log.
- A black screen longer than about 5 seconds before any game: please report it (the core's hold has a 5 s limit).
- On beta2 (with slot 13 edited to 0xC) step 3 stays narrow and step 4 still shows the old wide view: those are the
  two beta2 bugs this build fixes, not a kit problem.

Roll back
---------
Delete what the kit added: Assets/pocketwide_nes/common/pwide_rooms.nes, pwide_rooms_same_bytes.nes,
pwide_rooms_normal.nes, Assets/pocketwide_nes/common/Homebrew/pwide_demo.nes, and
Saves/pocketwide_nes/common/pwide_rooms.pwp, Saves/pocketwide_nes/common/Homebrew/pwide_demo.pwp (and any neg_
files and any resume files these games made). Or copy your backup folders back.

Optional negative tests
-----------------------
Copy optional-negative-tests/Assets and optional-negative-tests/Saves to the card the same way and load each neg_
file. Every one must give the plain picture with no banner (its package is refused). Delete them after.

Please report
-------------
- Steps 3 to 8: as expected or not, handheld and docked.
- About how long the black screen lasts before PWIDE ROOMS starts.
- Any wrong tiles, seams or flicker, and where (room labels MEADOW 1-6, CAVERN 1-4).
"""


def main(out):
    out = os.path.abspath(out)
    work = os.path.join(out, "work")
    kit = os.path.join(out, "kit")
    shutil.rmtree(kit, ignore_errors=True)
    shutil.rmtree(work, ignore_errors=True)
    for p in (ROMDIR, PKGDIR, ROMDIR + "/" + SUB, PKGDIR + "/" + SUB, "optional-negative-tests/" + ROMDIR,
              "optional-negative-tests/" + PKGDIR, "pictures"):
        os.makedirs(os.path.join(kit, p), exist_ok=True)
    base = os.path.join(R, "tests", "rooms", "pwide_rooms.facts.json")
    # the main game: the committed facts, unchanged
    d = rooms_variant(work, "rooms", None)
    rep = make.make(base, os.path.join(d, "pwide_rooms.nes"), d)
    if not rep.get("ok"):
        raise SystemExit("make refused PWIDE ROOMS: %s" % rep["problems"])
    shutil.copy(os.path.join(d, "pwide_rooms.nes"), os.path.join(kit, ROMDIR))
    shutil.copy(os.path.join(d, "pwide_rooms.pwp"), os.path.join(kit, PKGDIR))
    shutil.copy(os.path.join(d, "pwide_rooms.nes"), os.path.join(kit, ROMDIR, "pwide_rooms_same_bytes.nes"))   # no package
    render(d, 0, os.path.join(kit, "pictures", "expected-meadow.png"))
    render(d, 1, os.path.join(kit, "pictures", "expected-cavern.png"))
    dn = rooms_variant(work, "normal", "NORMAL VIEW")
    shutil.copy(os.path.join(dn, "pwide_rooms.nes"), os.path.join(kit, ROMDIR, "pwide_rooms_normal.nes"))
    # PWIDE DEMO, its package from its facts
    dd = os.path.join(work, "demo")
    subprocess.run([sys.executable, "-B", os.path.join(R, "tests", "demo", "build_demo.py"), dd], check=True, capture_output=True)
    rep = make.make(os.path.join(R, "tests", "demo", "pwide_demo.facts.json"), os.path.join(dd, "pwide_demo.nes"), dd)
    if not rep.get("ok"):
        raise SystemExit("make refused PWIDE DEMO: %s" % rep["problems"])
    shutil.copy(os.path.join(dd, "pwide_demo.nes"), os.path.join(kit, ROMDIR, SUB))
    shutil.copy(os.path.join(dd, "pwide_demo.pwp"), os.path.join(kit, PKGDIR, SUB))
    # negatives, each its own ROM bytes
    nr, npk = os.path.join(kit, "optional-negative-tests", ROMDIR), os.path.join(kit, "optional-negative-tests", PKGDIR)
    dv = rooms_variant(work, "neg_bad_crc", "NEG BAD CRC")
    p = bytearray(open(build_pkg(facts_for(dv, base), os.path.join(dv, "pwide_rooms.nes"), dv, "neg_bad_crc"), "rb").read())
    from tools.pwnes import package
    h = package.parse(bytes(p))["header"]
    p[h["code_off"] + 100] ^= 0x01                      # one code byte; the CRC in the header still says the old value
    open(os.path.join(npk, "neg_bad_crc.pwp"), "wb").write(p)
    shutil.copy(os.path.join(dv, "neg_bad_crc.nes"), nr)
    dv = rooms_variant(work, "neg_wrong_game", "NEG WRONG GAME")
    shutil.copy(os.path.join(dv, "pwide_rooms.nes"), os.path.join(nr, "neg_wrong_game.nes"))
    shutil.copy(os.path.join(d, "pwide_rooms.pwp"), os.path.join(npk, "neg_wrong_game.pwp"))
    dv = rooms_variant(work, "neg_truncated", "NEG TRUNCATED")
    p = open(build_pkg(facts_for(dv, base), os.path.join(dv, "pwide_rooms.nes"), dv, "neg_truncated"), "rb").read()
    open(os.path.join(npk, "neg_truncated.pwp"), "wb").write(p[:len(p) // 2])
    shutil.copy(os.path.join(dv, "neg_truncated.nes"), nr)
    open(os.path.join(kit, "README.txt"), "w").write(README)
    sums = []
    for root, _, files in os.walk(kit):
        for f in sorted(files):
            fp = os.path.join(root, f)
            sums.append("%s  %s" % (hashlib.sha256(open(fp, "rb").read()).hexdigest(), os.path.relpath(fp, kit)))
    open(os.path.join(kit, "SHA256SUMS.txt"), "w").write("\n".join(sorted(sums, key=lambda s: s[66:])) + "\n")
    z = os.path.join(out, ZIPNAME)
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as zf:
        for root, _, files in os.walk(kit):
            for f in sorted(files):
                fp = os.path.join(root, f)
                zf.write(fp, os.path.relpath(fp, kit))
    print("%s: %d bytes, sha256 %s" % (z, os.path.getsize(z), hashlib.sha256(open(z, "rb").read()).hexdigest()))


if __name__ == "__main__":
    main(sys.argv[1])
