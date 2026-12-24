# PWIDE ROOMS: the second original test game, packaged from facts alone

An original NES program (`rooms.s`, art and rooms drawn in `build_rooms.py`, no game data) made to prove that a game
unlike PWIDE DEMO can get a wide view from a facts file and the shared decoder, with no game-specific code.

## The ROM

`pwide_rooms.nes`: UxROM (mapper 2), 64 KB PRG in four 16 KB banks, 8 KB CHR RAM, vertical mirroring, iNES header.

| PRG | CPU (bank) | What |
|---|---|---|
| 0x0000 | $8000 (bank 0) | the art, 8 KB, copied into CHR RAM at power-on |
| 0x4000 | $8000 (bank 1) | metatile definitions, 8 bytes each: 4 tiles, a palette, 3 spare |
| 0x4400 | $8400 (bank 1) | rooms, 240 bytes each: 15 rows of 16 metatiles (one screen) |
| 0x7000 | $B000 (bank 1) | area 0 (MEADOW): room count, then its rooms left to right |
| 0x8000 | $8000 (bank 2) | area 1 (CAVERN): the same |
| 0xC000 | $C000 (bank 3, fixed) | the program |

RAM: area $0310, camera room $0311, camera pixel inside the room $0312; player x $50/$51, y $52.

The game streams one 8-pixel column a frame from metatiles (tiles and attribute bits), keeps its own copy of the
attribute tables, switches banks without bus conflicts, and changes area through a door at each area's right end
(rendering off, room list read from the other bank, palette and both screens redrawn). The camera is a room number
and a pixel in that room; the room number picks the nametable. Left alone for 3 seconds the walker paces the area.

## The package

`pwide_rooms.facts.json` (written by hand from the table above) through `pwnes make`: the shared decoder's
metatile-rooms layout, the rooms camera rule (`camera.mode rooms`, the room byte captured as `scroll0`, 256 pixels a
room), a fixed vertical camera, CHR RAM followed from the game's own writes, two levels chosen by the area byte, and
a PACKAGE LOADED banner that only the package draws.

## What was run (Dec 22, 2026, on v3-universal 7252e3b, simulation only)

| What | Result |
|---|---|
| The ROM on the core's 6502 (T65 in GHDL, UxROM banking with a bus-conflict check), 1,110 frames, scripted controller through MEADOW, the door, CAVERN and back and forth on its own | 5 bank switches, no conflict; 8,192 bytes of art into CHR RAM; the game's room camera equals the scroll it gives the PPU on all 1,080 rendered frames |
| The screen the game itself drew (nametables and attribute tables from the trace) against the ROM build's own map, every rendered frame | 0 tiles and 0 palettes wrong; all 192 columns of MEADOW (every room seam) and 95 of 128 of CAVERN passed under the screen |
| The trace replayed through the frozen beta2 wide-view bench (tb5 on d5011b5), docked and handheld | wide view from frame 29, hidden only while the game changes area; the view follows the room camera on all 1,077 shown frames; tile map exact for MEADOW (5,760 cells, run cut before the door) and CAVERN (3,840 cells); banner and fill exact |
| The same without the package | the NES picture alone on all frames |

The bench replays the trace event by event. In frames with thousands of writes (power-on, an area load, some later
frames) the replay runs over a frame, so the bench ends with 17 more frames than the trace and the view shows the
same camera twice 17 times. `check_rooms.py` accepts a repeat only if their number equals the bench's extra frames,
which it does. What isn't covered: the real PPU, the Pocket's video, the bitstream itself, and frame-exact latency
on hardware.

## Run it

```
BENCH=/path/to/beta2/tb5/bench tests/rooms/make_rooms.sh OUT [FACTS] [VARIANT]
```

Needs Python 3, GHDL and a tb5 bench built from d5011b5 (`tests/run_suite.py --extended` builds one). A run takes
about 30 minutes, nearly all of it GHDL. `variants/` holds the held-out level sets for the same engine; their runs and what went wrong in the first three
(each time the test, never the package) are in `tests/heldout/HISTORY.md`.
