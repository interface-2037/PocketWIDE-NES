#!/usr/bin/env python3
"""Builds the PWIDE DEMO: an original NES homebrew (tests/demo/demo.s, assembled by asm6502.py), its CHR art and
world map, the ROM image, the package profile and the expected wide-view tile map. All art and data here are
original and generated; nothing comes from a commercial game.

usage: build_demo.py OUTDIR       writes pwide_demo.nes, profile.json (with its SHA-256), expected_tmap.bin, map.txt"""
import json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from asm6502 import assemble  # noqa: E402

W, H = 128, 30
MAP_PRG = 0x4000          # PRG offset of the "PWDM" header (CPU $C000)

# background tiles
T_SKY, T_CLOUD_L, T_CLOUD_M, T_CLOUD_R = 0x00, 0x01, 0x02, 0x03
T_HILL, T_HILL_L, T_HILL_R, T_HILLTOP = 0x04, 0x05, 0x06, 0x07
T_GRASS, T_DIRT, T_BRICK, T_TOWER, T_TOWER_TOP = 0x08, 0x09, 0x0A, 0x0B, 0x0C
T_C1, T_C2, T_C3, T_FLAGPOLE, T_FLAG, T_STAR = 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12

FONT = {  # 8 rows, bit 7 = leftmost pixel
    '0': '3C666E76663C0000', '1': '1838181818180000', '2': '3C660C18307E0000', '3': '3C660C06663C0000',
    '4': '0C1C2C4C7E0C0000', '5': '7E607C06663C0000', '6': '3C607C66663C0000', '7': '7E060C1818180000',
    '8': '3C663C66663C0000', '9': '3C663E06063C0000', 'A': '183C667E66660000', 'B': '7C667C66667C0000',
    'C': '3C666060663C0000', 'D': '786C66666C780000', 'E': '7E607C60607E0000', 'F': '7E607C6060600000',
    'G': '3C60606E663E0000', 'H': '66667E6666660000', 'I': '3C18181818 3C0000'.replace(' ', ''),
    'J': '1E0C0C0C6C380000', 'K': '666C78786C660000', 'L': '60606060607E0000', 'M': '63777F6B63630000',
    'N': '66767E6E66660000', 'O': '3C666666663C0000', 'P': '7C66667C60600000', 'Q': '3C66666A6C360000',
    'R': '7C66667C6C660000', 'S': '3C603C06063C0000', 'T': '7E18181818180000', 'U': '6666666666 3C0000'.replace(' ', ''),
    'V': '66666666 3C180000'.replace(' ', ''), 'W': '6363636B7F360000', 'X': '66663C3C66660000',
    'Y': '6666 3C1818180000'.replace(' ', ''), 'Z': '7E0C1830607E0000', '-': '00007E0000000000',
    '!': '1818181800180000', '.': '0000000000180000', ' ': '0000000000000000',
}


def tile(rows, color):
    """rows: 8 bytes of a 1-bit picture; color 0-3 -> 16 bytes of 2-bit planes"""
    lo = bytes(r if color & 1 else 0 for r in rows)
    hi = bytes(r if color & 2 else 0 for r in rows)
    return lo + hi


def tile2(pix):
    """pix: 8 strings of 8 chars '0'-'3'"""
    lo, hi = bytearray(8), bytearray(8)
    for y, row in enumerate(pix):
        for x, ch in enumerate(row):
            c = int(ch)
            if c & 1: lo[y] |= 0x80 >> x
            if c & 2: hi[y] |= 0x80 >> x
    return bytes(lo + hi)


