"""Game package (.pwp) format 1: build, parse and validate. Mirrors src/fw/pwp.h; spec in docs/PACKAGE-SPEC.md.

A package never holds ROM bytes: the core copies the windows it needs out of the loaded ROM (DMA table).
"""
import json
import struct
import zlib

MAGIC = 0x504E5750           # "PWNP"
FORMAT = 1
HDR = 64
CFG = 64
MAX_SIZE = 0x10000
COPY_PRG = 0xC000
COPY_CHR = 0x10000
DMA_CHR = 0x80000000
SDRAM_PRG = 0x000000
SDRAM_CHR = 0x200000
SDRAM_TOP = 0x2000000
MAX_DMA = 256
# Host identity (from pwnes 3.0.1): the last 40 bytes of the package, inside total_len and the CRC, referenced by no
# offset, so the core's loader skips it: "PWID", version 1, 3 zero bytes, SHA-256 of PRG+CHR (no header/trainer).
# The core confirms the ROM by its 32-bit device fingerprint; the host tools use this to match packages to ROMs
# exactly, so two ROMs with the same device fingerprint can never be given each other's package by staging.
ID_MAGIC = b"PWID"
ID_LEN = 40
HDR_FMT = "<IHHIIIIIIHHIIIIIII"
assert struct.calcsize(HDR_FMT) == HDR
CAP_NAMES = ["area", "cam_x_lo", "cam_x_hi", "cam_y_lo", "cam_y_hi",
             "player0", "player1", "player2", "player3", "scroll0", "scroll1", "scroll2"]


class PackageError(ValueError):
    pass


def _align(b, n=8):
    return b + b"\0" * ((-len(b)) % n)


def camera_word(cam):
    """camera: {"x_shift": 0-7, "y_shift": 0-7, "y_rows_of_240": bool, "program": bool} -> IO 25 word"""
    xs, ys = int(cam.get("x_shift", 0)), int(cam.get("y_shift", 0))
    if not (0 <= xs <= 7 and 0 <= ys <= 7):
        raise PackageError("camera shifts must be 0-7")
    return xs | ys << 4 | (1 << 8 if cam.get("y_rows_of_240") else 0) | (1 << 9 if cam.get("program") else 0)


def build(manifest, code):
    """manifest: dict (profile "package" section, see PACKAGE-SPEC.md); code: bytes of the rv32i program image
    linked at 0x1000_0000 + code_load. Returns the package bytes."""
    ident = manifest["identity"]
    w = manifest.get("wide_view", {})
    caps = w.get("capture", {})
    cap = []
    for name in CAP_NAMES:
        a = caps.get(name, 0x7FF)
        a = int(a, 0) if isinstance(a, str) else int(a)
        if not 0 <= a <= 0x7FF:
            raise PackageError("capture %s: $%X is outside $0000-$07FF" % (name, a))
        cap.append(a)
    chr_ = w.get("chr", {})
    chr_word = int(chr_.get("base_bank", 0)) | (1 << 8 if chr_.get("ram") else 0)
    hud = w.get("hud", [0, 0])
    hud_word = (int(hud[0]) & 0xFFFF) | (int(hud[1]) & 0xFFFF) << 16
    wflags = 1 if w.get("no_room_grid") else 0
    cfg = struct.pack("<12HIIII24x", *cap, camera_word(w.get("camera", {})), chr_word, hud_word, wflags)
    assert len(cfg) == CFG
    dma = b""
    entries = w.get("dma", [])
    if len(entries) > MAX_DMA:
        raise PackageError("at most %d DMA entries" % MAX_DMA)
    for e in entries:
        src = int(e["src"], 0) if isinstance(e["src"], str) else int(e["src"])
        dst = int(e["dst"], 0) if isinstance(e["dst"], str) else int(e["dst"])
        ln = int(e["len"], 0) if isinstance(e["len"], str) else int(e["len"])
        if e.get("to", "prg") == "chr":
            dst |= DMA_CHR
        dma += struct.pack("<III", src, dst, ln)
    code_load = int(manifest["code"]["load"], 0) if isinstance(manifest["code"]["load"], str) else int(manifest["code"]["load"])
    entry = int(manifest["code"]["entry"], 0) if isinstance(manifest["code"]["entry"], str) else int(manifest["code"]["entry"])
    code = _align(code, 4)
    body = bytearray()
    cfg_off = HDR
    body += cfg
    dma_off = HDR + len(body)
    body += _align(dma)
    code_off = HDR + len(body)
    body += _align(code)
    sha = ident.get("sha256")
    if sha:
        sha = bytes.fromhex(sha)
        if len(sha) != 32:
            raise PackageError("identity sha256 must be 32 bytes")
        body += ID_MAGIC + bytes([1, 0, 0, 0]) + sha
    total = HDR + len(body)
    hdr = struct.pack(HDR_FMT, MAGIC, FORMAT, HDR, total, zlib.crc32(bytes(body)) & 0xFFFFFFFF, 0,
                      int(ident["device_fp"], 16), int(ident["prg_bytes"]), int(ident["chr_bytes"]),
                      int(ident["mapper"]), int(ident.get("submapper", 0)),
                      code_off, len(code), code_load, entry, cfg_off, dma_off, len(entries))
    pkg = hdr + bytes(body)
    problems = validate(pkg)
    if problems:
        raise PackageError("; ".join(problems))
    return pkg


