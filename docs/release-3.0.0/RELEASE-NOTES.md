# PocketWIDE NES 3.0.0: game packages

*Widen your view, not your pixels.*

## More games, no new core

PocketWIDE NES now gets the wide view for a game from a small file on the SD card, a **game package** (`.pwp`). Add a package and the game plays in 16:9 docked (640x360) and 10:9 on the Pocket screen (400x360), with no core update. A package holds the game's map rules and addresses, never game data: the core reads what it needs from your own ROM as it runs.

## Six games to start

- **Super Mario Bros.** Every level is wide, castle endings included. In the castle mazes, what lies ahead changes at a wrong turn to what the game will draw. The score line stays where it always is.
- **Mega Man 2.** Rows of rooms open up to both sides, doors and boss corridors included; rooms one screen wide show the rooms above and below, and changing rooms slides the view. The pause menu works over the wide view.
- **Contra.** Levels 1, 5, 6, 7 and 8 open up to both sides and stop at each level's ends. The waterfall climb shows more above and below. When you reach a boss, its screen slides into view once its graphics are in.
- **Castlevania.** All 19 stages open up to both sides and stop at the ends of each room. The view stays wide through doors, and the status bar stays where it always is.
- **Castlevania II: Simon's Quest.** Every town, mansion, wood and castle opens up to all sides, up to the map's edges. Text windows and the menu show as the game draws them.
- **Mega Man.** Rows of rooms open up to both sides; rooms one screen wide, as in the shafts, show more above and below. The view stays wide through ladders, falls, boss doors and the weapon menu.

Titles, menus, stage cards, demos and game over use the normal picture, as do Contra's two 3D bases, the bosses of Mega Man 2's Wily castle and Mega Man's Wily Machine.

## More games run

14 mappers are built in: NROM, MMC1, UxROM, CNROM, MMC3, AxROM, MMC2, MMC4, GxROM, 94, 118, 119, 180 and 206. 2.0.0 ran MMC1 games only. A game on one of these mappers without a package plays with the normal picture.

## Swap & Resume for every game

Quit, switch cartridges or turn the Pocket off, and each game carries on where you left it, now for package games and plain games too. A game whose cartridge header leaves its memory unclear keeps a full save state instead and doesn't resume. **Start fresh** and **Auto-resume** in the core's settings work as before.

## Blaster Master and Metroid

Unchanged from 2.0.0: the same wide view, Swap & Resume, sleep and wake. Your saves, save states and `.resume` files carry over.

## Installing

1. Copy all the folders from the zip to the root of the SD card, and merge them with the folders already there. Never replace a folder: Replace would remove your own saves in the `Saves` folder. On a Mac, hold Option while you drag, and choose Merge. If the Mac offers only Replace and Stop, choose Stop, open that folder in the zip and on the card, and copy what's inside it instead. For Saves, that's the `.pwp` files in `Saves/pocketwide_nes/common`.
2. Put your own ROMs in `/Assets/pocketwide_nes/common`.
3. If your ROMs have the usual names (the README lists them) and sit straight in that folder, you're done: the zip's `Saves` folder already holds each package under that name. Otherwise run the setup in `PocketWIDE-NES-setup` on the card: `setup.bat` on Windows, or `python3 setup.py` on macOS and Linux. It finds your games and gives each package your ROM's file name.
4. Docked: set the display size to **Integer**.

If you install cores with a tool that only copies the core, download the zip from the release page as well and copy its `Saves` and `PocketWIDE-NES-setup` folders to the card.

Each package works with one version of its game; the README lists them. With another version the game plays in the normal picture. Want to make a package for another game? See `docs/HOW-TO-ADD-A-GAME.md`.

## Good to know

- A game with a package starts after a short black screen while the core reads the package.
- Super Mario Bros.: beside the coin counter one or two pixel columns can take the neighbour's colour, and the ground row repeats below the level. After you load a save state or wake the Pocket, the wide view comes back within about a second. Blocks you broke and coins you took before a load show as they were once they leave the screen.
- Mega Man 2: the package is for the Mega Man Legacy Collection file. During an up or down room change the view shows the finished row while the game is still drawing it.
- Contra: when a boss's colours load, everything in view changes to them.
- Castlevania, Castlevania II and Mega Man: enemies appear at the edge of the normal picture, as the games make them there, and blocks or walls that change beside it show as they were last seen.
- Mega Man: the package is for the Mega Man Legacy Collection file.
- If you tried the 3.0 test builds: a `.resume` file that beta2 made for a game with more than 128 KB of program, such as Mega Man 2, is ignored once, so that game starts from the beginning the first time. Blaster Master and Metroid resume files are accepted as before.

No game data is included. Unofficial community core. Not affiliated with or endorsed by Analogue.

Built on agg23's openFPGA-NES and the MiSTer NES core. Full credits in the README.
