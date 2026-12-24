# Facts files and `pwnes make`: from a ROM and its facts to a package

`pwnes make` takes a ROM (read only) and a small facts file, and gives back a checked wide-view package for the
unchanged PocketWIDE NES core (3.0.0-beta2 and later), its profile, a JSON report and, with `--sd`, a staging plan.
It writes no code: every package carries the same precompiled decoder (`sdk/decoders/pwdec.bin`, built from
`pwdec.c`) and this game's parameters. Nothing goes online.

```
Linux / macOS
  python3 -m tools.pwnes preflight game.facts.json --rom /path/game.nes
  python3 -m tools.pwnes make game.facts.json --rom /path/game.nes --out pwnes-out --report pwnes-out/make.json
  python3 -m tools.pwnes make game.facts.json --rom /path/game.nes --dry-run --sd /media/POCKET   (plan only)
  python3 -m tools.pwnes make game.facts.json --rom /path/game.nes --sd /tmp/sd-staging --stage   (writes there)

Windows (PowerShell, from the repository folder)
  py -m tools.pwnes preflight .\game.facts.json --rom <your ROM folder>\game.nes
  py -m tools.pwnes make .\game.facts.json --rom <your ROM folder>\game.nes --out .\pwnes-out --report .\pwnes-out\make.json
  py -m tools.pwnes make .\game.facts.json --rom <your ROM folder>\game.nes --dry-run --sd E:\
```

`--stage` copies into the folder given to `--sd` as one all-or-nothing step (see `pwnes stage`). Point it at a
staging folder and copy that to the card yourself; nothing here writes to a card on its own.

Exit status: 0 built (or would build, with `--dry-run`), 1 refused. With `--json` the report goes to stdout;
`--report FILE` writes it as well. A report looks like this (from PWIDE ROOMS):

```json
{"schema": "pwnes-make/1", "facts": "pwide_rooms.facts.json", "ok": true,
 "rom": {"file": "pwide_rooms.nes", "sha256": "711cb75a…", "mapper": 2, "prg_bytes": 65536, "chr_bytes": 0,
         "format": "iNES", "device_fp": 59554299},
 "problems": [],
 "notes": ["camera x is one byte inside the room; the room number adds the rest", "…"],
 "timings_ms": {"identify": 17.31, "plan": 0.51, "build_and_validate": 0.41},
 "decoder": {"name": "pwdec/1", "image_sha256": "…"},
 "package": {"file": "pwide_rooms.pwp", "bytes": 3232, "sha256": "…", "dma_entries": 4, "code_bytes": 3016},
 "estimate": {"paint_frames": 13.3, "copy_bytes": 2776},
 "params": {"format": 3, "nlevels": 2, "cam_mode": 1, "…": "…"},
 "stage_to": "/Saves/pocketwide_nes/common/pwide_rooms.pwp"}
```

## What the command checks, and what it refuses

It never guesses. A fact that is missing, a placeholder (`"?"`, `"unknown"`, `"todo"`…), out of range, or that
contradicts the ROM stops the build, and each problem names the smallest thing to add. In particular:

- `rom.sha256` must be the SHA-256 that `pwnes scan` prints for this ROM; mapper and sizes must match the header.
- The five critical facts (`rom.identity`, `ram.camera_x`, `ram.camera_y`, `map.format`, `map.levels`) each need an
  `evidence` entry with confidence `verified` or `observed`. A `guess` is refused until someone confirms it.
- The mapper must be one beta2 runs (0, 1, 2, 3, 4, 7, 9, 10, 66, 94, 118, 119, 180, 206).
- RAM addresses must be $0000-$07FF, and there are 12 capture slots.
- The map must be one of the decoder's layouts below; anything else is "needs a decoder of its own (engineering)".
  Format details (run-length skip, tilemap order and line length, palette rule) must be stated, not assumed.
