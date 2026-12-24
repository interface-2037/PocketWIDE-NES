#!/usr/bin/env python3
"""make_big.py IN.pwp OUT.pwp: the same package grown to 64 KB (the data slot's maximum) with filler inside its
CRC, before the host identity, where the core's loader reads nothing. Only for timing the core's check and copy."""
import os, random, struct, sys, zlib
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from tools.pwnes import package as P

pk = open(sys.argv[1], "rb").read()
t = P.parse(pk)["header"]["total_len"]
tail = pk[t - P.ID_LEN:t] if pk[t - P.ID_LEN:t - P.ID_LEN + 4] == P.ID_MAGIC else b""
body = bytearray(pk[P.HDR:t - len(tail)])
rnd = random.Random(7)
body += bytes(rnd.getrandbits(8) for _ in range(P.MAX_SIZE - P.HDR - len(body) - len(tail))) + tail
f = list(struct.unpack(P.HDR_FMT, pk[:P.HDR]))
f[3], f[4] = P.HDR + len(body), zlib.crc32(bytes(body)) & 0xFFFFFFFF
out = struct.pack(P.HDR_FMT, *f) + bytes(body)
bad = P.validate(out)
if bad or len(out) != P.MAX_SIZE:
    sys.exit("make_big: %s" % bad)
open(sys.argv[2], "wb").write(out)
