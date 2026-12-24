"""pwnes: PocketWIDE NES host tool (Python 3.8+, standard library only).

  pwnes scan DIR... [--out inventory.json] [--profiles DIR]   identify ROMs read-only (no ROM bytes kept or printed)
  pwnes info ROM                                              one ROM's identity and board
  pwnes draft ROM [--import facts.json] [--out profile.json]  draft a profile from the ROM (and porting facts)
  pwnes build PROFILE --rom ROM --program BIN [-o OUT.pwp]    build a package (identity filled from the ROM)
  pwnes validate PKG [--rom ROM]                              every check the core makes, plus host checks
  pwnes stage --sd DIR --packages DIR [--inventory inv.json] [--dry-run]
                                                              put packages where the core finds them on an SD card:
                                                              /Saves/pocketwide_nes/common/<ROM's subfolders>/<ROM name>.pwp
  pwnes coverage [--db mapper_db.json] [--inventory inv.json] mapper coverage report
Exit codes: 0 fine, 1 problems found, 2 usage or input error."""
import argparse
import json
import os
import shutil
import sys

from . import nes, package, importer, coverage as cov

CORE_DIR = "Interface2037.PocketWIDENES"
PLATFORM = "pocketwide_nes"
# 3.0 beta3: the package slot (13) has parameters 0xC. The Pocket (OS 3.0, debug log on the author's Pocket, Dec 22)
# then looks for it in /Saves/<platform>/common/, under the ROM's own subfolders and name, and never writes it back
# (it isn't nonvolatile). The beta2 location (/Assets/pocketwide_nes/<core>/) was never read with 0xE.
PKG_ROOT = ("Saves", PLATFORM, "common")
ROM_ROOT = ("Assets", PLATFORM, "common")
OLD_PKG_DIR = ("Assets", PLATFORM, CORE_DIR)
STAGE_EXT = (".pwp", ".pwp.pwnes-tmp", ".pwp.pwnes-bak", ".pwp.stale", ".pwp.pwnes-old")


def _rom_subdir(rom_path, sd):
    """The ROM's folder under /Assets/pocketwide_nes/common/, as parts: from its inventory path when it was scanned
    on the card, otherwise from a file of the same name on the card (names only: no ROM is opened). Returns
    (parts, note) or (None, problem)."""
    # (review R3) a path is trusted only when it is on this card (under --sd): a scan of a backup or another
    # card names folders this card may not have; otherwise the name is looked up on the card, as for a PC scan
    top = os.path.join(sd, *ROM_ROOT)
    try:
        rel = os.path.relpath(os.path.abspath(rom_path), os.path.abspath(top))
    except ValueError:           # another drive (Windows)
        rel = os.pardir
    if not rel.startswith(os.pardir) and not os.path.isabs(rel):
        return rel.replace("\\", "/").split("/")[:-1], None
    base = os.path.basename(rom_path).lower()
    hits = []
    if os.path.isdir(top):
        for root, _, files in os.walk(top):
            if any(f.lower() == base for f in files):
                rel = os.path.relpath(root, top)
                hits.append([] if rel == "." else rel.replace("\\", "/").split("/"))
    if len(hits) == 1:
        return hits[0], None
    if not hits:
        return [], "not on the card yet: its package goes in /Saves/%s/common/ (the top folder); stage again if the ROM goes in a subfolder" % PLATFORM
    return None, "%d files on the card have this name, in %s: scan the card (pwnes scan <SD>/Assets/%s/common) so the inventory says which is this ROM" % (
        len(hits), ", ".join("/".join(h) or "(top)" for h in hits), PLATFORM)


def _rom_files(paths):
    for p in paths:
        if os.path.isfile(p):
            yield p
        else:
            for root, _, files in os.walk(p):
                for f in sorted(files):
                    if f.lower().endswith(".nes"):
                        yield os.path.join(root, f)


def _load_profiles(d):
    profs = {}
    if d and os.path.isdir(d):
        for f in sorted(os.listdir(d)):
            if f.endswith(".json"):
                try:
                    pr = json.load(open(os.path.join(d, f)))
                except (OSError, ValueError) as e:
                    print("warning: %s: %s" % (f, e), file=sys.stderr)
                    continue
                for h in pr.get("identity", {}).get("sha256", []) if isinstance(pr.get("identity", {}).get("sha256"), list) else [pr.get("identity", {}).get("sha256")]:
                    if h:
                        profs[h] = (f, pr)
    return profs


