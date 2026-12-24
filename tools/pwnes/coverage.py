"""Mapper coverage database: what the upstream core has, what this build enables, what was compiled and what was
validated, and (from an imported cartridge database) how many games each mapper covers.

Levels kept apart on purpose: upstream (a module exists in rtl/upstream/cart.sv), enabled (in WV_MAPPER_SET),
compiled (a Quartus build of this revision with it enabled fitted and met timing), validated (a game ran, with
evidence). A mapper's name or metadata alone never moves a game up a level."""
import json
import os
import re
import xml.etree.ElementTree as ET
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
DB_DEFAULT = os.path.join(HERE, "..", "data", "mapper_db.json")

NAMES = {0: "NROM", 1: "MMC1 (SxROM)", 2: "UxROM", 3: "CNROM", 4: "MMC3 / MMC6 (TxROM)", 5: "MMC5 (ExROM)",
         7: "AxROM", 9: "MMC2 (PxROM)", 10: "MMC4 (FxROM)", 11: "Color Dreams", 13: "CPROM", 16: "Bandai FCG",
         18: "Jaleco SS88006", 19: "Namco 129/163", 21: "Konami VRC4", 22: "Konami VRC2a", 23: "Konami VRC2b/VRC4",
         24: "Konami VRC6a", 25: "Konami VRC4/VRC2", 26: "Konami VRC6b", 32: "Irem G-101", 33: "Taito TC0190",
         34: "BNROM / NINA-001", 48: "Taito TC0690", 65: "Irem H3001", 66: "GxROM", 67: "Sunsoft-3", 68: "Sunsoft-4",
         69: "Sunsoft FME-7 / 5B", 70: "Bandai 74161", 71: "Camerica / Codemasters", 73: "Konami VRC3",
         75: "Konami VRC1", 76: "Namco 109", 79: "NINA-03/06", 80: "Taito X1-005", 82: "Taito X1-017",
         85: "Konami VRC7", 86: "Jaleco JF-13", 87: "Jaleco/Konami CNROM-like", 88: "Namco 118 variant",
         89: "Sunsoft-2 (Ikki)", 92: "Jaleco JF-19", 93: "Sunsoft-2", 94: "UN1ROM", 95: "Namco 118 (NAMCOT-3425)",
         97: "Irem TAM-S1", 118: "TxSROM", 119: "TQROM", 140: "Jaleco JF-11/14", 152: "Bandai 74161 1-screen",
         154: "Namco 118 (NAMCOT-3453)", 180: "UNROM (Crazy Climber)", 184: "Sunsoft-1", 185: "CNROM with protection",
         206: "Namco 108 (DxROM)", 207: "Taito X1-005 alt", 210: "Namco 175/340"}


def scan_cart_sv(path):
    """(upstream mapper numbers, enabled set under WV_MAPPER_SET) from cart.sv"""
    s = open(path, encoding="latin-1").read()
    up = sorted({int(x) for x in re.findall(r"me\[(\d+)\]", s)})
    en = set()
    m = re.search(r"`ifdef WV_MAPPER_SET(.*?)`elsif", s, re.S)
    if m:
        en = {int(x) for x in re.findall(r"10'd(\d+):", m.group(1))}
    groups = {}
    for line in s.split("\n"):
        mm = re.match(r"\s*wire\s+(\w+)_en\s*=\s*(.*);", line)
        if mm:
            for x in re.findall(r"me\[(\d+)\]", mm.group(2)):
                groups[int(x)] = mm.group(1)
    return up, sorted(en), groups


def build_db(cart_sv, compiled=None, validated=None):
    up, en, groups = scan_cart_sv(cart_sv)
    rows = []
    for m in up:
        rows.append({"mapper": m, "name": NAMES.get(m, ""), "module": groups.get(m, "own"), "upstream": True,
                     "enabled": m in en, "compiled": bool(compiled and m in compiled.get("mappers", [])),
                     "compiled_in": compiled.get("revision") if compiled and m in compiled.get("mappers", []) else None,
                     "validated": (validated or {}).get(str(m), [])})
    return {"schema": "pwnes-mapper-db/1", "source": os.path.relpath(cart_sv), "mappers": rows}


