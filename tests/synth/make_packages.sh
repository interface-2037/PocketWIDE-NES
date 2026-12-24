#!/bin/sh
# make_packages.sh SYNTHDIR: the synthetic suite's packages from source with the current SDK and pwnes (3.0.1: they
# carry the SHA-256 tail): vscroll.pwp, hang.pwp, and the broken ones the loader must refuse:
#   neg_badcrc (one code byte changed, CRC not updated), neg_badrange (code length past the PRG copy, CRC fixed),
#   neg_trunc (the file cut in half).
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd); S=$1; cd "$R"
sdk/build_pkg.sh "$S/vscroll.bin" 0x8000 0x4000 "$H/pkg_vscroll.c" > /dev/null
sdk/build_pkg.sh "$S/hang.bin" 0x8000 0x4000 "$H/pkg_hang.c" > /dev/null
python3 -B -m tools.pwnes build "$H/profile.json" --rom "$S/pwtest_vscroll.nes" --program "$S/vscroll.bin" -o "$S/vscroll.pwp"
python3 -B -m tools.pwnes build "$H/profile.json" --rom "$S/pwtest_vscroll.nes" --program "$S/hang.bin" -o "$S/hang.pwp"
python3 -B - "$S" <<'PY'
import sys, struct, zlib
S = sys.argv[1]; p = bytearray(open(S + "/vscroll.pwp", "rb").read())
from tools.pwnes import package
h = package.parse(bytes(p))["header"]
b = bytearray(p); b[h["code_off"] + 8] ^= 0xFF; open(S + "/neg_badcrc.pwp", "wb").write(b)
b = bytearray(p); hdr = list(struct.unpack_from(package.HDR_FMT, b, 0))
names = ["magic", "format", "header_size", "total_len", "crc32", "flags", "fp", "prg_bytes", "chr_bytes", "mapper",
         "submapper", "code_off", "code_len", "code_load", "entry", "cfg_off", "dma_off", "dma_count"]
hdr[names.index("code_load")] = 0xBF00   # code runs past the 48 KB PRG copy
struct.pack_into(package.HDR_FMT, b, 0, *hdr)
hdr[names.index("crc32")] = zlib.crc32(bytes(b[package.HDR:])) & 0xFFFFFFFF
struct.pack_into(package.HDR_FMT, b, 0, *hdr); open(S + "/neg_badrange.pwp", "wb").write(b)
open(S + "/neg_trunc.pwp", "wb").write(p[:len(p) // 2])
PY