def cmd_scan(a):
    profs = _load_profiles(a.profiles)
    inv, seen, errors = [], {}, 0
    for p in _rom_files(a.paths):
        try:
            r = nes.parse_file(p)
        except (OSError, nes.RomError) as e:
            print("skip %s: %s" % (p, e), file=sys.stderr)
            errors += 1
            continue
        d = r.to_dict()
        d["path"] = os.path.relpath(p) if not a.absolute else os.path.abspath(p)
        d["builtin"] = {"0900E316": "Blaster Master (2.0.0 built-in)", "D3125CBF": "Metroid (2.0.0 built-in)"}.get(
            r.device_fp_128k) if r.prg_bytes == 0x20000 and r.mapper == 1 else None
        d["mapper_status"] = cov.mapper_status(r.mapper)
        d["profile"] = profs.get(r.sha256, (None,))[0]
        d["duplicate_of"] = seen.get(r.sha256)
        seen.setdefault(r.sha256, d["path"])
        inv.append(d)
    out = {"schema": "pwnes-inventory/1", "count": len(inv), "roms": inv}
    js = json.dumps(out, indent=1)
    if a.out:
        open(a.out, "w").write(js)
        print("%d ROMs, %d duplicates, %d skipped -> %s" % (len(inv), sum(1 for x in inv if x["duplicate_of"]), errors, a.out))
    else:
        print(js)
    return 0


def cmd_info(a):
    try:
        print(json.dumps(nes.parse_file(a.rom).to_dict(), indent=1))
    except (OSError, nes.RomError) as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    return 0


def cmd_draft(a):
    r = nes.parse_file(a.rom)
    facts = json.load(open(a.import_)) if a.import_ else None
    prof = importer.draft_profile(r, facts)
    js = json.dumps(prof, indent=1)
    if a.out:
        open(a.out, "w").write(js)
    else:
        print(js)
    gaps = prof.get("gaps", [])
    for g in gaps:
        print("gap: " + g, file=sys.stderr)
    return 1 if gaps else 0


def profile_mismatch(prof, r):
    """Reasons a profile doesn't belong to this ROM (empty when it does). A profile names its ROM by SHA-256
    (identity.sha256, one or more); sizes and mapper are checked too when the profile gives them."""
    idn = prof.get("identity", {})
    shas = idn.get("sha256")
    shas = shas if isinstance(shas, list) else [shas] if shas else []
    shas = [h.lower() for h in shas if isinstance(h, str) and len(h) == 64]
    why = []
    if not shas:
        why.append("the profile names no ROM (identity.sha256): add the SHA-256 that `pwnes scan` prints")
    elif r.sha256 not in shas:
        why.append("the profile is for another ROM (its SHA-256 %s, this ROM %s)" % (", ".join(h[:12] + "..." for h in shas), r.sha256[:12] + "..."))
    for k, v in (("mapper", r.mapper), ("prg_bytes", r.prg_bytes), ("chr_bytes", r.chr_bytes)):
        if k in idn and isinstance(idn[k], int) and idn[k] != v:
            why.append("profile %s %d, ROM %d" % (k, idn[k], v))
    return why


def cmd_build(a):
    prof = json.load(open(a.profile))
    r = nes.parse_file(a.rom)
    why = profile_mismatch(prof, r)
    if why:
        for w in why:
            print("error: " + w, file=sys.stderr)
        return 1
    man = dict(prof["package"])
    man["identity"] = {"device_fp": r.device_fp, "prg_bytes": r.prg_bytes, "chr_bytes": r.chr_bytes,
                       "mapper": r.mapper, "submapper": r.submapper, "sha256": r.sha256}
    code = open(a.program, "rb").read()
    try:
        pkg = package.build(man, code)
    except package.PackageError as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    probs = package.validate(pkg, r)
    if probs:
        for p in probs:
            print("problem: " + p, file=sys.stderr)
        return 1
    out = a.output or os.path.splitext(os.path.basename(a.rom))[0] + ".pwp"
    open(out, "wb").write(pkg)
    print("%s: %d bytes, fingerprint %s, %d DMA entries" % (out, len(pkg), r.device_fp, len(man["wide_view"].get("dma", []))))
    return 0


def cmd_validate(a):
    pkg = open(a.package, "rb").read()
    r = nes.parse_file(a.rom) if a.rom else None
    probs = package.validate(pkg, r)
    if a.verbose:
        print(package.describe(pkg))
    for p in probs:
        print("problem: " + p)
    print("ok" if not probs else "%d problem(s)" % len(probs))
    return 1 if probs else 0


