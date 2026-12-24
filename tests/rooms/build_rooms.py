#!/usr/bin/env python3
"""Builds PWIDE ROOMS: an original UxROM homebrew (rooms.s, assembled by tests/demo/asm6502.py) with its art,
metatiles, rooms and two areas, all drawn here. Nothing comes from a commercial game.

usage: build_rooms.py OUTDIR [--variant NAME]
writes pwide_rooms.nes, expected_area0.bin and expected_area1.bin (the wide-view tile map each area should give,
as 256 x 256 little-endian palette<<8 | tile), rooms.txt (the areas as text) and layout.json.
--variant builds a held-out level set from variants/NAME.json (other rooms, other order, same engine)."""
import json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "demo"))
from asm6502 import assemble  # noqa: E402
from build_demo import FONT, tile, tile2  # noqa: E402

PRG_BANKS = 4
DEFS_PRG, ROOMS_PRG = 0x4000, 0x4400           # bank 1 ($8000, $8400)
AREA_PRG = {0: 0x7000, 1: 0x8000}              # bank 1 $B000, bank 2 $8000 (rooms.s AREA0 / AREA1)
RW, RH = 16, 15                                # metatiles per room

# background tiles (CHR RAM $0000)
T = dict(blank=0, cloud=1, grass=2, dirt=3, stone=4, brick=5, crown=6, trunk=7, water=8, door=9, flag=10,
         pole=11, crystal=12, spike=13, wall=14, star=15, arrow=16, waves=17)


def chr_ram():
    c = bytearray(8192)
    def put(i, d): c[i * 16:i * 16 + 16] = d
    put(T["cloud"], tile2(['00000000', '00111100', '01122110', '11222211', '12222221', '11222211', '01111110', '00000000']))
    put(T["grass"], tile2(['12121212', '22222222', '22222222', '33333333', '33333333', '33133333', '33333333', '33333313']))
    put(T["dirt"], tile2(['33333333', '33313333', '33333333', '33333331', '33333333', '31333333', '33333333', '33333133']))
    put(T["stone"], tile2(['22222221', '23222221', '22222221', '22222321', '22222221', '22322221', '22222221', '11111111']))
    put(T["brick"], tile2(['33333331', '33333331', '33333331', '11111111', '33313333', '33313333', '33313333', '11111111']))
    put(T["crown"], tile2(['00122100', '01222210', '12212221', '12222221', '22221222', '12222221', '01222210', '00111100']))
    put(T["trunk"], tile2(['00333300', '00333300', '00331300', '00333300', '00333300', '00313300', '00333300', '00333300']))
    put(T["water"], tile2(['11111111', '11121111', '11111111', '11111121', '11111111', '12111111', '11111111', '11111111']))
    put(T["waves"], tile2(['00000000', '02200220', '22222222', '11111111', '11111111', '11121111', '11111111', '11111111']))
    put(T["door"], tile2(['11111111', '12222221', '12333321', '12322321', '12322321', '12322321', '12333321', '12222221']))
    put(T["flag"], tile2(['22222220', '22222200', '22222000', '22220000', '22222000', '22222200', '00000000', '00000000']))
    put(T["pole"], tile2(['00033000'] * 8))
    put(T["crystal"], tile2(['00030000', '00333000', '00323000', '03222300', '03222300', '32222230', '32211230', '33333330']))
    put(T["spike"], tile2(['22222222', '22222222', '02222220', '02222220', '00222200', '00222200', '00022000', '00022000']))
    put(T["wall"], tile2(['21222212', '22222222', '22212222', '12222221', '22222222', '22122222', '22222212', '22222222']))
    put(T["star"], tile2(['00030000', '00030000', '03333300', '00333000', '00303000', '03000300', '00000000', '00000000']))
    put(T["arrow"], tile2(['00000000', '00003000', '00003300', '33333330', '33333333', '33333330', '00003300', '00003000']))
    for ch, hx in FONT.items():
        put(ord(ch), tile(bytes.fromhex(hx), 3))
    spr = [tile2(['00011100', '00111110', '00133310', '00133330', '00033300', '00222200', '02222220', '32222223']),
           tile2(['00000000'] * 8),
           tile2(['30222203', '00222200', '00222200', '00200200', '00200200', '01100110', '11100111', '00000000']),
           tile2(['00000000'] * 8)]
    for i, d in enumerate(spr):
        c[0x1000 + i * 16:0x1000 + i * 16 + 16] = d
    return bytes(c)


