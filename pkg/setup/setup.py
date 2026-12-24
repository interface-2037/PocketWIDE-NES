#!/usr/bin/env python3
"""PocketWIDE NES game package setup, for macOS, Linux and Windows with Python 3 (no other software).

Finds your NES games on the SD card and gives each game package the same name as your ROM, in the same subfolder, in
/Saves/pocketwide_nes/common, where the core looks for it. It reads ROMs and writes only .pwp files on the card; it
never moves or changes a ROM, a save or a .resume file, and goes nowhere online.

  python3 setup.py            (from this folder on the card: PocketWIDE-NES-setup)
  python3 setup.py /Volumes/POCKET   (or give the card's top folder)"""
import hashlib, os, shutil, sys

here = os.path.dirname(os.path.abspath(__file__))
card = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.dirname(here)
games = os.path.join(card, "Assets", "pocketwide_nes", "common")
saves = os.path.join(card, "Saves", "pocketwide_nes", "common")
packs = os.path.join(here, "packages")
known = []
for ln in open(os.path.join(here, "games.txt"), encoding="utf-8"):
    if ln.strip() and not ln.startswith("#"):
        name, size, sha = ln.strip().split("|")
        known.append((name, int(size), sha))
if not os.path.isdir(games):
    print("No folder %s. Copy the zip's folders to the SD card first, then run this from the card." % games)
    sys.exit(1)
sizes = {k[1] for k in known}
ready = {}
print("Looking for your NES games. This can take a minute if there are many.")
for top, dirs, files in os.walk(games):
    dirs.sort()
    for f in sorted(files):
        p = os.path.join(top, f)
        if not f.lower().endswith(".nes") or f.startswith("._") or os.path.getsize(p) not in sizes:
            continue
        with open(p, "rb") as fh:
            h = hashlib.sha256(fh.read()[16:]).hexdigest()
        for name, size, sha in known:
            if h == sha:
                to = os.path.join(saves, os.path.relpath(top, games))
                os.makedirs(to, exist_ok=True)
                shutil.copyfile(os.path.join(packs, name + ".pwp"), os.path.normpath(os.path.join(to, f[:-4] + ".pwp")))
                print("OK         %s is ready: %s" % (name, os.path.relpath(p, games)))
                ready[name] = True
for name, size, sha in known:
    if name not in ready:
        print("NOT FOUND  %s: this exact version isn't in %s. That game plays with the normal picture." % (name, games))
print("%d of %d games are ready for the wide view." % (len(ready), len(known)))