def chr_rom():
    c = bytearray(8192)
    def put(i, data): c[i * 16:i * 16 + 16] = data
    put(T_SKY, bytes(16))
    put(T_CLOUD_L, tile2(['00000000', '00000111', '00011111', '00111111', '01111111', '11111111', '01111111', '00000000']))
    put(T_CLOUD_M, tile2(['00111100', '11111111', '11111111', '11111111', '11111111', '11111111', '11111111', '00000000']))
    put(T_CLOUD_R, tile2(['00000000', '11100000', '11111000', '11111100', '11111110', '11111111', '11111110', '00000000']))
    put(T_HILL, tile2(['11111111', '11121111', '11111111', '11111121', '11111111', '12111111', '11111111', '11111111']))
    put(T_HILL_L, tile2(['00000001', '00000011', '00000111', '00001111', '00011111', '00111111', '01111111', '11111111']))
    put(T_HILL_R, tile2(['10000000', '11000000', '11100000', '11110000', '11111000', '11111100', '11111110', '11111111']))
    put(T_HILLTOP, tile2(['00000000', '00000000', '00011000', '00122100', '01222210', '12222221', '11111111', '11111111']))
    put(T_GRASS, tile2(['11111111', '11111111', '22222222', '22222222', '22232222', '22222222', '22222322', '22222222']))
    put(T_DIRT, tile2(['22222222', '22322222', '22222222', '22222232', '22222222', '23222222', '22222222', '22222222']))
    put(T_BRICK, tile2(['11111113', '11111113', '11111113', '33333333', '11131111', '11131111', '11131111', '33333333']))
    put(T_TOWER, tile2(['31222213', '31222213', '31222213', '33333333', '31222213', '31222213', '31222213', '33333333']))
    put(T_TOWER_TOP, tile2(['31300313', '31300313', '31333313', '31222213', '31222213', '31222213', '31222213', '33333333']))
    put(T_C1, tile2(['11111111'] * 8))
    put(T_C2, tile2(['22222222'] * 8))
    put(T_C3, tile2(['33333333'] * 8))
    put(T_FLAGPOLE, tile2(['00033000'] * 8))
    put(T_FLAG, tile2(['00031111', '00031111', '00031112', '00031111', '00031111', '00030000', '00030000', '00030000']))
    put(T_STAR, tile2(['00010000', '00010000', '01111100', '00111000', '00101000', '01000100', '00000000', '00000000']))
    for ch, hx in FONT.items():
        put(ord(ch), tile(bytes.fromhex(hx), 3))
    # sprites at $1000: the walker, 16 x 16 (colors 1 black, 2 red, 3 skin)
    spr = [tile2(['00011100', '00111110', '00133310', '00133330', '00033300', '00222200', '02222220', '32222223']),
           tile2(['00000000', '00000000', '00000000', '00000000', '00000000', '00000000', '00000000', '00000000']),
           tile2(['30222203', '00222200', '00222200', '00200200', '00200200', '01100110', '11100111', '00000000']),
           tile2(['00000000'] * 8)]
    for i, d in enumerate(spr):
        c[0x1000 + i * 16:0x1000 + i * 16 + 16] = d
    return bytes(c)


def band_palette(y):
    """the palette each tile row uses (the game's attribute table): sky 0, features 3, hills 1, ground 2"""
    return 0 if y < 8 else 3 if y < 16 else 1 if y < 20 else 2