def parse(pkg):
    if len(pkg) < HDR:
        raise PackageError("shorter than a header")
    f = struct.unpack(HDR_FMT, pkg[:HDR])
    keys = ["magic", "format", "header_size", "total_len", "crc32", "flags", "fp", "prg_bytes", "chr_bytes",
            "mapper", "submapper", "code_off", "code_len", "code_load", "entry", "cfg_off", "dma_off", "dma_count"]
    h = dict(zip(keys, f))
    out = {"header": h}
    if h["magic"] != MAGIC or h["cfg_off"] + CFG > len(pkg):
        return out
    c = struct.unpack("<12HIIII", pkg[h["cfg_off"]:h["cfg_off"] + 40])
    out["config"] = {"capture": dict(zip(CAP_NAMES, c[:12])), "camera": c[12], "chr": c[13], "hud": c[14],
                     "wflags": c[15]}
    d = []
    for i in range(min(h["dma_count"], MAX_DMA)):
        o = h["dma_off"] + 12 * i
        if o + 12 > len(pkg):
            break
        d.append(dict(zip(["src", "dst", "len"], struct.unpack("<III", pkg[o:o + 12]))))
    out["dma"] = d
    t = h["total_len"]
    if t == len(pkg) and t >= HDR + CFG + ID_LEN and pkg[t - ID_LEN:t - ID_LEN + 4] == ID_MAGIC:
        out["host_sha256"] = pkg[t - 32:t].hex()
    return out


def validate(pkg, rom=None):
    """Every check the core's loader makes (pkg_boot.c), plus host-only ones. Returns a list of problems.
    rom: a nes.RomInfo to check identity against (optional)."""
    p = []
    if len(pkg) < HDR + CFG:
        return ["too short (%d bytes)" % len(pkg)]
    if len(pkg) > MAX_SIZE:
        p.append("larger than %d bytes, the data slot maximum" % MAX_SIZE)
    h = parse(pkg)["header"]
    if h["magic"] != MAGIC:
        return ["bad magic"]
    if h["format"] != FORMAT or h["header_size"] != HDR:
        return ["format %d / header %d: this tool knows format %d" % (h["format"], h["header_size"], FORMAT)]
    t = h["total_len"]
    if t != len(pkg):
        p.append("total_len %d but the file has %d bytes" % (t, len(pkg)))
        return p
    if (zlib.crc32(pkg[HDR:t]) & 0xFFFFFFFF) != h["crc32"]:
        p.append("CRC-32 mismatch")
    if h["flags"]:
        p.append("flags must be 0 in format 1")
    for k in ("code_off", "cfg_off", "dma_off"):
        if h[k] & 7:
            p.append("%s not 8-aligned" % k)
    if h["code_len"] & 3 or h["code_load"] & 3:
        p.append("code length and load address must be 4-aligned")
    if h["code_off"] > t or h["code_len"] > t - h["code_off"]:
        p.append("program image outside the file")
    if h["code_load"] >= COPY_PRG or h["code_len"] > COPY_PRG - h["code_load"]:
        p.append("program does not fit the PRG copy (0x%X bytes)" % COPY_PRG)
    if not (h["code_load"] <= h["entry"] < h["code_load"] + h["code_len"]) or h["entry"] & 3:
        p.append("entry point outside the program")
    if h["cfg_off"] > t - CFG:
        p.append("config block outside the file")
    if h["dma_count"] > MAX_DMA or h["dma_off"] > t or h["dma_count"] * 12 > t - h["dma_off"]:
        p.append("DMA table outside the file or too long")
    else:
        prg_used = [(h["code_load"], h["code_load"] + h["code_len"], "program")]
        for i in range(h["dma_count"]):
            o = h["dma_off"] + 12 * i
            src, dst, ln = struct.unpack("<III", pkg[o:o + 12])
            chr_ = bool(dst & DMA_CHR)
            dst &= ~DMA_CHR & 0xFFFFFFFF
            lim = COPY_CHR if chr_ else COPY_PRG
            if src & 7 or dst & 3 or ln & 3:
                p.append("DMA %d: source must be 8-aligned, destination and length 4-aligned" % i)
            if src >= SDRAM_TOP or ln > SDRAM_TOP - src or dst > lim or ln > lim - dst:
                p.append("DMA %d out of range" % i)
            if 0x1E00000 <= src < 0x2000000:
                p.append("DMA %d reads the package or resume area, not the ROM" % i)
            if rom is not None:
                if src < SDRAM_CHR and src + ln > rom.prg_bytes:
                    p.append("DMA %d reads past the end of PRG (%d bytes)" % (i, rom.prg_bytes))
                if SDRAM_CHR <= src < 0x1E00000 and src - SDRAM_CHR + ln > rom.chr_bytes:
                    p.append("DMA %d reads past the end of CHR ROM (%d bytes)" % (i, rom.chr_bytes))
            if not chr_:
                for a, b, what in prg_used:
                    if dst < b and dst + ln > a:
                        p.append("DMA %d overlaps the %s in the PRG copy" % (i, what))
                prg_used.append((dst, dst + ln, "DMA %d" % i))
    if rom is not None:
        hs = parse(pkg).get("host_sha256")
        if hs is None:
            p.append("no host identity (built before pwnes 3.0.1): rebuild it so it can be matched to its ROM exactly")
        elif hs != rom.sha256:
            p.append("built for another ROM (SHA-256 %s..., this ROM %s...)" % (hs[:12], rom.sha256[:12]))
        if "%08X" % h["fp"] != rom.device_fp:
            p.append("device fingerprint %08X does not match the ROM's %s" % (h["fp"], rom.device_fp))
        if h["prg_bytes"] != rom.prg_bytes or h["chr_bytes"] != rom.chr_bytes:
            p.append("PRG/CHR sizes differ from the ROM's")
        if h["mapper"] != rom.mapper:
            p.append("mapper %d but the ROM is mapper %d" % (h["mapper"], rom.mapper))
    return p


def describe(pkg):
    return json.dumps(parse(pkg), indent=2, default=lambda x: x)