def cmd_stage(a):
    """Copies packages to /Saves/pocketwide_nes/common/<the ROM's subfolders>/<rom name>.pwp, where the core's
    package slot (parameters 0xC) looks for them. Only .pwp files are ever written there, beside the saves: .sav,
    .resume and ROM files are never opened, moved or replaced. Each package goes only to the ROMs whose
    SHA-256 it was built for (its host identity), never by device fingerprint alone. Plans everything first; with
    any problem it writes nothing. An existing different file at a destination is only replaced with --replace.
    Files go in as a set: if it stops part way, the ones already placed are put back as they were, and leftovers of
    a staging cut off (power, card pulled) are recovered on the next run. Packages left on the card for another ROM
    are reported as stale (--prune-stale renames them to .pwp.stale).
    Never reads ROMs from the SD card beyond their names; never touches saves."""
    dest = os.path.join(a.sd, *PKG_ROOT)
    if not a.inventory:
        print("error: --inventory is needed: packages are matched to ROMs by SHA-256 (run `pwnes scan` first)", file=sys.stderr)
        return 2
    inv = json.load(open(a.inventory))
    problems, notes = [], []
    by_sha, by_dev = {}, {}
    for f in sorted(os.listdir(a.packages)):
        if not f.endswith(".pwp"):
            continue
        path = os.path.join(a.packages, f)
        b = open(path, "rb").read()
        probs = package.validate(b)
        if probs:
            problems.append("%s: %s" % (f, "; ".join(probs)))
            continue
        pr = package.parse(b)
        hs = pr.get("host_sha256")
        h = pr["header"]
        if not hs:
            problems.append("%s: no host identity (built before pwnes 3.0.1): rebuild it" % f)
            continue
        if hs in by_sha:
            problems.append("%s and %s are both for the same ROM (SHA-256 %s...)" % (by_sha[hs][0], f, hs[:12]))
            continue
        by_sha[hs] = (f, path, b, ("%08X" % h["fp"], h["prg_bytes"], h["chr_bytes"]))
        by_dev.setdefault(by_sha[hs][3], []).append(hs)
    plans = {}   # destination -> (package file, path, bytes, rom path, sha)
    for rom in inv["roms"]:
        sha = rom["sha256"]
        dev = (rom["device_fp"], rom["prg_bytes"], rom["chr_bytes"])
        if sha not in by_sha:
            others = [h for h in by_dev.get(dev, []) if h != sha]
            if others:
                notes.append("%s: no package of its own; %s has the same device fingerprint and sizes, so the core "
                             "can't tell them apart: it is not given that package" % (rom["path"], by_sha[others[0]][0]))
            continue
        f, path, b, pdev = by_sha[sha]
        if pdev != dev:
            problems.append("%s: package %s has the ROM's SHA-256 but another device identity" % (rom["path"], f))
            continue
        name = os.path.splitext(os.path.basename(rom["path"]))[0] + ".pwp"
        if len(name) > 255 or any(c in name for c in '<>:"|?*\\/'):
            problems.append("%s: its name can't be used on the SD card" % rom["path"])
            continue
        sub, why = _rom_subdir(rom["path"], a.sd)
        if sub is None:
            problems.append("%s: %s" % (rom["path"], why))
            continue
        if why:
            notes.append("%s: %s" % (rom["path"], why))
        if any(x in ("", ".", "..") or any(c in x for c in '<>:"|?*\\/') for x in sub):
            problems.append("%s: its folder on the card can't be used" % rom["path"])
            continue
        dst = os.path.join(dest, *(sub + [name]))
        key = os.path.normcase(dst).lower()
        if key in plans and plans[key][4] != sha:
            problems.append("%s and %s would both be %s (different games with the same file name): rename one" %
                            (plans[key][3], rom["path"], name))
            continue
        plans.setdefault(key, (f, path, b, rom["path"], sha, dst))
    # leftovers of an earlier staging that stopped half way (power cut, card pulled): finish or undo them first
    recover = []
    tree = []      # every package file under the package folder and its subfolders (nothing else is looked at)
    if os.path.isdir(dest):
        for root, _, files in os.walk(dest):
            tree += [os.path.join(root, n) for n in sorted(files) if n.lower().endswith(STAGE_EXT)]
    for pth in tree:
        n = os.path.basename(pth)
        if n.lower().endswith(".pwp.pwnes-bak"):
            recover.append(("restore", pth, pth[:-len(".pwnes-bak")]))
        elif n.lower().endswith(".pwp.pwnes-tmp"):
            recover.append(("drop", pth, None))
    # packages already on the card whose ROM name now belongs to another ROM (or to none): never used by that ROM
    # on beta2 unless the two ROMs share a device identity; reported, and moved aside with --prune-stale
    stale = []
    if tree:
        want = {os.path.normcase(v[5]).lower(): v[4] for v in plans.values()}
        names = {}
        for r in inv["roms"]:
            sub, _ = _rom_subdir(r["path"], a.sd)
            if sub is not None:
                names[os.path.normcase(os.path.join(dest, *(sub + [os.path.splitext(os.path.basename(r["path"]))[0] + ".pwp"]))).lower()] = r["sha256"]
        for pth in tree:
            n = os.path.basename(pth)
            if not n.lower().endswith(".pwp"):
                continue
            key = os.path.normcase(pth).lower()
            try:
                hs = package.parse(open(pth, "rb").read()).get("host_sha256")
            except package.PackageError:
                hs = None
            rom_sha = names.get(key)
            if key in want or (hs and rom_sha == hs):
                continue
            why = ("no ROM of that name in the inventory" if rom_sha is None else
                   "built for another ROM than the one now named %s" % os.path.splitext(n)[0] if hs else
                   "has no host identity, so it can't be matched")
            stale.append((pth, why))
    writes = []
    for key, (f, path, b, rp, sha, dst) in sorted(plans.items()):
        if os.path.exists(dst):
            old = open(dst, "rb").read()
            if old == b:
                print("unchanged %s" % dst)
                continue
            if not a.replace:
                problems.append("%s exists and differs from %s: left as it is (use --replace to update it)" % (dst, f))
                continue
        writes.append((path, dst, b))
    old_dir = os.path.join(a.sd, *OLD_PKG_DIR)
    if os.path.isdir(old_dir):
        olds = [n for n in sorted(os.listdir(old_dir)) if n.lower().endswith(".pwp")]
        if olds:
            notes.append("%d package(s) in %s, where beta2 put them: the core doesn't read that folder; they are left "
                         "as they are (delete them when you like)" % (len(olds), old_dir))
    for n in notes:
        print("note: " + n)
    for pth, why in stale:
        print(("stale: %s (%s)" % (pth, why)) + ("" if a.prune_stale else "; --prune-stale moves it to .pwp.stale"))
    for what, pth, dst in recover:
        print("%s: %s from a staging that stopped" % ("would recover" if a.dry_run else "recovering", pth))
    if problems:
        for p in problems:
            print("problem: " + p, file=sys.stderr)
        print("nothing written: %d problem(s)" % len(problems), file=sys.stderr)
        return 1
    for path, dst, b in writes:      # only ever a .pwp inside the package folder
        assert dst.lower().endswith(".pwp") and os.path.normcase(os.path.abspath(dst)).startswith(os.path.normcase(os.path.abspath(dest)) + os.sep)
        print(("would copy " if a.dry_run else "copy ") + "%s -> %s" % (path, dst))
    if a.prune_stale:
        for pth, _ in stale:
            print(("would move " if a.dry_run else "move ") + "%s -> %s.stale" % (pth, pth))
    if a.dry_run:
        return 0
    for what, pth, dst in recover:      # a .pwnes-bak is the file that was in place before: put it back
        if what == "restore":
            if os.path.exists(dst):
                os.replace(pth, dst + ".pwnes-old")   # both kept: the newer one stays in place
                print("kept both: %s and %s.pwnes-old" % (dst, dst), file=sys.stderr)
            else:
                os.replace(pth, dst)
        else:
            os.remove(pth)
    if a.prune_stale:
        for pth, _ in stale:
            os.replace(pth, pth + ".stale")
    if not writes:
        return 0
    tmps, done = [], []
    fail_after = int(os.environ.get("PWNES_TEST_FAIL_AFTER", "-1"))   # tests only: stop after n files are in place
    try:
        for path, dst, b in writes:            # every new file written in full and read back first
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            tmp = dst + ".pwnes-tmp"
            with open(tmp, "wb") as fh:
                fh.write(b)
                fh.flush()
                os.fsync(fh.fileno())
            if open(tmp, "rb").read() != b:
                raise OSError("read-back differs: %s" % tmp)
            tmps.append((tmp, dst))
        for tmp, dst in tmps:                  # then each moved into place, the old one kept until all are done
            if len(done) == fail_after:
                raise OSError("test stop after %d file(s)" % fail_after)
            bak = dst + ".pwnes-bak"
            had = os.path.exists(dst)
            if had:
                os.replace(dst, bak)
            os.replace(tmp, dst)
            done.append((dst, bak if had else None))
    except OSError as e:
        undone = 0
        for dst, bak in reversed(done):        # undo: every destination as it was before this run
            try:
                if bak:
                    os.replace(bak, dst)
                else:
                    os.remove(dst)
                undone += 1
            except OSError:
                pass
        for tmp, _ in tmps:
            if os.path.exists(tmp):
                os.remove(tmp)
        print("error: %s: staging stopped; %d of %d file(s) had been placed and %d were put back as they were; "
              "nothing else changed. Run the same command again." % (e, len(done), len(writes), undone), file=sys.stderr)
        return 1
    for dst, bak in done:
        if bak and os.path.exists(bak):
            os.remove(bak)
    return 0


