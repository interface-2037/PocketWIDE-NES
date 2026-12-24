# Mega Man 2 as the first real package: what 3.0 covers and what is still missing

*History: written on Dec 22, 2026, before the Mega Man 2 package existed. The package is now in `games/mm2`.*

PLAYBOOK.md names Mega Man 2 as the best third game (a port with a wide view is in progress on the author's PC).
Neither its ROM nor its porting facts are in the cloud workspace, so no package could be built here.

## What the 3.0 core already covers (no core change needed)

| Need | 3.0 | How |
|---|---|---|
| Board: MMC1, 256 KB PRG, 8 KB CHR RAM (per PLAYBOOK.md) | yes | mapper 1 is in the build; MMC1 at 256 KB PRG passes the mapper bench |
| Telling it apart from other games | yes | device fingerprint over all 256 KB of PRG; host SHA-256 |
| Background graphics from CHR RAM | yes | package CHR mode "follow CHR RAM" (CHRCFG bit 8): the copy tracks the game's CHR writes |
| Level data spread over several PRG banks | yes | the map program can start a DMA itself (registers DMA_SRC/DMA_GO) when the area byte changes, so only the current stage's tables need to sit in the 48 KB copy |
| Camera | yes | a 16-bit x in RAM fits the hardware camera; anything else uses the program camera |
| Swap & Resume and auto-resume | yes from beta2 | CHR-RAM MMC1 board with at most 8 KB of cart RAM: 21 KB short state, resume file with the ROM's fingerprint. Mega Man 2's PRG is 256 KB, so beta2's fingerprint (first 128 KB) doesn't cover all of it; beta3 (`v3-hw-next`) does. An iNES 1.0 header that claims more than 8 KB of PRG RAM (byte 8) falls back to the full state in beta3 |

## What is missing (has to come from the port on the author's PC)

1. The ROM's host identity: `python -m tools.pwnes scan <Mega Man 2 ROM>` on the author's PC (prints mapper, sizes,
   SHA-256 and device fingerprint; nothing leaves the PC).
2. Porting facts in the import format (`docs/import-contract.schema.json`): the area/stage byte, camera x
   (and how vertical screen transitions are stored), player position bytes, where the stage layout and
   metatile tables are in PRG (offset and length per stage), the background CHR handling, the HUD box.
   Each with how it was found.
3. A map program for its stage format (start from `tests/synth/pkg_vscroll.c`), built with
   `sdk/build_pkg.sh`, then `pwnes build / validate / stage`.
4. A recorded RAM trace for a simulation check (the same trace format as Blaster Master's and Metroid's), so
   the package can be scored with the bench before it goes on the card.

Then on the Pocket: load the ROM with its `.pwp` beside it, check the wide view in two or three stages, quit and
reopen to check Swap & Resume.