class Metatiles:
    """the definition table: name -> index; text metatiles hold two characters on their top row"""
    def __init__(self):
        self.defs, self.ix = [], {}
        for name, tl, tr, bl, br, pal in (
                ("sky", 0, 0, 0, 0, 0), ("cloud", 0, 0, T["cloud"], T["cloud"], 0),
                ("grass", T["grass"], T["grass"], T["dirt"], T["dirt"], 1), ("dirt", T["dirt"], T["dirt"], T["dirt"], T["dirt"], 1),
                ("stone", T["stone"], T["stone"], T["stone"], T["stone"], 2), ("brick", T["brick"], T["brick"], T["brick"], T["brick"], 2),
                ("crown", T["crown"], T["crown"], T["crown"], T["crown"], 1), ("trunk", 0, T["trunk"], 0, T["trunk"], 1),
                ("water", T["water"], T["water"], T["water"], T["water"], 0), ("waves", T["waves"], T["waves"], T["water"], T["water"], 0),
                ("door", T["door"], T["door"], T["door"], T["door"], 3), ("flag", T["pole"], T["flag"], T["pole"], 0, 3),
                ("pole", T["pole"], 0, T["pole"], 0, 3), ("crystal", 0, T["crystal"], T["crystal"], T["crystal"], 3),
                ("spike", T["wall"], T["wall"], T["spike"], T["spike"], 2), ("wall", T["wall"], T["wall"], T["wall"], T["wall"], 2),
                ("star", 0, T["star"], 0, 0, 3), ("arrow", T["arrow"], T["arrow"], 0, 0, 0)):
            self.add(name, (tl, tr, bl, br, pal))

    def add(self, name, d):
        if name not in self.ix:
            self.ix[name] = len(self.defs)
            self.defs.append(d)
        return self.ix[name]

    def text(self, s):
        s = s + (" " if len(s) % 2 else "")
        return [self.add("t" + s[i:i + 2], (ord(s[i]), ord(s[i + 1]), 0, 0, 0)) for i in range(0, len(s), 2)]

    def blob(self):
        return b"".join(bytes(d) + bytes(3) for d in self.defs)


def room(mt, kind, label, feats):
    """one 16 x 15 room: kind meadow or cavern, a label on row 3, features from the list"""
    r = [[mt.ix["sky"]] * RW for _ in range(RH)]
    if kind == "meadow":
        for x in range(RW):
            r[12][x], r[13][x], r[14][x] = mt.ix["grass"], mt.ix["dirt"], mt.ix["stone"]
    else:
        for x in range(RW):
            r[0][x], r[1][x] = mt.ix["wall"], mt.ix["wall"]
            r[2][x] = mt.ix["spike"] if x % 3 else mt.ix["wall"]
            r[12][x], r[13][x], r[14][x] = mt.ix["stone"], mt.ix["wall"], mt.ix["stone"]
    def at(x, y, n): r[y][x] = mt.ix[n]
    def text(x, y, s):
        for i, m in enumerate(mt.text(s)): r[y][x + i] = m
    text(2, 4 if kind == "cavern" else 3, label)
    for f in feats:
        k = f[0]
        if k == "clouds":
            for x, y in f[1]: at(x, y, "cloud"); at(x + 1, y, "cloud")
        elif k == "tree":
            x = f[1]
            for y in (7, 8): at(x - 1, y, "crown"); at(x, y, "crown"); at(x + 1, y, "crown")
            at(x, 6, "crown")
            for y in (9, 10, 11): at(x, y, "trunk")
        elif k == "flag":
            x = f[1]; at(x, 7, "flag")
            for y in range(8, 12): at(x, y, "pole")
        elif k == "pyramid":
            x0, h = f[1], f[2]
            for s in range(h):
                for x in range(x0 + s, x0 + 2 * h - 1 - s):
                    at(x, 11 - s, "brick")
        elif k == "pond":
            for x in range(f[1], f[2]):
                at(x, 12, "waves"); at(x, 13, "water")
        elif k == "lake":
            for x in range(f[1], f[2]):
                at(x, 11, "waves"); at(x, 12, "water"); at(x, 13, "water")
        elif k == "tower":
            x = f[1]
            for y in range(5, 12): at(x, y, "stone"); at(x + 1, y, "stone")
            at(x, 4, "star")
        elif k == "door":
            x = f[1]; at(x, 10, "door"); at(x, 11, "door"); at(x - 2, 9, "arrow")
        elif k == "text":
            text(f[1], f[2], f[3])
        elif k == "crystals":
            for x, y in f[1]: at(x, y, "crystal")
        elif k == "pillar":
            for y in range(3, 12): at(f[1], y, "brick")
        elif k == "stars":
            for x, y in f[1]: at(x, y, "star")
    return r


