# Adding a game to PocketWIDE NES 3.0 (no core rebuild)

What you make is one small `.pwp` file per game (about 1 KB). The core stays the same.

## What a game needs

1. **Its mapper in the build.** `python -m tools.pwnes info game.nes` shows the mapper; `python -m tools.pwnes coverage`
   lists the 14 enabled in 3.0 (NROM 0, MMC1 1, UxROM 2, CNROM 3, MMC3 4, AxROM 7, MMC2 9, MMC4 10, GxROM 66,
   94, 118, 119, 180, 206). Any other mapper needs a core build (see COMPATIBILITY.md).
2. **Porting facts**, written as a `pwnes-import/1` file (`docs/import-contract.schema.json`, example in
   `docs/examples/import-example.json`): where the camera position lives in RAM, the area/level byte, where the
   level data is in PRG, which CHR banks draw the background, the HUD. Each fact names how it was found.
3. **A map program**: a small C file built with `sdk/build_pkg.sh` that turns the game's level data into the
   tile map, once per frame. `tests/synth/pkg_vscroll.c` is a complete, short example for a run-length format;
   `tests/demo/pkg_demo.c` paints a column-major map and a banner, and follows a captured camera.
   Games that share an engine can share a program.

## Steps

```
python -m tools.pwnes scan <your ROM folder> --out inventory.json          # read-only; prints mapper, hashes, duplicates
python -m tools.pwnes draft game.nes --import facts.json --out game.profile.json   # lists every gap still open
sh sdk/build_pkg.sh map.bin 0x8000 0x4000 map.c                     # the program (needs riscv64-unknown-elf-gcc)
python -m tools.pwnes build game.profile.json --rom game.nes --program map.bin -o packages\game.pwp
python -m tools.pwnes validate packages\game.pwp --rom game.nes -v  # the same checks the core makes
python -m tools.pwnes stage --sd E:\ --packages packages --inventory inventory.json --dry-run
python -m tools.pwnes stage --sd E:\ --packages packages --inventory inventory.json
```

`stage` copies only `.pwp` files, never ROMs, to `/Saves/pocketwide_nes/common/`, in the same subfolders as the ROM
under `/Assets/pocketwide_nes/common/` and named after the ROM file, so the Pocket picks the right one when you load
that cartridge. It never opens, moves or replaces `.sav`, `.resume` or ROM files there. Scan the card's ROM folder
for the inventory when your ROMs are in subfolders, so `stage` knows each one's folder. A package goes only to the ROMs whose
SHA-256 it was built for (the profile's `identity.sha256`, carried in the package); a ROM that merely shares the
32-bit device identity gets nothing and is named in a note. Any conflict (two packages for one ROM, two ROMs with
the same file name, an existing different package without `--replace`) stops it with nothing written.

Then load the ROM on the Pocket as usual. A good package shows the wide view within a few frames. A package
that doesn't match, is damaged or stops answering leaves the plain picture; the game always plays.

## Capability levels (what "supported" means for one game)

| Level | Meaning | Evidence |
|---|---|---|
| 0 | Identified: mapper in the build, host identity known | `pwnes scan` |
| 1 | Plays as a plain NES game in the 3.0 core | game boots on the Pocket |
| 2 | Package loads and is accepted (identity, CRC, ranges) | `pwnes validate`, then the Pocket |
| 3 | Wide view correct in simulation against a trace | bench run with no wrong camera or tile cells (the trace from a recording, or from the game itself on the core's 6502 as in `tests/demo`) |
| 4 | Wide view correct on the Pocket, handheld and docked | hardware test |
| 5 | Swap & Resume and auto-resume | from 3.0.0-beta2 for short-state boards (see PACKAGE-SPEC.md); quit and reopen on the Pocket |

## What still forces a core rebuild

A new mapper; more than 12 captured RAM bytes or another camera mode in hardware; Swap & Resume for boards
with a full-size state; changing Blaster Master or Metroid's built-in profiles; a package format 2.