def load_db(path=None):
    return json.load(open(path or DB_DEFAULT))


def mapper_status(m, db=None):
    try:
        db = db or load_db()
    except OSError:
        return "unknown (no mapper database)"
    for r in db["mappers"]:
        if r["mapper"] == m:
            if r["validated"]:
                return "validated"
            if r["compiled"]:
                return "compiled, not validated"
            if r["enabled"]:
                return "enabled, not compiled"
            return "upstream only (not in this build)"
    return "not implemented upstream"


def import_nes20db(xml_path):
    """Counts cartridges per mapper in an NES 2.0 XML database (NESdev nes20db format: <game> elements with
    <prgrom sha1/crc32/size>, <chrrom>, <pcb mapper submapper>, <console type region>; titles in the comment
    before each game). Counting rule: one entry per distinct PRG+CHR sha1 pair; Famicom Disk, VS and PlayChoice
    console types are excluded; licensed versus unlicensed can't be told from this file and is not claimed."""
    tree = ET.parse(xml_path)
    counts = defaultdict(set)
    skipped = 0
    for g in tree.getroot().iter("game"):
        pcb, con = g.find("pcb"), g.find("console")
        prg, chr_ = g.find("prgrom"), g.find("chrrom")
        if pcb is None or prg is None:
            skipped += 1
            continue
        if con is not None and con.get("type", "0") not in ("0",):
            continue
        key = (prg.get("sha1", ""), chr_.get("sha1", "") if chr_ is not None else "")
        counts[int(pcb.get("mapper", "-1"))].add(key)
    return {"source": os.path.basename(xml_path), "date": tree.getroot().get("date", "unknown"),
            "rule": "distinct PRG+CHR sha1, console type 0 only", "skipped": skipped,
            "per_mapper": {str(k): len(v) for k, v in sorted(counts.items())}}


def report(db, inventory=None, counts=None):
    out = []
    rows = db["mappers"]
    out.append("Mappers: %d upstream, %d enabled in this build, %d compiled, %d validated" % (
        len(rows), sum(r["enabled"] for r in rows), sum(r["compiled"] for r in rows), sum(bool(r["validated"]) for r in rows)))
    if counts:
        pm = counts["per_mapper"]
        total = sum(pm.values())
        cov = sum(pm.get(str(r["mapper"]), 0) for r in rows if r["enabled"])
        out.append("Cartridges in %s (%s, %s): %d; mappers enabled here cover %d (%.1f%%)" % (
            counts["source"], counts["date"], counts["rule"], total, cov, 100.0 * cov / max(total, 1)))
        enabled_mods = {r["module"] for r in rows if r["enabled"]}
        miss = sorted(((pm.get(str(r["mapper"]), 0), r) for r in rows if not r["enabled"]), key=lambda x: -x[0])
        out.append("Missing, by cartridges unlocked (cost: low = its module is already in the build):")
        for n, r in miss[:15]:
            out.append("  %4d  mapper %3d %-28s module %-12s cost %s" % (
                n, r["mapper"], r["name"], r["module"], "low" if r["module"] != "own" and r["module"] in enabled_mods else "new module"))
        unknown = sorted(int(k) for k in pm if int(k) not in {r["mapper"] for r in rows})
        if unknown:
            out.append("Mappers in the database with no upstream implementation: %s" % ", ".join(map(str, unknown[:30])))
    else:
        out.append("No cartridge database imported: game counts per mapper are unknown (run with an nes20db import).")
    if inventory:
        by = defaultdict(int)
        en = {r["mapper"] for r in rows if r["enabled"]}
        for rom in inventory["roms"]:
            by["runs (mapper enabled)" if rom["mapper"] in en else "plain NES needs mapper %d" % rom["mapper"]] += 1
        out.append("Your ROMs: " + ", ".join("%s: %d" % kv for kv in sorted(by.items())))
    return "\n".join(out)
