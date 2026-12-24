#!/usr/bin/env python3
"""package_core.py RBF VERSION OUTDIR: makes the ROM-free Pocket zip from a compiled bitstream.
Reverses the bits of every byte of the .rbf (the Pocket's .rev format) and adds 4 bytes of 0xFF, stamps version and date in core.json, and
zips pkg/pocket (Cores, Platforms, an empty Assets folder). Refuses if anything that looks like a ROM is in pkg/.
Standard library only; same on Windows and Linux."""
import datetime, hashlib, json, os, sys, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORE = "Cores/Interface2037.PocketWIDENES"


def rev(data):
    t = bytes(int("{:08b}".format(i)[::-1], 2) for i in range(256))
    return data.translate(t)


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    rbf, version, out = sys.argv[1:]
    data = open(rbf, "rb").read()
    revd = rev(data) + b"\xff" * 4  # the shipped 2.0.0 file ends with 4 bytes of 0xFF (verified against its SHA-256)
    pkg = os.path.join(ROOT, "pkg", "pocket")
    for d, _, fs in os.walk(pkg):
        for f in fs:
            if f.lower().endswith((".nes", ".fds", ".unf", ".unif", ".sav", ".sta", ".pwr")):
                sys.exit("refusing: %s looks like game data" % os.path.join(d, f))
    core = json.load(open(os.path.join(pkg, CORE, "core.json")))
    core["core"]["metadata"]["version"] = version
    core["core"]["metadata"]["date_release"] = datetime.date.today().isoformat()
    os.makedirs(out, exist_ok=True)
    name = "Interface2037.PocketWIDENES_%s_%s.zip" % (version, datetime.date.today().isoformat())
    zp = os.path.join(out, name)
    with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
        for d, _, fs in os.walk(pkg):
            for f in sorted(fs):
                p = os.path.join(d, f)
                arc = os.path.relpath(p, pkg).replace(os.sep, "/")
                if arc == CORE + "/core.json":
                    z.writestr(arc, json.dumps(core, indent=2) + "\n")
                elif arc.endswith(".rev") or f == ".gitkeep":
                    continue
                else:
                    z.write(p, arc)
        z.writestr(CORE + "/nes_wide.rev", revd)
        z.writestr("Assets/pocketwide_nes/common/", "")
        z.writestr("Saves/pocketwide_nes/common/", "")   # game packages (.pwp) go here, beside the saves (slot 13, 0xC)
    print("rbf sha256", hashlib.sha256(data).hexdigest())
    print("rev sha256", hashlib.sha256(revd).hexdigest())
    print("zip", zp, "sha256", hashlib.sha256(open(zp, "rb").read()).hexdigest())


if __name__ == "__main__":
    main()
