#!/usr/bin/env python3
"""Pictures of the demo, drawn from simulation data (not captured from a Pocket):
  the NES picture at a frame: nametables, palettes, scroll and sprites as the demo's own code wrote them in the trace,
  drawn with the ROM's CHR;
  the wide view at that frame: the tile map and view position the frozen beta 2 wide-view bench produced (tb5 log and
  .tm), with the NES picture placed where the bench puts it.
usage: render_demo.py rom trace.txt frame OUT_PREFIX [run.txt run.tm W [offset]]"""
import sys, re, struct
from PIL import Image, ImageDraw

# a common 2C02 palette (RGB), entries $00-$3F
PAL = [0x666666,0x002A88,0x1412A7,0x3B00A4,0x5C007E,0x6E0040,0x6C0600,0x561D00,0x333500,0x0B4800,0x005200,0x004F08,0x00404D,0,0,0,
       0xADADAD,0x155FD9,0x4240FF,0x7527FE,0xA01ACC,0xB71E7B,0xB53120,0x994E00,0x6B6D00,0x388700,0x0C9300,0x008F32,0x007C8D,0,0,0,
       0xFFFEFF,0x64B0FF,0x9290FF,0xC676FF,0xF36AFF,0xFE6ECC,0xFE8170,0xEA9E22,0xBCBE00,0x88D800,0x5CE430,0x45E082,0x48CDDE,0x4F4F4F,0,0,
       0xFFFEFF,0xC0DFFF,0xD3D2FF,0xE8C8FF,0xFBC2FF,0xFEC4EA,0xFECCC5,0xF7D8A5,0xE4E594,0xCFEF96,0xBDF4AB,0xB3F3CC,0xB5EBF2,0xB8B8B8,0,0]
rgb = lambda c: ((PAL[c & 63] >> 16) & 255, (PAL[c & 63] >> 8) & 255, PAL[c & 63] & 255)

rom = open(sys.argv[1], "rb").read()
prg = rom[4] * 16384
chr_ = rom[16 + prg:16 + prg + 8192]
F = int(sys.argv[3]); out = sys.argv[4]
ram = bytearray(2048); nt = bytearray(2048); pal = bytearray(32); sx = ctrl = wt = 0; frame = 0
oam = bytearray(256)
for l in open(sys.argv[2]):
    p = l.split()
    if len(p) != 5: continue
    t, ln, a, d, a10 = map(int, p)
    if t == 4:
        frame += 1
        if frame > F: break
    elif t == 1:
        if a < 0x2000: ram[a & 0x7FF] = d
        elif a == 0x2005:
            if wt == 0: sx = d
            wt ^= 1
        elif a == 0x2000: ctrl = d
        elif a == 0x4014: oam[:] = ram[(d << 8) & 0x7FF:((d << 8) & 0x7FF) + 256]
    elif t == 2:
        a &= 0x3FFF
        if 0x2000 <= a < 0x3F00: nt[a10 * 1024 + (a & 0x3FF)] = d
        elif a >= 0x3F00:
            i = a & 0x1F
            if i & 3 == 0: i &= 0x0F
            pal[i] = d
scroll = sx + 256 * (ctrl & 1)

def pix(tile, x, y, table):
    b = table * 4096 + tile * 16
    return (chr_[b + y] >> (7 - x) & 1) | (chr_[b + 8 + y] >> (7 - x) & 1) << 1

nes = Image.new("RGB", (256, 240)); P = nes.load()
for y in range(240):
    for x in range(256):
        wx = (scroll + x) & 511
        n = wx >> 8; tx = (wx & 255) >> 3; ty = y >> 3
        tile = nt[n * 1024 + ty * 32 + tx]
        at = nt[n * 1024 + 0x3C0 + (ty >> 2) * 8 + (tx >> 2)]
        pl = at >> (((ty >> 1) & 1) * 4 + ((tx >> 1) & 1) * 2) & 3
        c = pix(tile, wx & 7, y & 7, ctrl >> 4 & 1)
        P[x, y] = rgb(pal[0] if c == 0 else pal[pl * 4 + c])
for s in range(63, -1, -1):
    yy, tile, at, xx = oam[4 * s:4 * s + 4]
    if yy >= 0xEF: continue
    for y in range(8):
        for x in range(8):
            fx = 7 - x if at & 0x40 else x; fy = 7 - y if at & 0x80 else y
            c = pix(tile, fx, fy, ctrl >> 3 & 1)
            if c and 0 <= xx + x < 256 and 0 <= yy + 1 + y < 240:
                P[xx + x, yy + 1 + y] = rgb(pal[16 + (at & 3) * 4 + c])

def label(img, text):
    d = ImageDraw.Draw(img); d.rectangle([0, img.height - 12, img.width, img.height], fill=(0, 0, 0))
    d.text((3, img.height - 11), text, fill=(255, 255, 0))

big = nes.resize((512, 480), Image.NEAREST); label(big, f"NES picture, frame {F}, scroll {scroll} - rendered from simulation")
big.save(out + "_nes.png")
if len(sys.argv) > 7:
    log, tm, W = sys.argv[5], sys.argv[6], int(sys.argv[7]); off = int(sys.argv[8]) if len(sys.argv) > 8 else 0
    row = None
    for l in open(log):
        m = re.match(r"(\d+) show=(\d) solid=\d v=(-?\d+),(-?\d+) c=(-?\d+),(-?\d+)", l)
        if m and int(m.group(1)) == F + off: row = [int(v) for v in m.groups()]
    t = open(tm, "rb").read()
    view = Image.new("RGB", (W, 360)); V = view.load()
    if row and row[1]:
        vx, vy, cx, cy = row[2:6]
        for Y in range(360):
            for X in range(W):
                wx, wy = vx + X, vy + Y
                e = struct.unpack_from("<H", t, 2 * (((wy >> 3) & 255) * 256 + ((wx >> 3) & 255)))[0]
                c = pix(e & 255, wx & 7, wy & 7, 0)
                V[X, Y] = rgb(pal[0] if c == 0 else pal[(e >> 8 & 3) * 4 + c])
        view.paste(nes, (cx, cy))
        cap = f"wide view {W}x360 with the package, frame {F}: view x {vx} - rendered from simulation"
    else:
        view.paste(nes, ((W - 256) // 2, 60))
        cap = f"no package: the normal NES picture, frame {F} - rendered from simulation"
    big = view.resize((W * 2, 720), Image.NEAREST); label(big, cap); big.save(out + f"_view{W}.png")
print("scroll", scroll)