def world():
    m = [[T_SKY] * W for _ in range(H)]
    def text(x, y, s):
        for i, ch in enumerate(s):
            if 0 <= x + i < W: m[y][x + i] = ord(ch)
    # clouds
    for cx, cy in ((6, 2), (22, 4), (41, 1), (58, 3), (77, 2), (95, 4), (113, 1)):
        m[cy][cx], m[cy][cx + 1], m[cy][cx + 2], m[cy][cx + 3] = T_CLOUD_L, T_CLOUD_M, T_CLOUD_M, T_CLOUD_R
    # screen labels in the sky
    for s in range(4):
        text(s * 32 + 11, 6, "SCREEN %d" % (s + 1))
    # big block letters P W I D E in the feature band (rows 9-14), colors 1 and 2 alternating
    glyphs = {'P': ["1110", "1001", "1110", "1000", "1000", "1000"], 'W': ["10001", "10001", "10101", "10101", "11011", "10001"],
              'I': ["111", "010", "010", "010", "010", "111"], 'D': ["1110", "1001", "1001", "1001", "1001", "1110"],
              'E': ["1111", "1000", "1110", "1000", "1000", "1111"]}
    x = 36
    for k, g in enumerate("PWIDE"):
        for gy, row in enumerate(glyphs[g]):
            for gx, b in enumerate(row):
                if b == '1': m[9 + gy][x + gx] = T_C1 if k % 2 == 0 else T_C2
        x += len(glyphs[g][0]) + 2
    # stars in the feature band elsewhere, flags at the world's two ends
    for sx in (4, 12, 20, 28, 70, 78, 86, 100, 108, 120):
        m[11][sx] = T_STAR
    for fx in (2, 125):
        for fy in range(10, 20):
            m[fy][fx] = T_FLAGPOLE
        m[10][fx + 1 if fx == 2 else fx - 1] = T_FLAG
    # towers, top in the sky band, body down to the ground
    for tx in (24, 68, 92, 118):
        m[5][tx] = T_TOWER_TOP
        for ty in range(6, 20):
            m[ty][tx] = T_TOWER
    # hills (rows 16-19)
    for hx in range(0, W, 12):
        for k, ht in enumerate((1, 2, 3, 3, 2, 1)):
            x = hx + 3 + k
            if x >= W: break
            for d in range(ht):
                y = 19 - d
                if m[y][x] == T_SKY: m[y][x] = T_HILL
            top = 19 - ht
            if m[top][x] == T_SKY: m[top][x] = T_HILL_L if k < 3 else T_HILL_R
    # ground: grass on row 20, dirt below, brick strips, column numbers every 16 columns on row 24
    for x in range(W):
        m[20][x] = T_GRASS
        for y in range(21, H):
            m[y][x] = T_DIRT
        if (x // 8) % 3 == 1:
            m[27][x] = T_BRICK
    for x in range(0, W, 16):
        text(x + 1, 24, "%03d" % x)
    text(56, 22, "PWIDE DEMO")
    return m


def build(out):
    os.makedirs(out, exist_ok=True)
    src = open(os.path.join(HERE, "demo.s")).read()
    mem, syms = assemble(src)
    prg = bytearray([0xFF] * 0x8000)
    for a, v in mem.items():
        prg[a - 0x8000] = v
    code_end = max(a for a in mem if a < 0xC000) - 0x8000
    if code_end >= MAP_PRG:
        raise SystemExit("code runs into the map")
    m = world()
    blob = bytearray(b"PWDM" + bytes([W, H]))
    for x in range(W):
        blob += bytes(m[y][x] for y in range(H))
    prg[MAP_PRG:MAP_PRG + len(blob)] = blob
    if syms["MAPDATA"] != 0x8000 + MAP_PRG + 6:
        raise SystemExit("MAPDATA in demo.s doesn't match the map's place")
    hdr = b"NES\x1a" + bytes([2, 1, 0x01, 0x00]) + bytes(8)        # NROM-256, vertical mirroring, iNES
    rom = hdr + bytes(prg) + chr_rom()
    open(os.path.join(out, "pwide_demo.nes"), "wb").write(rom)
    exp = bytearray(65536 * 2)
    for y in range(H):
        for x in range(W):
            struct.pack_into("<H", exp, 2 * (y * 256 + x), band_palette(y) << 8 | m[y][x])
    open(os.path.join(out, "expected_tmap.bin"), "wb").write(exp)
    open(os.path.join(out, "map.txt"), "w").write("\n".join("".join(chr(c) if 32 <= c < 91 else ".(=)#/\\^_~BTt123|F*"[c] if c < 19 else '?' for c in row) for row in m) + "\n")
    import hashlib
    prof = json.load(open(os.path.join(HERE, "profile.json")))
    prof["identity"]["sha256"] = [hashlib.sha256(bytes(prg) + chr_rom()).hexdigest()]
    open(os.path.join(out, "profile.json"), "w").write(json.dumps(prof, indent=2) + "\n")
    print("code %d bytes, map %d bytes, rom %d bytes" % (code_end + 1, len(blob), len(rom)))
    return rom


if __name__ == "__main__":
    build(sys.argv[1])