def cmd_make(a):
    """facts + ROM -> profile, package, validation and a staging plan, as one step (tools/pwnes/make.py)"""
    from . import make
    rep = make.make(a.facts, a.rom, a.out, a.dry_run)
    if rep.get("ok") and a.sd:
        name = os.path.splitext(os.path.basename(a.rom))[0]
        import tempfile, shutil
        tmp = tempfile.mkdtemp(prefix="pwnes-make-")
        try:
            pk = os.path.join(tmp, "pk"); os.makedirs(pk)
            src = os.path.join(a.out, name + ".pwp") if (a.out and not a.dry_run) else None
            if src and os.path.exists(src):
                shutil.copy(src, pk)
            else:          # dry run: build the same package in the temporary folder
                rep2 = make.make(a.facts, a.rom, pk, False)
                if not rep2.get("ok"):
                    rep["problems"] = rep2.get("problems", [])
            inv = a.inventory
            if not inv:
                inv = os.path.join(tmp, "inv.json")
                json.dump({"roms": [nes.parse_file(a.rom).to_dict()]}, open(inv, "w"))
            ns = argparse.Namespace(sd=a.sd, packages=pk, inventory=inv, dry_run=not a.stage, replace=a.replace, prune_stale=False)
            import io, contextlib
            o, e = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(o), contextlib.redirect_stderr(e):
                rc = cmd_stage(ns)
            rep["staging"] = {"written": bool(a.stage and rc == 0), "rc": rc, "lines": (o.getvalue() + e.getvalue()).splitlines()}
            if rc != 0:
                rep["ok"] = False
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    if a.json:
        print(json.dumps(rep, indent=1))
    else:
        print("%s: %s" % (rep.get("facts"), "ok" if rep.get("ok") else "NOT BUILT"))
        for p in rep.get("problems", []):
            print("problem: " + p)
        for n in rep.get("notes", []):
            print("note: " + n)
        if rep.get("ok"):
            pk = rep["package"]
            print("package %s: %d bytes (program %d: the shared decoder plus this game's parameters), %d DMA entries, sha256 %s" %
                  (pk["file"], pk["bytes"], pk["code_bytes"], pk["dma_entries"], pk["sha256"][:16]))
            print("goes to SD:%s" % rep["stage_to"])
        for l in rep.get("staging", {}).get("lines", []):
            print("stage: " + l)
    if a.report:
        os.makedirs(os.path.dirname(os.path.abspath(a.report)), exist_ok=True)
        open(a.report, "w").write(json.dumps(rep, indent=1) + "\n")
    return 0 if rep.get("ok") else 1


