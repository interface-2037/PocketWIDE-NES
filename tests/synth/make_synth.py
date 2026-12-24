#!/usr/bin/env python3
"""Builds the original synthetic test game "PWTEST-VSCROLL" (no commercial data): an NROM ROM image whose PRG holds
a run-length map 64 x 120 tiles (2 screens wide, 4 screens tall), procedural CHR tiles, the expected tile map, and
a bench trace (tb4/tb5 event format) of a camera that scrolls down and sideways through it. Its map format and camera
(rows of 240 lines, linear x) differ from both built-in games.

usage: make_synth.py outdir [frames] [--variant hang|badcrc]"""
import os, struct, sys

W, H = 64, 120                       # tiles
RAM = dict(area=0x40, cam_x_lo=0x30, cam_x_hi=0x31, cam_y_fine=0x32, cam_y_row=0x33,
           p0=0x50, p1=0x51, p2=0x52, p3=0x53, s0=0x34, s1=0x35, s2=0x36)
MAP_OFF = 0x1000                     # PRG offset of the map


def world():
    """tile, palette for every cell: walls, floors, ladders and numbered blocks, all procedural"""
    m = [[(0, 0)] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            room_y, ry = divmod(y, 30)
            room_x, rx = divmod(x, 32)
            if rx in (0, 31) or ry in (0, 29):
                t, p = 0x10 + (room_x + room_y) % 4, 1          # walls
            elif (rx + ry * 3) % 17 == 0:
                t, p = 0x20 + (room_y * 2 + room_x), 2          # markers
            elif ry == 15 and 8 <= rx <= 23:
                t, p = 0x30, 3                                  # platform
            elif rx == 16 and ry > 15:
                t, p = 0x31, 3                                  # ladder
            else:
                t, p = 0x01 + ((rx // 4 + ry // 4) & 1), 0      # floor checks
            m[y][x] = (t, p)
    return m


def rle(m):
    out = bytearray(b"PWTM" + bytes([W, H]))
    for row in m:
        x = 0
        while x < W:
            n = 1
            while x + n < W and row[x + n] == row[x] and n < 255:
                n += 1
            out += bytes([n, row[x][0], row[x][1]])
            x += n
        out += b"\0"
    return out


def chr_rom():
    c = bytearray(8192)
    for t in range(512):
        for y in range(8):
            a = ((t * 7 + y * 13) ^ (t >> 3)) & 0xFF
            b = (((t << 1) | y) * 29) & 0xFF
            c[t * 16 + y], c[t * 16 + 8 + y] = a, b
    return c


def rom(m):
    prg = bytearray([0xEA] * 0x8000)
    r = rle(m)
    prg[MAP_OFF:MAP_OFF + len(r)] = r
    prg[0x7FFA:0x8000] = bytes([0x00, 0x80, 0x00, 0x80, 0x00, 0x80])
    hdr = b"NES\x1a" + bytes([2, 1, 0x01, 0x00]) + bytes(8)        # NROM, vertical mirroring
    return hdr + bytes(prg) + bytes(chr_rom()), len(r)


def camera(f):
    """frame -> (x, y): down through the four screens and back, sideways meanwhile"""
    span = 720
    y = f * 3 % (2 * span)
    y = y if y < span else 2 * span - y
    x = (f * 2) % 512
    x = x if x < 256 else 512 - x
    return x, y


def trace(frames):
    ev = bytearray()
    def e(t, line, addr=0, data=0, a10=0):
        ev.extend(struct.pack("<BHHBBB", t, line, addr, data, a10, 0))
    for f in range(frames):
        x, y = camera(f)
        e(4, 241)                                                   # vertical blank
        for a, v in ((RAM["area"], 1), (RAM["cam_x_lo"], x & 255), (RAM["cam_x_hi"], x >> 8),
                     (RAM["cam_y_fine"], y % 240), (RAM["cam_y_row"], y // 240),
                     (RAM["p0"], (x + 128) & 255), (RAM["p1"], (x + 128) >> 8), (RAM["p2"], (y + 120) & 255),
                     (RAM["p3"], (y + 120) >> 8), (RAM["s0"], x & 255), (RAM["s1"], y % 240), (RAM["s2"], 0)):
            e(1, 243, a, v)
        e(1, 244, 0x2001, 0x08)                                     # background on
        e(1, 245, 0x2005, x & 255)                                  # scroll writes: each one takes a snapshot
        e(1, 245, 0x2005, y % 240)
        e(3, 20, 0x2400, 0, 1)                                      # a nametable fetch: vertical mirroring
    return bytes(ev)


def main():
    out = sys.argv[1]
    frames = int(sys.argv[2]) if len(sys.argv) > 2 and not sys.argv[2].startswith("--") else 600
    os.makedirs(out, exist_ok=True)
    m = world()
    image, maplen = rom(m)
    open(os.path.join(out, "pwtest_vscroll.nes"), "wb").write(image)
    exp = bytearray(65536 * 2)
    for y in range(H):
        for x in range(W):
            t, p = m[y][x]
            struct.pack_into("<H", exp, 2 * ((y & 255) * 256 + (x & 255)), p << 8 | t)
    open(os.path.join(out, "expected_tmap.bin"), "wb").write(exp)
    open(os.path.join(out, "synth.trace"), "wb").write(trace(frames))
    cams = [camera(f) for f in range(frames)]
    open(os.path.join(out, "camera.txt"), "w").write("".join("%d %d\n" % c for c in cams))
    print("rom", len(image), "map bytes", maplen, "frames", frames)


if __name__ == "__main__":
    main()
