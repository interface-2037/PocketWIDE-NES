"""From port facts to a verified package: `pwnes make FACTS --rom ROM` (Phase 2).

Reads a pwnes-facts/1 facts file (docs/FACTS.md) and a ROM (read only), checks every fact against the ROM and
the limits of the frozen beta2 core, chooses the generic decoder's map family, and writes a profile, the package
and a JSON report. Nothing in the facts is executed: they are numbers, names and text. Anything critical that is
missing, contradictory, a placeholder or only guessed stops the build and is named, with the smallest input that
would settle it."""
import hashlib, json, os, time
from . import nes, package, decoder, importer

SCHEMA = "pwnes-facts/1"          # docs/FACTS.md; the Windows export (pwnes-import/1) converts with from_import()
# beta2's limits (d5011b5): 14 mappers in WV_MAPPER_SET, 12 capture slots of RAM $0000-$07FF, a 48 KB PRG copy (the
# decoder lives at 0x8000-0xBFFF), a 64 KB CHR copy (16 x 4 KB banks), 256 DMA entries, a 256 x 256 tile map
# (wraps), an 11-bit camera (2,048 pixels), the 180-frame watchdog
BETA2_MAPPERS = [0, 1, 2, 3, 4, 7, 9, 10, 66, 94, 118, 119, 180, 206]
COPY_DATA_END = decoder.LOAD           # ROM windows go below the decoder
MAX_TILES, MAX_PX = 256, 2048
CONFIDENT = ("verified", "observed")   # what may go into a package without a human's word
CRITICAL = ["rom.identity", "ram.camera_x", "ram.camera_y", "map.format", "map.levels"]
CAPTURE_KEYS = ["area", "cam_x_lo", "cam_x_hi", "cam_y_lo", "cam_y_hi", "player0", "player1", "player2", "player3",
                "scroll0", "scroll1", "scroll2"]
SLOT = {k: i for i, k in enumerate(CAPTURE_KEYS)}
# cost model for the paint (picorv32 in the core: about 89,000 instructions per NES frame; measured in simulation
# for tilemap and rle; the metatile figure is an upper bound from the decoder's loop)
INSTR_PER_FRAME = 89000
INSTR_PER_TILE = {"tilemap": 40, "rle-rows": 30, "metatile-rooms": 45}


class FactsError(ValueError):
    pass


def _n(v, what, problems, lo=None, hi=None):
    """an integer from a fact, or None with a problem (strings like "0x40"; placeholders refused)"""
    if v is None:
        problems.append("%s is missing" % what)
        return None
    if isinstance(v, bool) or (isinstance(v, str) and v.strip().lower() in ("", "?", "unknown", "todo", "tbd", "xx", "0x??")):
        problems.append("%s is a placeholder (%r): give the value" % (what, v))
        return None
    try:
        x = int(v, 0) if isinstance(v, str) else int(v)
    except (TypeError, ValueError):
        problems.append("%s is not a number: %r" % (what, v))
        return None
    if (lo is not None and x < lo) or (hi is not None and x > hi):
        problems.append("%s = %s is outside %s..%s" % (what, v, lo, hi))
        return None
    return x


def _confidence(facts):
    c = {}
    for e in facts.get("evidence", []):
        if isinstance(e, dict) and e.get("fact"):
            c[e["fact"]] = (str(e.get("confidence", "")).lower(), e.get("how", ""), e.get("source", ""))
    return c


