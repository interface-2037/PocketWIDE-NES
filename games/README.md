# Game packages

- `build_game.sh GAME ROM OUTDIR` builds `GAME.pwp` from `GAME/` and your ROM (read only). A package holds code,
  addresses and settings; no ROM bytes.
- `common/`: register helpers, build script, the small 6502.
- `check/`: a model of the NES and of the core's wide view (not the RTL), and the checkers used for these games.
  Two checks run in every frame: the NES picture inside the view against the NES's own picture, and map cells painted
  before the game drew them against what it then drew.
  A third (TRUTH=1) compares every 8 x 8 cell beside the NES picture, colours included, with how the NES drew that
  cell when it was on its own screen.
- They need the 3.0.0 core: packages in /Saves, and the game held until its package runs.
- The build fails when a program's RAM would reach a ROM window that the package loads above it (Super Mario Bros.: the status
  bar's letters at 0xB800), or when a window overlaps the program or the stack.
- A check has to look for "never wide" as well as for wrong pixels: `smbcheck` reports play without the wide view for over 75
  frames, `smbstart` runs the package's own level reader from every start.
- On the RTL: `tests/games/run_rtl.sh ROMDIR PKGDIR BENCHDIR OUT` plays flows from `tests/games/flows` on the model
  (`check/rtltrace.cpp` writes the NES's bus events) and the same events with the same package on tb6, the real
  wv_feed, map CPU and firmware in the Pocket's load order, and compares the view at every frame and the tile map at
  the end (`tests/games/check_rtl.py`). Its traces hold what the game wrote: keep them private, like the ROMs.
