#!/usr/bin/env python3
"""package_release.py CORE_ZIP PKGDIR OUTDIR: the PocketWIDE NES release zip, with the game packages.

CORE_ZIP: a core zip made by tools/package_core.py from the bitstream to release (its nes_wide.rev is copied byte for
byte; nothing is rebuilt). PKGDIR: the game packages, named as in pkg/setup/games.txt. The rest comes from this
checkout: pkg/pocket (core settings, version and date as committed), pkg/setup and docs/release-3.0.0/INSTALL.txt.

The zip holds, at the top of the SD card:
  Cores/, Platforms/                   the core, as from package_core.py
  Assets/pocketwide_nes/common/        empty: your ROMs go here
  Saves/pocketwide_nes/common/*.pwp    each package under its game's usual file name (pkg/setup/games.txt), so a ROM
                                       with that name works as soon as the zip is copied to the card
  PocketWIDE-NES-setup/                README.txt (the install steps), setup.bat and setup.ps1 (Windows), setup.py
                                       (macOS, Linux, Windows with Python 3), games.txt and packages/: for ROMs with
                                       other names or in subfolders, the setup copies each package under the ROM's name
Every package must be for the ROM games.txt names (its host SHA-256), nothing that looks like a ROM may be in the zip,
and the files get one fixed date, so the same inputs give the same zip."""
import hashlib, io, json, os, sys, zipfile

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, R)
from tools.pwnes import package  # noqa: E402

CORE = "Cores/Interface2037.PocketWIDENES/"


def main():
    core_zip, pkgdir, out = sys.argv[1:4]
    core = json.load(open(os.path.join(R, "pkg/pocket", CORE, "core.json")))["core"]["metadata"]
    version, date = core["version"], core["date_release"]
    stamp = tuple(int(x) for x in date.split("-")) + (12, 0, 0)
    games = []
    for ln in open(os.path.join(R, "pkg/setup/games.txt"), encoding="utf-8"):
        if ln.strip() and not ln.startswith("#"):
            name, size, sha = ln.strip().split("|")
            games.append((name, int(size), sha))
    files = {}                                         # path in the zip -> bytes (None: a folder)
    src = zipfile.ZipFile(core_zip)
    for n in src.namelist():
        if n.startswith(("Cores/", "Platforms/")) and not n.endswith("/"):
            files[n] = src.read(n)
    for top, _, fs in os.walk(os.path.join(R, "pkg/pocket")):
        for f in fs:                                   # settings as committed; the bitstream stays the core zip's
            rel = os.path.relpath(os.path.join(top, f), os.path.join(R, "pkg/pocket")).replace(os.sep, "/")
            if not rel.endswith(".rev") and not f.startswith("."):
                files[rel] = open(os.path.join(top, f), "rb").read()
    if CORE + "nes_wide.rev" not in files:
        sys.exit("no nes_wide.rev in %s" % core_zip)
    files["Assets/pocketwide_nes/common/"] = None
    files["Saves/pocketwide_nes/common/"] = None
    for name, size, sha in games:
        b = open(os.path.join(pkgdir, name + ".pwp"), "rb").read()
        if package.parse(b).get("host_sha256") != sha:
            sys.exit("%s.pwp is not for the ROM in games.txt" % name)
        files["Saves/pocketwide_nes/common/%s.pwp" % name] = b
        files["PocketWIDE-NES-setup/packages/%s.pwp" % name] = b
    for f in ("setup.py", "setup.ps1", "setup.bat", "games.txt"):
        files["PocketWIDE-NES-setup/" + f] = open(os.path.join(R, "pkg/setup", f), "rb").read()
    files["PocketWIDE-NES-setup/README.txt"] = open(os.path.join(R, "docs/release-3.0.0/INSTALL.txt"), "rb").read()
    for p, b in files.items():                         # ROM-free: no .nes, nothing that starts like an iNES file
        if p.lower().endswith((".nes", ".fds", ".unf")) or (b and b[:4] == b"NES\x1a"):
            sys.exit("looks like a ROM: " + p)
    zp = os.path.join(out, "Interface2037.PocketWIDENES_%s_%s.zip" % (version, date))
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as z:
        for p in sorted(files):
            zi = zipfile.ZipInfo(p, stamp)
            zi.external_attr = (0o40755 << 16 | 0x10) if files[p] is None else (0o644 << 16)
            z.writestr(zi, b"" if files[p] is None else files[p], zipfile.ZIP_STORED if files[p] is None else zipfile.ZIP_DEFLATED)
    open(zp, "wb").write(buf.getvalue())
    print("zip %s sha256 %s" % (zp, hashlib.sha256(buf.getvalue()).hexdigest()))
    print("nes_wide.rev sha256 %s (from %s)" % (hashlib.sha256(files[CORE + "nes_wide.rev"]).hexdigest(), os.path.basename(core_zip)))


if __name__ == "__main__":
    main()