def plan(facts, rom):
    """facts dict + nes.RomInfo -> (result dict). result["ok"] tells whether a package can be built; result holds
    "problems" (each with the smallest missing input), "notes", the decoder parameters, DMA windows and capture map."""
    P, notes = [], []
    res = {"ok": False, "problems": P, "notes": notes}
    if facts.get("schema") != SCHEMA:
        P.append("schema must be %s" % SCHEMA)
        return res
    conf = _confidence(facts)
    for k in CRITICAL:
        c = conf.get(k)
        if not c:
            P.append("evidence for %s is missing: add an evidence entry saying how it was found (confidence verified or observed)" % k)
        elif c[0] not in CONFIDENT:
            P.append("%s is only %r: confirm it (verified or observed) before it goes into a package" % (k, c[0] or "unrated"))
    # --- the ROM: identity, mapper, board
    rf = facts.get("rom", {})
    want = rf.get("sha256")
    if not want or not isinstance(want, str) or len(want) != 64:
        P.append("rom.sha256 is missing: the SHA-256 `pwnes scan` prints for the ROM these facts were found on")
    elif want.lower() != rom.sha256:
        P.append("these facts are for another ROM (rom.sha256 %s..., this ROM %s...): a different dump, revision or region"
                 % (want[:12], rom.sha256[:12]))
    for k, v in (("mapper", rom.mapper), ("prg_bytes", rom.prg_bytes), ("chr_bytes", rom.chr_bytes)):
        if k in rf and _n(rf[k], "rom." + k, P) not in (None, v):
            P.append("rom.%s says %s, the ROM has %d" % (k, rf[k], v))
    if rom.mapper not in BETA2_MAPPERS:
        P.append("mapper %d isn't in the beta2 core (it has %s): needs a core build" % (rom.mapper, ", ".join(map(str, BETA2_MAPPERS))))
    if rom.trainer:
        P.append("the ROM has a trainer: not supported by the core's loader")
    chr_src = facts.get("map", {}).get("chr", {}).get("source", "ram" if rom.chr_bytes == 0 else "rom")
    if chr_src == "rom" and rom.chr_bytes == 0:
        P.append("map.chr.source is rom but the ROM has no CHR ROM (CHR RAM board): use \"ram\"")
    if chr_src == "ram" and rom.chr_bytes != 0:
        notes.append("map.chr.source is ram on a CHR-ROM board: the wide view follows CHR RAM writes, which never come")
    # --- RAM captures
    ram = facts.get("ram", {})
    cap = {}
    def capture(key, v, what):
        a = _n(v, what, P, 0, 0x7FF)
        if a is not None:
            cap[key] = a
    if "area" in ram:
        capture("area", ram["area"], "ram.area")
    cx = ram.get("camera_x")
    cy = ram.get("camera_y")
    cam = {"xsh": 0, "ysh": 0, "yrows": 0}
    if not isinstance(cx, dict):
        P.append("ram.camera_x is missing: the RAM bytes of the camera's x position ({\"lo\", \"hi\"})")
    else:
        capture("cam_x_lo", cx.get("lo"), "ram.camera_x.lo")
        if "hi" in cx:
            capture("cam_x_hi", cx.get("hi"), "ram.camera_x.hi")
        elif (facts.get("camera") or {}).get("mode") == "rooms":
            cam["xmask"] = 0xFF
            notes.append("camera x is one byte inside the room; the room number adds the rest")
        else:
            P.append("ram.camera_x.hi is missing: the camera's high byte (only a rooms camera may leave it out)")
        cam["xsh"] = _n(cx.get("shift", 0), "ram.camera_x.shift", P, 0, 7) or 0
    if not isinstance(cy, dict):
        P.append("ram.camera_y is missing: its RAM bytes, or {\"fixed\": 0} for a game that never scrolls vertically")
    elif "fixed" in cy:
        if _n(cy["fixed"], "ram.camera_y.fixed", P, 0, 0) is None:
            P.append("ram.camera_y.fixed: only 0 is supported (a level that doesn't scroll vertically)")
        cam["yrows"] = 2
        notes.append("camera y is fixed at 0: the decoder places the NES picture itself (program camera, a frame late)")
    elif "row" in cy or "fine" in cy:
        capture("cam_y_lo", cy.get("fine"), "ram.camera_y.fine")
        capture("cam_y_hi", cy.get("row"), "ram.camera_y.row")
        rh = _n(cy.get("row_height", 240), "ram.camera_y.row_height", P)
        if rh not in (None, 240):
            P.append("ram.camera_y.row_height %s: the core only knows rows of 240 lines" % cy.get("row_height"))
        cam["yrows"] = 1
    else:
        capture("cam_y_lo", cy.get("lo"), "ram.camera_y.lo")
        if "hi" in cy:
            capture("cam_y_hi", cy.get("hi"), "ram.camera_y.hi")
        elif (facts.get("camera") or {}).get("mode") == "rooms":
            cam["ymask"] = 0xFF
        else:
            P.append("ram.camera_y.hi is missing: the camera's high byte (only a rooms camera may leave it out)")
        cam["ysh"] = _n(cy.get("shift", 0), "ram.camera_y.shift", P, 0, 7) or 0
    for i, k in enumerate(("player0", "player1", "player2", "player3")):
        if ram.get(k) is not None:
            capture(k, ram[k], "ram." + k)
    for i, a in enumerate(ram.get("scroll", [])[:3]):
        capture("scroll%d" % i, a, "ram.scroll[%d]" % i)
    if len(ram.get("scroll", [])) > 3:
        P.append("ram.scroll: the core captures at most 3 bytes")
    rooms = facts.get("camera", {})
    cam["cam_mode"] = 1 if cam["yrows"] == 2 else 0
    if rooms.get("mode") == "rooms":
        cam["cam_mode"] = 1
        for ax in ("x", "y"):
            src = rooms.get("room_" + ax)
            if src is None:
                continue
            if src not in SLOT:
                P.append("camera.room_%s must name a captured RAM slot (%s), not %r" % (ax, ", ".join(SLOT), src))
                continue
            if src not in cap:
                P.append("camera.room_%s uses slot %s, but ram has no address for it" % (ax, src))
            cam["room%s_src" % ax] = SLOT[src]
            cam["room_px_%s" % ("w" if ax == "x" else "h")] = _n(rooms.get("room_px_" + ("w" if ax == "x" else "h")), "camera.room_px_" + ("w" if ax == "x" else "h"), P, 1, 2048) or 0
    elif rooms.get("mode") not in (None, "hardware"):
        P.append("camera.mode %r unknown (hardware or rooms)" % rooms.get("mode"))
    if len(set(cap.values())) < len([k for k in cap if k != "cam_y_lo" or "fixed" not in (cy or {})]):
        notes.append("two capture slots read the same RAM byte")
    # --- the map
    m = facts.get("map", {})
    fmt = m.get("format")
    if fmt not in decoder.FORMATS:
        P.append("map.format %r isn't a supported family (%s): this game needs a decoder of its own (engineering)"
                 % (fmt, ", ".join(decoder.FORMATS)))
        res.update(capture=cap)
        return res
    levels = m.get("levels") or []
    if not levels:
        P.append("map.levels is missing: at least one level with prg_offset, width_tiles, height_tiles")
    if len(levels) > decoder.LEVELS:
        P.append("map.levels: at most %d in one package" % decoder.LEVELS)
    if len(levels) > 1 and "area" not in cap:
        P.append("map.levels has %d levels but ram.area is missing: the decoder can't tell which shows" % len(levels))
    prm = {"format": decoder.FORMATS[fmt], "nlevels": min(len(levels), decoder.LEVELS)}
    prm.update(cam)
    # ROM windows: every byte the decoder reads, copied by the DMA table below 0x8000 of the PRG copy
    need = []   # (prg_offset, length, what)
    lv_info = []
    for i, L in enumerate(levels[:decoder.LEVELS]):
        off = _n(L.get("prg_offset"), "map.levels[%d].prg_offset" % i, P, 0, rom.prg_bytes - 1)
        w = _n(L.get("width_tiles"), "map.levels[%d].width_tiles" % i, P, 1, MAX_TILES)
        h = _n(L.get("height_tiles"), "map.levels[%d].height_tiles" % i, P, 1, MAX_TILES)
        area = L.get("area", "any")
        a = 0xFFFFFFFF if area == "any" else _n(area, "map.levels[%d].area" % i, P, 0, 255)
        lv_info.append((off, w, h, a))
    if any(v is None for li in lv_info for v in li):
        res.update(capture=cap)
        return res
    if fmt == "tilemap":
        t = m.get("tilemap", {})
        order = t.get("order")
        if order not in ("rows", "columns"):
            P.append("map.tilemap.order is %s: rows or columns (how the tiles run in ROM)" % ("missing" if order is None else repr(order)))
        prm["tm_order"] = 1 if order == "columns" else 0
        for i, (off, w, h, a) in enumerate(lv_info):
            line = _n(t.get("line_bytes"), "map.tilemap.line_bytes (bytes from one row or column to the next)", P, 1, 4096)
            prm["tm_line"] = line or 0
            if line is not None:
                need.append((off, (w if order == "columns" else h) * line, "level %d tiles" % i))
    elif fmt == "rle-rows":
        r = m.get("rle", {})
        prm["rle_skip"] = _n(r.get("skip"), "map.rle.skip (bytes before the first run; 0 if none)", P, 0, 255) or 0
        for i, (off, w, h, a) in enumerate(lv_info):
            ln = _n(m.get("levels")[i].get("data_bytes"), "map.levels[%d].data_bytes (the run-length data's length)" % i, P, 1, 0x8000)
            if ln:
                need.append((off, ln, "level %d run-length rows" % i))
    else:
        t = m.get("metatiles", {})
        g = {k: _n(t.get(k), "map.metatiles." + k, P, lo, hi) for k, lo, hi in
             (("defs_prg_offset", 0, rom.prg_bytes - 1), ("count", 1, 256), ("def_stride", 5, 64), ("room_w", 1, 16),
              ("room_h", 1, 16), ("rooms_prg_offset", 0, rom.prg_bytes - 1), ("rooms", 1, 255), ("room_stride", 1, 4096))}
        if any(v is None for v in g.values()):
            res.update(capture=cap)
            return res
        if g["room_stride"] < g["room_w"] * g["room_h"]:
            P.append("map.metatiles.room_stride %d is shorter than a room (%d x %d)" % (g["room_stride"], g["room_w"], g["room_h"]))
        for i, (off, w, h, a) in enumerate(lv_info):
            if w % (g["room_w"] * 2) or h % (g["room_h"] * 2):
                P.append("map.levels[%d]: %d x %d tiles isn't a whole number of %d x %d-tile rooms" % (i, w, h, g["room_w"] * 2, g["room_h"] * 2))
            need.append((off, (w // (g["room_w"] * 2)) * (h // (g["room_h"] * 2)), "level %d room grid (one byte a room, rows first)" % i))
            if "grid" in levels[i]:
                P.append("map.levels[%d].grid: the grid's size comes from width_tiles and height_tiles" % i)
        need.append((g["defs_prg_offset"], g["count"] * g["def_stride"], "metatile definitions"))
        need.append((g["rooms_prg_offset"], g["rooms"] * g["room_stride"], "rooms"))
        emp = t.get("empty", {})
        prm.update(mt_stride=g["def_stride"], room_w=g["room_w"], room_h=g["room_h"], room_stride=g["room_stride"],
                   empty_tile=_n(emp.get("tile", 0), "empty.tile", P, 0, 255) or 0,
                   empty_pal=_n(emp.get("palette", 0), "empty.palette", P, 0, 3) or 0)
    # palette
    pal = m.get("palette") or {"mode": None if fmt != "tilemap" else "missing"}
    pm = pal.get("mode")
    if fmt == "metatile-rooms" or fmt == "rle-rows":
        if pm not in (None, "own"):
            notes.append("map.palette is ignored for %s: the palette comes with each tile" % fmt)
    elif pm == "fixed":
        prm.update(pal_mode=0, pal_fixed=_n(pal.get("palette", 0), "map.palette.palette", P, 0, 3) or 0)
    elif pm == "bands":
        b = pal.get("bands") or []
        if not 1 <= len(b) <= decoder.BANDS:
            P.append("map.palette.bands: 1 to %d [last row + 1, palette] pairs" % decoder.BANDS)
        ends = [_n(x[0], "band end", P, 1, 256) for x in b]
        if ends and None not in ends and ends != sorted(ends):
            P.append("map.palette.bands must go down the map in order")
        prm.update(pal_mode=1, nbands=len(b), band_end=ends, band_pal=[_n(x[1], "band palette", P, 0, 3) for x in b])
    elif pm == "array":
        po = _n(pal.get("offset"), "map.palette.offset (from the level's prg_offset)", P, 0, 0x8000)
        prm.update(pal_mode=2, pal_off=po or 0)
        if po is not None:
            for i, (off, w, h, a) in enumerate(lv_info):
                need.append((off + po, w * h, "level %d palette bytes" % i))
    elif pm == "missing":
        P.append("map.palette is missing: which palette each tile uses (fixed, bands or array)")
    else:
        P.append("map.palette.mode %r unknown (fixed, bands, array)" % pm)
    # place the windows (8-aligned sources, merged when they touch)
    spans = sorted((o & ~7, ((o + n + 7) & ~7)) for o, n, _ in need if o is not None and n)
    merged = []
    for a, b in spans:
        if b > rom.prg_bytes:
            P.append("map data runs past the end of PRG (0x%X..0x%X, PRG is 0x%X bytes)" % (a, b, rom.prg_bytes))
        if merged and a <= merged[-1][1]:
            merged[-1][1] = max(merged[-1][1], b)
        else:
            merged.append([a, b])
    dma, dst, xlat = [], 0, []
    for a, b in merged:
        dma.append({"src": "0x%X" % a, "dst": "0x%X" % dst, "len": "0x%X" % (b - a), "to": "prg"})
        xlat.append((a, b, dst))
        dst += b - a
    if dst > COPY_DATA_END:
        P.append("the map's ROM windows take %d bytes; the PRG copy has %d below the decoder: split the levels into two packages" % (dst, COPY_DATA_END))
    def to_copy(o):
        for a, b, d in xlat:
            if a <= o < b:
                return d + (o - a)
        return 0
    prm["level_off"] = [to_copy(li[0]) for li in lv_info]
    prm["level_w"] = [li[1] for li in lv_info]
    prm["level_h"] = [li[2] for li in lv_info]
    prm["level_area"] = [li[3] for li in lv_info]
    if fmt == "metatile-rooms":
        prm["mt_defs"] = to_copy(g["defs_prg_offset"])
        prm["rooms_off"] = to_copy(g["rooms_prg_offset"])
    for li in lv_info:
        if li[1] * 8 > MAX_PX or li[2] * 8 > MAX_PX:
            P.append("a level wider or taller than 2,048 pixels: the core's camera has 11 bits")
    # CHR
    cs = m.get("chr", {})
    base = _n(cs.get("base_bank_4k", 0), "map.chr.base_bank_4k", P, 0, 15) or 0
    chr_cfg = {"base_bank": base, "ram": chr_src == "ram"}
    if chr_src == "rom":
        n = min(rom.chr_bytes, 0x10000)
        dma.append({"src": "0x200000", "dst": "0x0", "len": "0x%X" % n, "to": "chr"})
        if rom.chr_bytes > 0x10000:
            notes.append("CHR ROM is %d KB: only the first 64 KB are in the CHR copy" % (rom.chr_bytes // 1024))
    # view
    v = facts.get("view", {})
    out = v.get("outside", {})
    prm["fill_rows"] = _n(out.get("rows", 0), "view.outside.rows", P, 0, 100) or 0
    for side in ("above", "below", "beside"):
        s = out.get(side, {})
        key = "side" if side == "beside" else side
        prm[key + "_tile"] = _n(s.get("tile", 0), "view.outside.%s.tile" % side, P, 0, 255) or 0
        prm[key + "_pal"] = _n(s.get("palette", 0), "view.outside.%s.palette" % side, P, 0, 3) or 0
    prm["view_y_mode"] = 1 if v.get("vertical") == "centre" else 0
    ban = v.get("banner")
    if ban:
        cells = []
        for c in ban.get("cells", []):
            if c is None:
                cells.append(0xFFFF)
            elif isinstance(c, str):
                cells.extend(ord(ch) & 0xFF for ch in c)
            else:
                cells.append(_n(c, "view.banner cell", P, 0, 255) or 0)
        if len(cells) > decoder.BANNER:
            P.append("view.banner: at most %d cells" % decoder.BANNER)
        prm.update(banner=cells[:decoder.BANNER], banner_len=min(len(cells), decoder.BANNER),
                   banner_row=_n(ban.get("row", -5), "view.banner.row", P, -100, 255) or 0,
                   banner_repeat=_n(ban.get("every", 32), "view.banner.every", P, 1, 256) or 32,
                   banner_pal=_n(ban.get("palette", 0), "view.banner.palette", P, 0, 3) or 0)
    else:
        notes.append("no view.banner: nothing on screen says the package loaded")
    # frame time: the paint runs once per level; the watchdog allows 180 frames without a commit
    tiles = max([li[1] * li[2] for li in lv_info] or [0]) + 256 * 2 * prm["fill_rows"]
    frames = tiles * INSTR_PER_TILE[fmt] / INSTR_PER_FRAME
    if frames > 120:
        P.append("painting a level would take about %.0f frames (watchdog: 180): make the levels smaller" % frames)
    res.update(ok=not P, params=prm, dma=dma, capture=cap, chr=chr_cfg, camera=cam,
               estimate={"paint_frames": round(frames, 1), "copy_bytes": dst})
    return res


def manifest(facts, rom, r):
    """the profile's package section, as `pwnes build` takes it"""
    cap = {k: "0x%X" % v for k, v in r["capture"].items()}
    cam = r["camera"]
    cy = facts.get("ram", {}).get("camera_y", {})
    if isinstance(cy, dict) and "fixed" in cy:          # no RAM for y: both y slots read a byte that never moves
        cap.pop("cam_y_lo", None); cap.pop("cam_y_hi", None)
    return {"identity": {"device_fp": rom.device_fp, "prg_bytes": rom.prg_bytes, "chr_bytes": rom.chr_bytes,
                         "mapper": rom.mapper, "submapper": rom.submapper, "sha256": rom.sha256},
            "code": {"load": "0x8000", "entry": "0x8000", "size": "0x4000", "decoder": "pwdec/1"},
            "wide_view": {"capture": cap,
                          "camera": {"x_shift": cam["xsh"], "y_shift": cam["ysh"], "y_rows_of_240": bool(cam["yrows"]),
                                     "program": cam.get("cam_mode") == 1},
                          "chr": r["chr"], "hud": [0, 0], "no_room_grid": True, "dma": r["dma"]}}


def make(facts_path, rom_path, out_dir=None, dry_run=False):
    """the whole run; returns the JSON report (dict). Writes into out_dir unless dry_run."""
    t0 = time.perf_counter()
    rep = {"schema": "pwnes-make/1", "facts": os.path.basename(facts_path), "ok": False}
    try:
        facts = json.load(open(facts_path))
    except (OSError, ValueError) as e:
        rep["problems"] = ["facts file unreadable: %s" % e]
        return rep
    rom = nes.parse_file(rom_path)
    rep["rom"] = {"file": os.path.basename(rom_path), "sha256": rom.sha256, "mapper": rom.mapper, "prg_bytes": rom.prg_bytes,
                  "chr_bytes": rom.chr_bytes, "format": rom.format, "device_fp": rom.device_fp}
    t1 = time.perf_counter()
    r = plan(facts, rom)
    rep.update(problems=r["problems"], notes=r["notes"])
    rep["timings_ms"] = {"identify": round((t1 - t0) * 1e3, 2), "plan": round((time.perf_counter() - t1) * 1e3, 2)}
    if not r["ok"]:
        return rep
    t2 = time.perf_counter()
    man = manifest(facts, rom, r)
    code = decoder.program(r["params"])
    pkg = package.build(man, code)
    probs = package.validate(pkg, rom)
    t3 = time.perf_counter()
    rep["timings_ms"]["build_and_validate"] = round((t3 - t2) * 1e3, 2)
    if probs:
        rep["problems"] = probs
        return rep
    name = os.path.splitext(os.path.basename(rom_path))[0]
    rep.update(ok=True, decoder={"name": "pwdec/1", "image_sha256": decoder.image_sha256()},
               package={"file": name + ".pwp", "bytes": len(pkg), "sha256": hashlib.sha256(pkg).hexdigest(),
                        "dma_entries": len(r["dma"]), "code_bytes": len(code)},
               estimate=r["estimate"], params=r["params"],
               stage_to="/Saves/pocketwide_nes/common/" + name + ".pwp")   # in the ROM's own subfolders, if it has any (pwnes stage)
    if out_dir and not dry_run:
        os.makedirs(out_dir, exist_ok=True)
        prof = {"schema": "pwnes-profile/1", "title": facts.get("game", {}).get("title", name),
                "identity": dict(man["identity"], sha256=[rom.sha256]), "generated_by": "pwnes make", "package": man}
        open(os.path.join(out_dir, name + ".profile.json"), "w").write(json.dumps(prof, indent=1) + "\n")
        open(os.path.join(out_dir, name + ".pwp"), "wb").write(pkg)
    return rep


def from_import(imp, rom=None):
    """A Windows-port export (pwnes-import/1, docs/import-contract.schema.json) -> a pwnes-facts/1 draft.
    Copies only what the export states; everything `make` needs that the export doesn't hold is left out, so
    `preflight` names it. Never guesses: no addresses, offsets or formats are invented, and evidence keeps its
    confidence (a "guess" stays a guess, which `make` refuses until someone confirms it)."""
    if imp.get("schema") != importer.SCHEMA:
        raise ValueError("not a %s export" % importer.SCHEMA)
    g = imp.get("game", {})
    f = {"schema": SCHEMA, "produced_by": "pwnes from-import of: %s" % imp.get("produced_by", "an unnamed export"),
         "game": {k: g[k] for k in ("title", "region", "revision") if k in g}, "rom": {}, "ram": {}, "map": {},
         "evidence": [dict(e) for e in imp.get("evidence", []) if isinstance(e, dict)]}
    if g.get("rom_sha256"):
        f["rom"]["sha256"] = g["rom_sha256"]
    if rom is not None:
        f["rom"].update(mapper=rom.mapper, prg_bytes=rom.prg_bytes, chr_bytes=rom.chr_bytes)
        if not g.get("rom_sha256"):
            f["rom"]["sha256"] = rom.sha256
            f["evidence"].append({"fact": "rom.identity", "how": "pwnes from-import --rom (the ROM given on this PC)",
                                  "confidence": "verified"})
    r = imp.get("ram", {})
    if "area" in r:
        f["ram"]["area"] = r["area"]
    for ax in ("camera_x", "camera_y"):
        c = r.get(ax)
        if isinstance(c, dict):
            d = {k: c[k] for k in ("lo", "hi", "fine", "row", "row_height") if k in c}
            if "unit_shift" in c:
                d["shift"] = c["unit_shift"]
            f["ram"][ax] = d
    for src, dst in (("player_x_lo", "player0"), ("player_x_hi", "player1"), ("player_y_lo", "player2"), ("player_y_hi", "player3")):
        if src in r:
            f["ram"][dst] = r[src]
    if r.get("scroll"):
        f["ram"]["scroll"] = list(r["scroll"])
    m = imp.get("map", {})
    if m.get("format"):
        f["map"]["format"] = m["format"]
    if m.get("prg_ranges"):
        f["map"]["prg_ranges_from_export"] = m["prg_ranges"]     # a hint for whoever fills in map.levels
    if m.get("chr_banks_4k"):
        f["map"]["chr"] = {"base_bank_4k": min(m["chr_banks_4k"])}
    return f