def cmd_from_import(a):
    """a Windows-port export -> a facts draft; prints what preflight still needs when a ROM is given"""
    from . import make
    rom = nes.parse_file(a.rom) if a.rom else None
    f = make.from_import(json.load(open(a.export)), rom)
    txt = json.dumps(f, indent=1) + "\n"
    if a.output:
        open(a.output, "w").write(txt)
        print("wrote " + a.output)
    else:
        sys.stdout.write(txt)
    if rom is not None:
        r = make.plan(f, rom)
        print("%s" % ("ready to build" if r["ok"] else "%d thing(s) still needed before `pwnes make`:" % len(r["problems"])),
              file=sys.stderr)
        for p in r["problems"]:
            print("  - " + p, file=sys.stderr)
    return 0


def cmd_preflight(a):
    """what's still missing before `make` can build a package for this ROM (nothing is written)"""
    from . import make
    facts = json.load(open(a.facts))
    rom = nes.parse_file(a.rom)
    r = make.plan(facts, rom)
    print("ROM %s: mapper %d, PRG %d KB, CHR %s, %s header, SHA-256 %s" % (os.path.basename(a.rom), rom.mapper,
          rom.prg_bytes // 1024, "%d KB ROM" % (rom.chr_bytes // 1024) if rom.chr_bytes else "RAM", rom.format, rom.sha256))
    exp = facts.get("rom", {})
    for k in ("mapper", "prg_bytes", "chr_bytes"):
        if k in exp and not isinstance(exp[k], str):
            print("  %-9s expected %s: %s" % (k, exp[k], "matches" if exp[k] == getattr(rom, k) else "DIFFERS"))
    print("ready to build" if r["ok"] else "%d thing(s) still needed:" % len(r["problems"]))
    for p in r["problems"]:
        print("  - " + p)
    for n in r["notes"]:
        print("  note: " + n)
    return 0 if r["ok"] else 1


def cmd_coverage(a):
    db = cov.load_db(a.db)
    inv = json.load(open(a.inventory)) if a.inventory else None
    counts = cov.import_nes20db(a.nes20db) if a.nes20db else None
    print(cov.report(db, inv, counts))
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog="pwnes", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    s = sp.add_parser("scan"); s.add_argument("paths", nargs="+"); s.add_argument("--out"); s.add_argument("--profiles")
    s.add_argument("--absolute", action="store_true"); s.set_defaults(f=cmd_scan)
    s = sp.add_parser("info"); s.add_argument("rom"); s.set_defaults(f=cmd_info)
    s = sp.add_parser("draft"); s.add_argument("rom"); s.add_argument("--import", dest="import_"); s.add_argument("--out")
    s.set_defaults(f=cmd_draft)
    s = sp.add_parser("build"); s.add_argument("profile"); s.add_argument("--rom", required=True)
    s.add_argument("--program", required=True); s.add_argument("-o", "--output"); s.set_defaults(f=cmd_build)
    s = sp.add_parser("validate"); s.add_argument("package"); s.add_argument("--rom"); s.add_argument("-v", "--verbose", action="store_true")
    s.set_defaults(f=cmd_validate)
    s = sp.add_parser("stage"); s.add_argument("--sd", required=True); s.add_argument("--packages", required=True)
    s.add_argument("--inventory"); s.add_argument("--dry-run", action="store_true")
    s.add_argument("--replace", action="store_true", help="update existing packages that differ")
    s.add_argument("--prune-stale", action="store_true", help="rename packages left for another ROM to .pwp.stale"); s.set_defaults(f=cmd_stage)
    s = sp.add_parser("make", help="facts + ROM -> verified package (and a staging plan with --sd)")
    s.add_argument("facts"); s.add_argument("--rom", required=True); s.add_argument("--out", default="pwnes-out")
    s.add_argument("--dry-run", action="store_true", help="check and build in memory; write nothing")
    s.add_argument("--json", action="store_true", help="print the machine-readable report")
    s.add_argument("--report", help="also write the JSON report here")
    s.add_argument("--sd", help="SD card root (or a test folder) for the staging plan")
    s.add_argument("--inventory", help="pwnes scan output (default: this ROM alone)")
    s.add_argument("--stage", action="store_true", help="write to --sd (default: plan only)")
    s.add_argument("--replace", action="store_true"); s.set_defaults(f=cmd_make)
    s = sp.add_parser("from-import", help="Windows-port export (pwnes-import/1) -> facts draft (pwnes-facts/1)")
    s.add_argument("export"); s.add_argument("--rom"); s.add_argument("-o", "--output"); s.set_defaults(f=cmd_from_import)
    s = sp.add_parser("preflight", help="what facts are still needed for this ROM"); s.add_argument("facts")
    s.add_argument("--rom", required=True); s.set_defaults(f=cmd_preflight)
    s = sp.add_parser("coverage"); s.add_argument("--db"); s.add_argument("--inventory")
    s.add_argument("--nes20db", help="NES 2.0 XML database you downloaded yourself (read offline, nothing sent)")
    s.set_defaults(f=cmd_coverage)
    a = ap.parse_args(argv)
    try:
        return a.f(a)
    except (OSError, ValueError, KeyError) as e:
        print("error: %s" % e, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