- Everything the decoder reads must fit the package's 32 KB of PRG windows; a level at most 256 x 256 tiles and
  2,048 pixels (the core's 11-bit camera); CHR ROM at most 64 KB in the copy; at most 8 levels.
- The paint of the largest level must fit in 2 seconds of the core's RISC-V time (estimate printed).
- Facts are data only: a value is a number, a short name from a fixed list, or text for the banner. No value is
  ever run, evaluated or used as a path.

## The facts file (`pwnes-facts/1`)

Numbers may be integers or strings like `"0x30"`. Examples: `tests/demo/pwide_demo.facts.json` (tilemap,
hardware camera), `tests/synth/pwtest_vscroll.facts.json` (run-length rows, rows-of-240 camera),
`tests/rooms/pwide_rooms.facts.json` (metatile rooms, room camera, two areas, CHR RAM).

| Key | Meaning |
|---|---|
| `schema` | `"pwnes-facts/1"` |
| `game` | `title`, `region`, `revision` (shown in the profile) |
| `rom` | `sha256`, `mapper`, `prg_bytes`, `chr_bytes`: what the facts were found on |
| `ram.area` | the byte that changes with the level or area; needed with more than one level |
| `ram.camera_x` | `{"lo", "hi", "shift"}`: a 16-bit pixel counter (shift if it counts sub-pixels). A rooms camera may give `lo` alone (the pixel inside the room) |
| `ram.camera_y` | `{"lo", "hi", "shift"}`, or `{"fine", "row", "row_height": 240}`, or `{"fixed": 0}` for a game that never scrolls up or down |
| `ram.player0..3`, `ram.scroll` | other bytes to capture (up to 3 in `scroll`) |
| `camera` | `{"mode": "hardware"}` (default) or `{"mode": "rooms", "room_x": SLOT, "room_px_w": 256, "room_y": …, "room_px_h": …}`: the camera is the room number times the room size plus the pixel inside the room. `SLOT` names a captured byte: `area`, `cam_x_lo` … `scroll0..2`, `player0..3` |
| `map.format` | `tilemap`, `rle-rows` or `metatile-rooms` |
| `map.levels` | up to 8 of `{"area", "prg_offset", "width_tiles", "height_tiles"}` (`area` a value of `ram.area`, or `"any"`; `data_bytes` for run-length levels) |
| `map.tilemap` | `order` (`rows` or `columns`), `line_bytes` |
| `map.rle` | `skip`: bytes before the first run. Runs are `{count, tile, palette}`, a row ends with 0 |
| `map.metatiles` | `defs_prg_offset`, `count`, `def_stride` (4 tiles then a palette, then spare bytes), `room_w`, `room_h`, `rooms_prg_offset`, `rooms`, `room_stride`, `empty` (`tile`, `palette` for room 255). A level is a grid of room numbers, one byte each, rows first; its size comes from the level's width and height |
| `map.palette` | tilemap only: `{"mode": "fixed", "palette"}`, `{"mode": "bands", "bands": [[end_row, palette], …]}` or `{"mode": "array", "offset"}` (one byte a tile, from the level's offset) |
| `map.chr` | `{"source": "rom", "base_bank_4k"}` or `{"source": "ram"}` (the wide view follows the game's CHR RAM writes) |
| `view.outside` | `rows` and `above` / `below` / `beside` `{"tile", "palette"}`: what fills the wide view past the level |
| `view.banner` | `{"row", "every", "palette", "cells"}`: a line in the fill (negative rows are above the level) that shows only when the package is working. Cells are tile numbers, `null` (leave the fill) or text |
| `view.vertical` | `"centre"` to keep the level centred vertically |
| `evidence` | `[{"fact", "how", "confidence"}]`, one for each critical fact at least |

## The three decoder layouts and two camera rules

| Layout | ROM data | Proven on |
|---|---|---|
| `tilemap` | one byte a tile, by rows or columns; palettes fixed, by row band or from a parallel array | PWIDE DEMO (NROM) |
| `rle-rows` | each row as `{count, tile, palette}` runs ending in 0 | the synthetic vertical scroller |
| `metatile-rooms` | 2 x 2 metatiles (tiles + palette), rooms of metatiles, each level a grid of rooms | PWIDE ROOMS (UxROM, CHR RAM, two areas in different banks) |

Camera: `hardware` (a 16-bit x and a y the core reads itself) or `rooms` (room number and pixel; the decoder
works out the camera). A fixed y uses the decoder's camera too.

## From the Windows port's export

The Windows port supervisor and its local model (Ollama) write what they learn as a `pwnes-import/1` export
(`docs/import-contract.schema.json`, example `docs/examples/import-example.json`). Turn it into a facts draft:

```
python3 -m tools.pwnes from-import export.json --rom game.nes -o game.facts.json
```

The draft holds only what the export states, with its evidence and confidence unchanged. Whatever `make` still
needs is listed (on stderr, and again by `preflight`). For the example export, the answer is:

```
3 thing(s) still needed before `pwnes make`:
  - evidence for map.format is missing: add an evidence entry saying how it was found (confidence verified or observed)
  - evidence for map.levels is missing: add an evidence entry saying how it was found (confidence verified or observed)
  - map.levels is missing: at least one level with prg_offset, width_tiles, height_tiles
```

The export's `prg_ranges` are copied as `map.prg_ranges_from_export`, a hint for whoever writes `map.levels`; they
are never turned into level offsets on their own. A fact the model only guessed stays a `guess` and is refused.

## Mega Man 2

`docs/examples/megaman2.facts.template.json` is a facts file with every unknown left explicit. On the author's PC:

```
py -m tools.pwnes preflight docs\examples\megaman2.facts.template.json --rom <your ROM folder>\<Mega Man 2>.nes
```

It lists what is still needed. Expect "needs a decoder of its own" unless its stage format turns out to be one of
the three layouts above: no Mega Man 2 package is claimed until that run says "ready to build" and the package is
checked against a recorded trace.