# the controller script make_rooms.sh plays: [frames, buttons] (bit 0 Right, 1 Left, 2 Down, 3 Up, 6 B)
# 60 idle, Right+B through MEADOW to its door, Right into CAVERN, Left, Up, Down, then idle (he paces on his own)
PADS = [[60, 0], [375, 65], [150, 1], [80, 2], [20, 8], [20, 4], [405, 0]]

DEFAULT = {
    "title": "PWIDE ROOMS",
    "pads": PADS,
    "areas": [
        {"name": "MEADOW", "kind": "meadow", "rooms": [
            ["MEADOW 1", [["text", 2, 6, "PWIDE ROOMS"], ["flag", 1], ["clouds", [[9, 1], [12, 2]]], ["tree", 11]]],
            ["MEADOW 2", [["pyramid", 4, 4], ["clouds", [[1, 1], [12, 1]]]]],
            ["MEADOW 3", [["pond", 4, 12], ["clouds", [[6, 2]]], ["tree", 14]]],
            ["MEADOW 4", [["tower", 7], ["stars", [[2, 8], [12, 7]]]]],
            ["MEADOW 5", [["tree", 3], ["tree", 8], ["tree", 13]]],
            ["MEADOW 6", [["text", 3, 6, "TO CAVERN"], ["door", 14], ["clouds", [[1, 1]]]]]]},
        {"name": "CAVERN", "kind": "cavern", "rooms": [
            ["CAVERN 1", [["crystals", [[4, 11], [5, 11], [9, 11], [12, 11]]]]],
            ["CAVERN 2", [["pillar", 4], ["pillar", 11]]],
            ["CAVERN 3", [["lake", 3, 13], ["crystals", [[14, 11]]]]],
            ["CAVERN 4", [["text", 3, 7, "TO MEADOW"], ["door", 14]]]]}]}


