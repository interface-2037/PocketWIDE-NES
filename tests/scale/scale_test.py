#!/usr/bin/env python3
"""Scale test of the 3.0 package system with synthetic libraries (no commercial data).

For each library size N: makes N synthetic NROM ROMs (random PRG, seeded), a profile and a package for each (the
same small package program), then times and checks: scan, package builds, staging to an SD folder, identity
lookup, device-identity collisions, corrupted and missing packages, revisions (a ROM changed after its package
was made). Host timings come from this machine and say nothing about the Pocket or a real SD card.

usage: scale_test.py WORKDIR PROGRAM.bin [N ...]   (defaults 10 100 1000 1400 5000 10000)"""
import json, os, random, shutil, sys, time, hashlib
from collections import Counter
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
from pwnes import nes, package, cli  # noqa: E402

PRG = 16384


def make_rom(rng, i):
    prg = bytearray(rng.getrandbits(8) for _ in range(256)) * (PRG // 256)
    prg[:8] = i.to_bytes(8, "little")
    return b"NES\x1a" + bytes([1, 0, 0x01, 0]) + bytes(8) + bytes(prg)


def manifest():
    return {"code": {"load": "0x8000", "entry": "0x8000"},
            "wide_view": {"capture": {"area": "0x40", "cam_x_lo": "0x30", "cam_x_hi": "0x31", "cam_y_lo": "0x32",
                                      "cam_y_hi": "0x33"}, "camera": {"y_rows_of_240": True},
                          "chr": {"ram": True}, "no_room_grid": True,
                          "dma": [{"src": "0x0", "dst": "0x0", "len": "0x4000"}]}}


def run(work, program, n):
    rng = random.Random(1234 + n)
    d = os.path.join(work, "lib%d" % n)
    shutil.rmtree(d, ignore_errors=True)
    roms, pkgs, sd = (os.path.join(d, x) for x in ("roms", "pkgs", "sd"))
    for x in (roms, pkgs, sd):
        os.makedirs(x)
    res = {"n": n}
    t = time.time()
    for i in range(n):
        open(os.path.join(roms, "Game %05d (Synthetic).nes" % i), "wb").write(make_rom(rng, i))
    res["make_roms_s"] = round(time.time() - t, 2)
    t = time.time()
    infos = [nes.parse_file(os.path.join(roms, f)) for f in sorted(os.listdir(roms))]
    res["scan_s"] = round(time.time() - t, 2)
    res["scan_per_rom_ms"] = round(1000 * res["scan_s"] / n, 3)
    code = open(program, "rb").read()
    t = time.time()
    for r in infos:
        m = manifest()
        m["identity"] = {"device_fp": r.device_fp, "prg_bytes": r.prg_bytes, "chr_bytes": r.chr_bytes, "mapper": r.mapper,
                         "sha256": r.sha256}
        p = package.build(m, code)
        open(os.path.join(pkgs, os.path.splitext(os.path.basename(r.path))[0] + ".pwp"), "wb").write(p)
    res["build_s"] = round(time.time() - t, 2)
    sizes = [os.path.getsize(os.path.join(pkgs, f)) for f in os.listdir(pkgs)]
    res["package_bytes_each"] = sizes[0]
    # device identity collisions (fingerprint + PRG + CHR sizes): two ROMs a package can't tell apart on the Pocket
    keys = Counter((r.device_fp, r.prg_bytes, r.chr_bytes) for r in infos)
    res["device_identity_collisions"] = sum(c - 1 for c in keys.values() if c > 1)
    res["host_identity_collisions"] = n - len({r.sha256 for r in infos})
    p_coll = 1 - __import__("math").exp(-n * (n - 1) / 2 / 2 ** 32)
    res["device_collision_probability_calc"] = "%.2e" % p_coll
    # lookup: identity -> package, as the stager does it
    inv = {"roms": [dict(r.to_dict(), path=r.path) for r in infos]}
    json.dump(inv, open(os.path.join(d, "inv.json"), "w"))
    t = time.time()
    rc = cli.main(["stage", "--sd", sd, "--packages", pkgs, "--inventory", os.path.join(d, "inv.json")]) if n <= 1400 else None
    if rc is None:   # big libraries: stage quietly (the CLI prints a line per file)
        import contextlib, io
        with contextlib.redirect_stdout(io.StringIO()):
            rc = cli.main(["stage", "--sd", sd, "--packages", pkgs, "--inventory", os.path.join(d, "inv.json")])
    res["stage_s"] = round(time.time() - t, 2)
    res["stage_rc"] = rc
    staged = os.path.join(sd, "Saves", "pocketwide_nes", "common")   # beta3: slot 13 parameters 0xC
    res["staged_files"] = len(os.listdir(staged))
    res["staged_bytes"] = sum(os.path.getsize(os.path.join(staged, f)) for f in os.listdir(staged))
    # damage: corrupt 1 %, delete 1 %, change 1 % of ROMs (a new revision) and check each is caught
    k = max(1, n // 100)
    names = sorted(os.listdir(pkgs))
    bad = names[:k]
    for f in bad:
        b = bytearray(open(os.path.join(pkgs, f), "rb").read()); b[-5] ^= 0xFF; open(os.path.join(pkgs, f), "wb").write(b)
    caught = sum(1 for f in bad if package.validate(open(os.path.join(pkgs, f), "rb").read()))
    res["corrupt_caught"] = "%d/%d" % (caught, k)
    gone = names[k:2 * k]
    for f in gone:
        os.remove(os.path.join(pkgs, f))
    rev = infos[2 * k:3 * k]
    for r in rev:
        b = bytearray(open(r.path, "rb").read()); b[16 + 100] ^= 1; open(r.path, "wb").write(b)
    rev_caught = 0
    for r in rev:
        p = open(os.path.join(pkgs, os.path.splitext(os.path.basename(r.path))[0] + ".pwp"), "rb").read()
        if package.validate(p, nes.parse_file(r.path)):
            rev_caught += 1
    res["revision_caught"] = "%d/%d" % (rev_caught, k)
    import contextlib, io
    err = io.StringIO()
    with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(err):
        rc2 = cli.main(["stage", "--sd", sd + "2", "--packages", pkgs, "--inventory", os.path.join(d, "inv.json"), "--dry-run"])
    res["restage_problems_reported"] = err.getvalue().count("problem:")
    res["restage_rc"] = rc2
    # what the SD card holds per game: the package, plus a .resume file for built-in games only in 3.0
    res["sd_bytes_per_game"] = sizes[0]
    shutil.rmtree(d)
    return res


def main():
    work, program = sys.argv[1], sys.argv[2]
    ns = [int(x) for x in sys.argv[3:]] or [10, 100, 1000, 1400, 5000, 10000]
    out = []
    for n in ns:
        r = run(work, program, n)
        print(json.dumps(r))
        sys.stdout.flush()
        out.append(r)
    json.dump(out, open(os.path.join(work, "scale_results.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
