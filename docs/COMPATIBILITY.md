# PocketWIDE NES 3.0: coverage, mapper roadmap, timing and device checklist

Every result here is one of four kinds, and says which:

- **Simulation**: RTL or firmware in Verilator or GHDL, fed by recorded or scripted bus events.
- **Executable NES test**: an NES program running on the core's own 6502 (T65) in GHDL, so the game itself
  produces every CPU and PPU write (the PPU is a register-level model, not the core's PPU).
- **Physical Pocket**: run on the author's Pocket. 3.0.0-beta3, the 3.0.0 core, passed on Dec 23, 2026 (Pocket OS 3.0):
  the wide view in Blaster Master, Metroid, PWIDE ROOMS, PWIDE DEMO and the packages for Super Mario Bros., Mega Man 2,
  Contra, Castlevania, Castlevania II and Mega Man; sleep and wake in each of those six package games and PWIDE ROOMS;
  save states in Super Mario Bros. and Mega Man; Swap & Resume in Blaster Master, Metroid and PWIDE ROOMS.
- **Estimate**: arithmetic or host-machine timings that stand in for something not measured on the Pocket.

## Mappers

| State | Count | Which |
|---|---|---|
| Upstream implementations in `rtl/upstream/cart.sv` | 145 | `pwnes coverage` lists them with module names |
| Enabled in the 3.0 build (`WV_MAPPER_SET`) | 14 | 0 NROM, 1 MMC1, 2 UxROM, 3 CNROM, 4 MMC3, 7 AxROM, 9 MMC2, 10 MMC4, 66 GxROM, 94, 118 TxSROM, 119 TQROM, 180, 206 |
| Compiled into a fitting bitstream | 14 | all of the above (candidate build, Quartus 21.1) |
| Validated with a game on hardware (physical Pocket) | 3 | MMC1 (Blaster Master, Metroid, Mega Man 2, Castlevania II), NROM (Super Mario Bros., PWIDE DEMO), UxROM (Contra, Castlevania, Mega Man, PWIDE ROOMS), all with packages or built in (3.0.0-beta3, Dec 23, 2026). The other 11 are untested on the Pocket. |
| Validated with a package (simulation) | 3 | NROM: the synthetic test game (recorded camera), the PWIDE DEMO (executable NES test: the game scrolls itself, `tests/demo`) and Super Mario Bros.; MMC1: Mega Man 2 and Castlevania II; UxROM: Contra, Castlevania and Mega Man. The games are checked on the NES model in `games/check`; Super Mario Bros., Mega Man 2 and Contra also on the RTL game check (`tests/games`) |
| Mapper logic checked in simulation against reference models | 14 | all 14: every PRG and CHR window and the mirroring after random register writes, 26 board sizes, 8 seeds, 434,729 checks per seed, 0 failures; plus MMC1 reset, MMC3 IRQ counter, MMC2/MMC4 latches, TxSROM nametables, TQROM CHR RAM (`tests/mappers/mk.sh`). Bus conflicts and the CPU itself are not modeled. |

2.0.0 built MMC1 only. 3.0, with 13 more mappers plus the package hardware, uses 1,234 more ALMs than 2.0.0 (14,229 against 12,995 in the 3.0.0-beta1 build). With 4,251 ALMs free, logic isn't the limit;
block RAM is (305 of 308 M10K used, against 304 in 2.0.0), so mappers that need their own RAM (MMC5's ExRAM, for one)
can't be added without freeing memory first.

**Game counts per mapper are not known yet.** No public cartridge database could be fetched here in a
machine-readable form, and the task rules forbid sending local data out. `pwnes coverage --nes20db <file>` reads
the NESdev NES 2.0 XML database offline (download it yourself) and prints coverage and the missing mappers ranked
by cartridges unlocked, with a cost column (low = its module is already in the build). Counting rule: one entry per
distinct PRG+CHR SHA-1, NES/Famicom console type only. The importer is tested on a small invented sample
(`tests/host/sample-nes20db.xml`).

Next mappers to evaluate, cheapest first (unranked by games until the database is imported): 28, 97, 185 (module
already built), 11 and the rest of the mapper66 module, then VRC2/4 (21-25), FME-7 (69), Bandai (16), Namco 163
(19), VRC6 (24/26). One image is still the plan; nothing so far forces prebuilt variants.

## The 60-second goal (select a ROM to playable): unverified

The target stays unverified until it is measured on a Pocket. What is known so far:

| Step | Result | Kind |
|---|---|---|
| Authoring a package for a game that already has a profile and program | 0.08 ms per game to build (10,000 in 0.76 s) | estimate (host machine, scale test) |
| Authoring a new game | not a 60-second job: needs porting facts and a map program (or one shared with its engine) | |
| Host prep: scan one ROM | 3.2-3.5 ms | estimate (host machine) |
| SD copy | 856 bytes per game; 10,000 packages staged in 4.1 s to local disk, each written to a temporary name, flushed, read back and renamed | estimate (host machine; a real card is slower, not measured) |
| Core launch and ROM load on the Pocket | not measured | physical Pocket: not done |
| Package accepted to wide view on screen | 7 frames to package mode, 9 to the first wide frame (0.15 s); 15 frames with very slow memory; the PWIDE DEMO: 4 and 8 frames | simulation |

Adding these up suggests a game with a package is playable a few seconds after the Pocket finishes loading it, but
that is an estimate: the Pocket's own core and slot loading time has not been measured.

## Identity at scale

10, 100, 1,000, 1,400, 5,000 and 10,000 synthetic ROMs (host machine, rerun for 3.0.1): no host or device
identity collisions, every corrupted and every revised package caught, restaging over a changed library reports
each mismatch and writes nothing. The 32-bit device identity has a calculated 1.2% chance of one collision
somewhere in a 10,000-ROM library, and collisions are easy to make on purpose. The core can't tell two such ROMs
apart; `pwnes stage` gives a package only to the ROM whose SHA-256 it was built for (from 3.0.1 every package
carries it) and names the other. The SHA-256 never collides. A package copied to the card by hand skips this.

## Device checklist (first hardware test of a 3.0 beta)

1. Blaster Master and Metroid: wide view, Swap & Resume, auto-resume, sleep and wake exactly as in 2.0.0, and a
   2.0.0 save state still loads.
2. A plain game with each new mapper family you own (NROM, UxROM, CNROM, MMC3, AxROM): boots and plays with the
   normal picture.
3. Data slot 13: with a package on the card, the Pocket offers no extra file picker and loads the `.pwp` named
   after the ROM (parameter bit 2). Note how long after the ROM it arrives.
4. Without a package: no error, plain picture.
5. A damaged package (one byte changed): plain picture, game plays.
6. Swap to another cartridge with Load cartridge: the old package is not used for the new game.
7. 64 KB package: loads.
8. (beta2) Swap & Resume for another game, one CHR-RAM game (e.g. Mega Man 2, UxROM or AxROM games) and one
   CHR-ROM game (e.g. an MMC3 game): play, Quit, reopen: it continues where you were. Swap to Blaster Master and
   back. Start fresh still starts fresh.
9. (beta2) Save and load a Pocket save state in a CHR-RAM game: it should take about a second (21 KB) where
   earlier builds froze for about 18 s (1.3 MB). An older full-size save state of that game still loads.
10. (beta2) Rename a ROM so it picks up another game's `.resume` file: that file is ignored, the game starts
   normally. (Known beta2 limit: two ROMs with the same first 128 KB of PRG take each other's file; fixed on
   `v3-hw-next` for beta3.)
11. The PWIDE DEMO (`PWIDE-DEMO-SD-test.zip`, made by `tests/demo/make_demo.sh`): with its package, the
   "★ PACKAGE LOADED ★" banner across the top and the four-screen world around the NES picture, following the
   player; without the package (rename or remove the `.pwp`), the normal NES picture only.

The decisive third-package test on hardware is the PWIDE DEMO (item 11): an original NES program that scrolls by
itself, so the camera comes from the game and not from a recording. The older synthetic game in `tests/synth`
(`pwtest_vscroll.nes`) has no code that moves: on a Pocket it shows a still picture, so it can't show the wide
view following a camera.

## Builds (Quartus 21.1.1 Lite; beta1 from commit 2a255e6, beta2 from d5011b5)

| | 2.0.0 | 3.0.0-beta1 | 3.0.0-beta2 |
|---|---|---|---|
| ALMs | 12,995 (70%) | 14,229 (77%) | 14,367 (78%) |
| M10K | 304 / 308 | 305 / 308 | 305 / 308 |
| DSP | 8 | 8 | 8 |
| Worst setup | +2.685 ns (slow 0C) | +1.136 ns (slow 85C) | +1.948 ns (slow 0C) |
| Worst hold | +0.127 ns (fast 0C) | +0.115 ns (fast 0C) | +0.063 ns (fast 0C) |
| Bitstream SHA-256 (rbf) | da51a3a8...e52b | 8a32b727...958d | 836a90b9...8e33 |

All four corners pass setup, hold, recovery and removal. The beta1 bitstream is the frozen core for the
third-package test: adding packages never changes it.
