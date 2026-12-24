# PWIDE DEMO: an executable NES test for game packages

An original NES program (no game data, art drawn in `build_demo.py`) and an external package for it
(`pkg_demo.c`, built with the SDK). It exists to show the package path end to end on the real core, with a game
that moves its own camera.

## The ROM

`pwide_demo.nes`: NROM-256 (mapper 0), 32 KB PRG, 8 KB CHR ROM, vertical mirroring, iNES header. A world four
screens wide (128 x 30 tiles): sky, clouds, "SCREEN 1-4" labels, the big letters P W I D E, towers, hills,
grass, ground with column numbers every 16 tiles and "PWIDE DEMO", a flag at each end.

- Left / Right walk the player (2 pixels a frame, 4 with B held). Up / Down move him up and down.
- The camera keeps him centred, from 0 to 768 pixels. The game streams one 8-pixel column into the nametables
  in each NMI, and writes its own scroll ($2005, PPUCTRL bit 0). Its camera sits in RAM $30/$31.
- Left alone for 3 seconds, he walks back and forth on his own, so the scrolling shows with no input.

## The package

`pwide_demo.pwp` (992 bytes, format 1, with the 3.0.1 SHA-256 tail):

- DMA: the world map from PRG $C000 into the PRG copy, the CHR into the CHR copy.
- The program paints the whole world into the wide-view tile map, sky above it and ground below it, and a banner
  in the 60 lines above the NES picture: "★ PACKAGE LOADED ★" across the full width, in white. Without the package
  there is no banner, no wide view and the NES picture alone.
- Each frame it centres the view on the game's camera (captured from RAM $30/$31), clamped to the world.

## What was run, and what it proves

| Kind | What | Result |
|---|---|---|
| Executable NES test (simulation) | The ROM on the core's own 6502 (T65, `rtl/upstream/t65`) in GHDL, 920 frames, scripted controller. A register-level PPU model counts the frame, raises NMI and takes the writes. | The program runs: it boots, fills the nametables, scrolls 0-768 px and back under its own control. Its camera equals the scroll it writes to the PPU on all 918 frames compared. |
| Wide-view simulation | That trace replayed through the frozen beta 2 wide-view bench (`tests/bench/tb5.cpp` on d5011b5's `wv_feed.sv` and firmware), docked and handheld, with and without the package. | With it: package mode from frame 4, view shown from frame 8, following the game's camera on 914 of 914 shown frames; the 128 x 30 world, the banner and sky/ground exactly right in the tile map. Without it: the NES picture alone on all 921 frames. |
| Pictures | `render_demo.py`: the NES picture from the traced PPU writes, and the wide view from the bench's tile map and view registers. | Labelled "rendered from simulation". Not a capture of the Pocket's video. |
| Physical Pocket | The SD card test zip. | Not run yet. |

What the simulations don't cover: the real PPU's rendering and timing, the Pocket's video path, and the bitstream
itself. The controller script is input to the game, the way buttons are; nothing writes the camera or the game's
memory from outside.

## Run it

```
BENCH=/path/to/beta2/tb5/bench tests/demo/make_demo.sh OUT [FRAMES]
```

Needs Python 3 with Pillow, GHDL (mcode), the riscv64-unknown-elf toolchain, and a built tb5 (tests/bench) for the
wide-view part. 920 frames take about 12 minutes in GHDL.
