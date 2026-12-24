"""The generic map decoder (sdk/decoders/pwdec.c): its precompiled image and its parameter block (pwdec.h).

`pwnes make` appends the block to the image, so a game in a supported map family needs no C of its own. The image
is committed (sdk/decoders/pwdec.bin) and checked against its source when the RISC-V toolchain is present."""
import hashlib, os, struct

HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.path.join(HERE, "..", "..", "sdk", "decoders")
IMAGE = os.path.join(SDK, "pwdec.bin")
MAGIC, VERSION = 0x50445750, 1
LEVELS, BANDS, BANNER = 8, 8, 64
FORMATS = {"rle-rows": 1, "tilemap": 2, "metatile-rooms": 3}
LOAD, SIZE, BSS_AT = 0x8000, 0x4000, 0x3000      # the decoder's place in the PRG copy (pwdec.ld)
COPY_PRG = 0xC000

# field order of struct pwdp (pwdec.h); each entry: name, count (u32 words), signed
FIELDS = [("magic", 1), ("version", 1), ("size", 1), ("nlevels", 1), ("level_area", LEVELS), ("level_off", LEVELS),
          ("level_w", LEVELS), ("level_h", LEVELS), ("format", 1), ("rle_skip", 1), ("tm_order", 1), ("tm_line", 1),
          ("pal_mode", 1), ("pal_fixed", 1), ("pal_off", 1), ("nbands", 1), ("band_end", BANDS), ("band_pal", BANDS),
          ("mt_defs", 1), ("mt_stride", 1), ("room_w", 1), ("room_h", 1), ("rooms_off", 1), ("room_stride", 1),
          ("grid_w", 1), ("grid_h", 1), ("empty_tile", 1), ("empty_pal", 1), ("fill_rows", 1), ("above_tile", 1),
          ("above_pal", 1), ("below_tile", 1), ("below_pal", 1), ("side_tile", 1), ("side_pal", 1), ("banner_row", 1),
          ("banner_repeat", 1), ("banner_pal", 1), ("banner_len", 1)]
TAIL = [("cam_mode", 1), ("xsh", 1), ("ysh", 1), ("yrows", 1), ("roomx_src", 1), ("roomy_src", 1),
        ("room_px_w", 1), ("room_px_h", 1), ("view_y_mode", 1), ("xmask", 1), ("ymask", 1)]


def image():
    return open(IMAGE, "rb").read()


def image_sha256():
    return hashlib.sha256(image()).hexdigest()


def pack(p):
    """p: dict of field values (missing = 0). Returns the parameter block bytes (pwdec.h layout)."""
    out = b""
    for name, n in FIELDS:
        v = p.get(name, [0] * n if n > 1 else 0)
        vals = list(v) + [0] * (n - len(v)) if n > 1 else [v]
        out += struct.pack("<%dI" % n, *[x & 0xFFFFFFFF for x in vals])
    ban = list(p.get("banner", []))[:BANNER]
    out += struct.pack("<%dH" % BANNER, *(ban + [0xFFFF] * (BANNER - len(ban))))
    for name, n in TAIL:
        out += struct.pack("<I", p.get(name, 0) & 0xFFFFFFFF)
    out = bytearray(out)
    struct.pack_into("<III", out, 0, MAGIC, VERSION, len(out))
    return bytes(out)


def program(params):
    """The decoder image with its parameter block: the package's code."""
    img = image()
    if len(img) % 8:
        raise ValueError("decoder image is not 8-aligned; rebuild sdk/decoders")
    code = img + pack(params)
    if len(code) > BSS_AT:
        raise ValueError("decoder and parameters take %d bytes, more than the %d before its RAM" % (len(code), BSS_AT))
    return code