def build(out, spec=DEFAULT):
    os.makedirs(out, exist_ok=True)
    mem, syms = assemble(open(os.path.join(HERE, "rooms.s")).read())
    for name, want in (("DEFS", 0x8000 + DEFS_PRG - 0x4000), ("ROOMS", 0x8000 + ROOMS_PRG - 0x4000),
                       ("AREA0", 0x8000 + AREA_PRG[0] - 0x4000), ("AREA1", 0x8000 + AREA_PRG[1] - 0x8000)):
        if syms[name] != want:
            raise SystemExit("%s in rooms.s is $%04X, the layout here says $%04X" % (name, syms[name], want))
    prg = bytearray([0xFF] * (PRG_BANKS * 0x4000))
    for a, v in mem.items():
        prg[(PRG_BANKS - 1) * 0x4000 + a - 0xC000] = v
    chr_data = chr_ram()
    prg[0:0x2000] = chr_data
    mt = Metatiles()
    rooms, grids = [], []
    for ar in spec["areas"]:
        g = []
        for label, feats in ar["rooms"]:
            g.append(len(rooms))
            rooms.append(room(mt, ar["kind"], label, feats))
        grids.append(g)
    if len(mt.defs) > 128:
        raise SystemExit("%d metatiles: the table has room for 128" % len(mt.defs))
    if len(rooms) * 240 > AREA_PRG[0] - ROOMS_PRG:
        raise SystemExit("rooms run into area 0's header")
    defs = mt.blob()
    prg[DEFS_PRG:DEFS_PRG + len(defs)] = defs
    for i, r in enumerate(rooms):
        prg[ROOMS_PRG + i * 240:ROOMS_PRG + i * 240 + 240] = bytes(v for row in r for v in row)
    for a, g in enumerate(grids):
        if not 1 <= len(g) <= 7:
            raise SystemExit("an area has 1 to 7 rooms (rooms.s keeps the width in tiles in one byte)")
        prg[AREA_PRG[a]:AREA_PRG[a] + 1 + len(g)] = bytes([len(g)] + g)
    hdr = b"NES\x1a" + bytes([PRG_BANKS, 0, 0x21, 0x00]) + bytes(8)     # mapper 2, vertical mirroring, CHR RAM
    rom = hdr + bytes(prg)
    open(os.path.join(out, "pwide_rooms.nes"), "wb").write(rom)
    txt = []
    for a, g in enumerate(grids):
        W, H = len(g) * RW * 2, RH * 2
        exp = bytearray(65536 * 2)
        for gx, ri in enumerate(g):
            for my in range(RH):
                for mx in range(RW):
                    tl, tr, bl, br, pal = mt.defs[rooms[ri][my][mx]]
                    x, y = gx * 32 + mx * 2, my * 2
                    for dx, dy, t in ((0, 0, tl), (1, 0, tr), (0, 1, bl), (1, 1, br)):
                        struct.pack_into("<H", exp, 2 * ((y + dy) * 256 + x + dx), pal << 8 | t)
        open(os.path.join(out, "expected_area%d.bin" % a), "wb").write(exp)
        txt.append("area %d %s: %d rooms, %d x %d tiles" % (a, spec["areas"][a]["name"], len(g), W, H))
        for y in range(H):
            row = ""
            for x in range(W):
                v = struct.unpack_from("<H", exp, 2 * (y * 256 + x))[0] & 0xFF
                row += chr(v) if 32 < v < 91 else " " if v == 0 else "~=#%B@|w+D>Fl*^W*-"[v] if v < 18 else "?"
            txt.append(row)
    open(os.path.join(out, "rooms.txt"), "w").write("\n".join(txt) + "\n")
    lay = {"defs_prg": DEFS_PRG, "metatiles": len(mt.defs), "rooms_prg": ROOMS_PRG, "rooms": len(rooms),
           "areas": [{"prg": AREA_PRG[a], "grid_prg": AREA_PRG[a] + 1, "rooms": g, "width_tiles": len(g) * 32}
                     for a, g in enumerate(grids)], "code_bytes": len(mem), "pads": spec.get("pads", PADS),
           "frames": sum(n for n, b in spec.get("pads", PADS))}
    open(os.path.join(out, "layout.json"), "w").write(json.dumps(lay, indent=1) + "\n")
    import hashlib
    print("rom %d bytes, sha256 %s, %d metatiles, %d rooms, code %d bytes" % (
        len(rom), hashlib.sha256(bytes(prg)).hexdigest(), len(mt.defs), len(rooms), len(mem)))
    return rom


if __name__ == "__main__":
    spec = DEFAULT
    if "--variant" in sys.argv:
        spec = json.load(open(os.path.join(HERE, "variants", sys.argv[sys.argv.index("--variant") + 1] + ".json")))
    build(sys.argv[1], spec)
