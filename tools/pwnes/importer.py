"""The Windows-port import contract (pwnes-import/1) and drafting profiles from it.

A port supervisor (later, e.g. the local Ollama one) writes what it learned about a game as JSON facts; this turns
them into a draft profile for a package. Schema: docs/import-contract.schema.json; example:
docs/examples/import-example.json. Nothing here reads ROM bytes beyond the identity in nes.RomInfo."""

SCHEMA = "pwnes-import/1"


def _n(v):
    if v is None:
        return None
    return int(v, 0) if isinstance(v, str) else int(v)


def check_facts(f):
    """Returns a list of problems with an import document."""
    p = []
    if f.get("schema") != SCHEMA:
        p.append("schema must be %s" % SCHEMA)
    ram = f.get("ram", {})
    for k, v in ram.items():
        if isinstance(v, dict):
            for kk, vv in v.items():
                if kk in ("lo", "hi", "row", "fine") and not 0 <= _n(vv) <= 0x7FF:
                    p.append("ram.%s.%s outside $0000-$07FF" % (k, kk))
        elif isinstance(v, list):
            if len(v) > 3:
                p.append("ram.%s: at most 3 bytes" % k)
            for i, vv in enumerate(v):
                if not 0 <= _n(vv) <= 0x7FF:
                    p.append("ram.%s[%d] outside $0000-$07FF" % (k, i))
        elif v is not None and not 0 <= _n(v) <= 0x7FF:
            p.append("ram.%s outside $0000-$07FF" % k)
    for i, r in enumerate(f.get("map", {}).get("prg_ranges", [])):
        if _n(r["len"]) <= 0 or _n(r["prg_offset"]) < 0:
            p.append("map.prg_ranges[%d] bad" % i)
    for e in f.get("evidence", []):
        if not e.get("fact") or not e.get("how"):
            p.append("evidence entries need fact and how")
    return p


def draft_profile(rom, facts=None):
    """rom: nes.RomInfo. facts: an import document or None. Returns a profile dict with a gaps list."""
    gaps = []
    prof = {
        "schema": "pwnes-profile/1",
        "title": (facts or {}).get("game", {}).get("title", ""),
        "identity": {"sha256": [rom.sha256], "crc32": rom.crc32, "mapper": rom.mapper, "submapper": rom.submapper,
                     "prg_bytes": rom.prg_bytes, "chr_bytes": rom.chr_bytes, "device_fp": rom.device_fp,
                     "region": rom.region},
        "capabilities": {"0": "identified (host hashes)"},
        "package": {"code": {"load": "0x8000", "entry": "0x8000", "size": "0x4000", "sources": []},
                    "wide_view": {"capture": {}, "camera": {}, "chr": {}, "hud": [0, 0], "dma": []}},
        "evidence": [],
        "gaps": gaps,
    }
    if not facts:
        gaps.append("no porting facts: capture addresses, camera rule and map location are unknown")
        gaps.append("no package program: write one (sdk/) or reuse a primitive")
        return prof
    probs = check_facts(facts)
    gaps.extend("import: " + x for x in probs)
    g = facts.get("game", {})
    if g.get("rom_sha256") and g["rom_sha256"] != rom.sha256:
        gaps.append("import facts are for a different ROM (sha256)")
    wv = prof["package"]["wide_view"]
    ram = facts.get("ram", {})
    cap = wv["capture"]
    if "area" in ram:
        cap["area"] = hex(_n(ram["area"]))
    cx, cy = ram.get("camera_x"), ram.get("camera_y")
    if cx:
        cap["cam_x_lo"], cap["cam_x_hi"] = hex(_n(cx["lo"])), hex(_n(cx.get("hi", cx["lo"])))
        wv["camera"]["x_shift"] = int(cx.get("unit_shift", 0))
    else:
        gaps.append("camera x location unknown")
    if cy:
        if "row" in cy:
            cap["cam_y_lo"], cap["cam_y_hi"] = hex(_n(cy["fine"])), hex(_n(cy["row"]))
            if int(cy.get("row_height", 240)) != 240:
                gaps.append("camera y rows of %s lines: only 240 is a hardware mode; use the program camera" % cy["row_height"])
                wv["camera"]["program"] = True
            wv["camera"]["y_rows_of_240"] = True
        else:
            cap["cam_y_lo"], cap["cam_y_hi"] = hex(_n(cy["lo"])), hex(_n(cy.get("hi", cy["lo"])))
            wv["camera"]["y_shift"] = int(cy.get("unit_shift", 0))
    else:
        gaps.append("camera y location unknown")
    for i, k in enumerate(("player_x_lo", "player_x_hi", "player_y_lo", "player_y_hi")):
        if k in ram:
            cap["player%d" % i] = hex(_n(ram[k]))
    for i, k in enumerate(ram.get("scroll", [])[:3]):
        cap["scroll%d" % i] = hex(_n(k))
    mp = facts.get("map", {})
    dst = 0
    for r in mp.get("prg_ranges", []):
        ln = (_n(r["len"]) + 3) & ~3
        src = _n(r["prg_offset"]) & ~7
        wv["dma"].append({"src": hex(src), "dst": hex(dst), "len": hex(ln), "to": "prg", "note": r.get("what", "")})
        dst += ln
    if dst > 0x8000:
        gaps.append("map windows need %d bytes; with a 16 KB program only 0x8000 fit" % dst)
    if not mp.get("prg_ranges"):
        gaps.append("map data location unknown")
    if rom.chr_bytes:
        banks = mp.get("chr_banks_4k", [])
        if banks:
            base = min(banks)
            if max(banks) - base >= 16:
                gaps.append("background CHR spans more than 16 4 KB banks: only 16 fit the CHR copy")
            wv["chr"]["base_bank"] = base
            wv["dma"].append({"src": hex(0x200000 + base * 4096), "dst": "0x0",
                              "len": hex(min(16, max(banks) - base + 1) * 4096), "to": "chr"})
        else:
            gaps.append("background CHR banks unknown")
    else:
        wv["chr"]["ram"] = True
    hud = facts.get("screen", {}).get("hud")
    if hud:
        wv["hud"] = [int(hud.get("x", 0)), int(hud.get("y", 0))]
    wv["no_room_grid"] = not mp.get("rooms")
    prof["evidence"] = facts.get("evidence", [])
    gaps.append("package program: map decoding for format '%s' has to be written or picked from sdk/primitives"
                % mp.get("format", "unknown"))
    return prof
