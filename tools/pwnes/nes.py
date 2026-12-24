"""Reading NES ROM files (iNES and NES 2.0) without keeping or printing their contents.

Identity rules (docs/PACKAGE-SPEC.md, "Identity"):
- The 16-byte header and any 512-byte trainer are not part of the game: hashes cover PRG + CHR as stored.
- sha256 / sha1 / crc32 of PRG+CHR are the host identity (unique for practical purposes).
- The device fingerprint is a rotate-left-5 xor over every PRG byte in order (what the core computes while
  the ROM loads); 32 bits, used only to confirm on the Pocket that a package belongs to the loaded ROM.
"""
import hashlib
import zlib
from dataclasses import dataclass, asdict


class RomError(ValueError):
    pass


def rol5_xor(data, h=0, first=True):
    """The core's device fingerprint over a byte string (PRG in load order)."""
    it = iter(data)
    if first:
        for b in it:
            h = b
            break
        else:
            return 0
    for b in it:
        h = (((h << 5) | (h >> 27)) & 0xFFFFFFFF) ^ b
    return h


@dataclass
class RomInfo:
    path: str
    file_bytes: int
    format: str             # "iNES" or "NES2.0"
    mapper: int
    submapper: int
    prg_bytes: int
    chr_bytes: int          # 0 = CHR RAM
    chr_ram_bytes: int
    prg_ram_bytes: int
    battery: bool
    trainer: bool
    mirroring: str          # "horizontal", "vertical", "four-screen"
    region: str             # "NTSC", "PAL", "multi", "Dendy", "unknown"
    header_dirty: bool      # junk in bytes 9-15 of an iNES 1 header (e.g. "DiskDude!"): byte 7 ignored
    sha256: str
    sha1: str
    crc32: str
    prg_sha256: str
    prg_crc32: str
    device_fp: str          # rotate-left-5 xor over all PRG, hex
    device_fp_128k: str     # over the first 128 KB only (the 2.0.0 built-in rule)

    def to_dict(self):
        return asdict(self)


def _nes2_size(lsb, msb_nibble, unit):
    if msb_nibble == 0xF:                       # exponent-multiplier notation
        exp, mul = lsb >> 2, (lsb & 3) * 2 + 1
        return (1 << exp) * mul
    return ((msb_nibble << 8) | lsb) * unit


def parse(data, path=""):
    """Parses a ROM image (bytes). Raises RomError on anything that isn't a usable iNES/NES 2.0 file."""
    if len(data) < 16 or data[:4] != b"NES\x1a":
        raise RomError("not an iNES file (no NES<1A> header)")
    h = data[:16]
    f6, f7 = h[6], h[7]
    nes2 = (f7 & 0x0C) == 0x08
    dirty = False
    if nes2:
        mapper = (f6 >> 4) | (f7 & 0xF0) | ((h[8] & 0x0F) << 8)
        sub = h[8] >> 4
        prg = _nes2_size(h[4], h[9] & 0x0F, 16384)
        chr_ = _nes2_size(h[5], h[9] >> 4, 8192)
        prg_ram = (64 << (h[10] & 0x0F)) if h[10] & 0x0F else 0
        prg_ram += (64 << (h[10] >> 4)) if h[10] >> 4 else 0
        chr_ram = (64 << (h[11] & 0x0F)) if h[11] & 0x0F else 0
        region = {0: "NTSC", 1: "PAL", 2: "multi", 3: "Dendy"}[h[12] & 3]
    else:
        dirty = any(h[i] for i in range(10, 16)) or (h[9] & 0xFE) != 0
        hi = 0 if dirty else (f7 & 0xF0)
        mapper = (f6 >> 4) | hi
        sub = 0
        prg = h[4] * 16384
        chr_ = h[5] * 8192
        prg_ram = (h[8] or 1) * 8192 if (f6 & 2) else 0
        chr_ram = 8192 if chr_ == 0 else 0
        region = "PAL" if (not dirty and h[9] & 1) else "unknown"
    trainer = bool(f6 & 4)
    off = 16 + (512 if trainer else 0)
    if prg == 0:
        raise RomError("header says no PRG")
    if len(data) < off + prg + chr_:
        raise RomError("file shorter than its header says (%d < %d)" % (len(data), off + prg + chr_))
    body = data[off:off + prg + chr_]
    prg_b = data[off:off + prg]
    mir = "four-screen" if f6 & 8 else ("vertical" if f6 & 1 else "horizontal")
    return RomInfo(
        path=path, file_bytes=len(data), format="NES2.0" if nes2 else "iNES",
        mapper=mapper, submapper=sub, prg_bytes=prg, chr_bytes=chr_, chr_ram_bytes=chr_ram,
        prg_ram_bytes=prg_ram, battery=bool(f6 & 2), trainer=trainer, mirroring=mir, region=region,
        header_dirty=dirty,
        sha256=hashlib.sha256(body).hexdigest(), sha1=hashlib.sha1(body).hexdigest(),
        crc32="%08X" % (zlib.crc32(body) & 0xFFFFFFFF),
        prg_sha256=hashlib.sha256(prg_b).hexdigest(), prg_crc32="%08X" % (zlib.crc32(prg_b) & 0xFFFFFFFF),
        device_fp="%08X" % rol5_xor(prg_b), device_fp_128k="%08X" % rol5_xor(prg_b[:0x20000]),
    )


def parse_file(path):
    with open(path, "rb") as f:
        return parse(f.read(), path)
