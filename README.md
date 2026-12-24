# PocketWIDE NES

A wide-view NES core for the Analogue Pocket. It shows the map of the surrounding area around the NES picture, filling the screen: **16:9 when docked** (640x360) and **10:9 on the Pocket screen** (400x360), instead of the NES's 4:3 picture.

**Blaster Master** and **Metroid** (USA) have their wide view built in. From 3.0.0 other games get theirs from a small **game package** (`.pwp`) on the SD card, with no new core: **Super Mario Bros.**, **Mega Man 2**, **Contra**, **Castlevania**, **Castlevania II: Simon's Quest** and **Mega Man** come with the core. A package holds the game's map rules and addresses, never game data. Any other game made for one of the 14 supported mappers plays with the normal picture.

### Swap & Resume

Your games resume on their own. Quit the core, switch cartridges, or turn the Pocket off, and next time you open that game it carries on from the moment you left, just like waking from sleep. Each game keeps its own spot in a small `.resume` file in the Saves folder. To start a game from the beginning, choose **Start fresh** in the core's settings; to turn the feature off, untick **Auto-resume**.

## Watch it

[![PocketWIDE NES: Blaster Master in 16:9 on the Analogue Pocket](https://img.youtube.com/vi/pZ60rhsWTKY/hqdefault.jpg)](https://youtu.be/pZ60rhsWTKY)

*Widen your view, not your pixels.*

[Watch the PocketWIDE NES video on YouTube](https://youtu.be/pZ60rhsWTKY).

[![Metroid on Analogue Pocket: handheld and docked in PocketWIDE NES 2.0.0](https://img.youtube.com/vi/X-Ns6cZXaHo/hqdefault.jpg)](https://youtu.be/X-Ns6cZXaHo)

[Watch Metroid in PocketWIDE NES 2.0.0 on YouTube](https://youtu.be/X-Ns6cZXaHo).

**Docked mode, 16:9 (640x360)** next to the original NES picture:

![Original NES 256x240 next to PocketWIDE NES in docked mode, 640x360](docs/media/compare-docked-640x360.png)

**Handheld mode, 10:9 (400x360)** on the Pocket's own screen, next to the original NES picture:

![Original NES 256x240 next to PocketWIDE NES in handheld mode, 400x360](docs/media/compare-handheld-400x360.png)

## Credits

PocketWIDE NES is by Interface 2037. It is built on the work of:

- [agg23](https://github.com/agg23), whose [openFPGA-NES](https://github.com/agg23/openFPGA-NES) port to the Analogue Pocket this core is based on (from commit `be5f130`). agg23's original README is kept in [docs/UPSTREAM_README.md](docs/UPSTREAM_README.md).
- The [MiSTer NES core](https://github.com/MiSTer-devel/NES_MiSTer), originally developed by [Ludvig Strigeus](https://github.com/strigeus/fpganes) and heavily developed by [@sorgelig](https://github.com/sorgelig), [@greyrogue](https://github.com/greyrogue), [@Kitrinx](https://github.com/Kitrinx), [@paulb-nl](https://github.com/paulb-nl) and many more.
- Platform art by Interface 2037, made with the Inter typeface (SIL Open Font License); `src/platform_art.py` rebuilds it.
- Author icon by Interface 2037 (from 1.0.1). Earlier builds used the core icon by [spiritualized1997](https://github.com/spiritualized1997) from openFPGA-NES.
- [PicoRV32](https://github.com/YosysHQ/picorv32) by Claire Xenia Wolf (ISC license), the small CPU that runs the map program.

Please report problems with the wide view here, not to agg23 or the MiSTer team.

## Bring your own ROM

No game data is included in this repository or in its releases. You need your own legally obtained ROMs. The core recognises Blaster Master and Metroid (the original NTSC US releases) by a checksum of their program data when they load, so a ROM with an untidy header works too. A package works only with the exact ROM it was made for; with any other version the game plays with the normal picture. SHA-256 of the ROM without its 16-byte header:

| Game | Package made for | SHA-256 (no header) |
|---|---|---|
| Super Mario Bros. | World | `fcb6a0ef3a20c19b356005fbb21dc8009563b1cb5a9aaebc8e9386b4a8c5912e` |
| Mega Man 2 | the Mega Man Legacy Collection file | `42e2931d385266408496f9b50be980d63ea6daa17f9aa70ffc3e0e8b87624063` |
| Contra | USA | `d41e28b1a33b3b6768e7c39c9fdfb1fda4b49940542d14085911fabd399e1ca9` |
| Castlevania | USA | `6d02738f2e95ec72506db759c2b9effbe84fcde3b9553b87e2d49bf555a83505` |
| Castlevania II: Simon's Quest | USA | `f014d4746b2c16f27f87330827091d28720199b5d9d9f5f41cb1fd9f6d97e3f6` |
| Mega Man | the Mega Man Legacy Collection file | `c02071d4cce7ff097b6d2477dc8e084a4c56f312f15636a0b9410cdeb7235748` |

`python -m tools.pwnes info game.nes` prints a ROM's SHA-256 and mapper.

## Installing

1. Download the latest zip from [Releases](https://github.com/interface-2037/PocketWIDE-NES/releases) and copy all its folders to the root of the Pocket's SD card, and merge them with the folders already there. Never replace a folder: Replace would remove your own saves in the `Saves` folder. On a Mac, hold Option while you drag, and choose Merge. If the Mac offers only Replace and Stop, choose Stop, open that folder in the zip and on the card, and copy what's inside it instead. For Saves, that's the `.pwp` files in `Saves/pocketwide_nes/common`.
2. Put your ROMs in `/Assets/pocketwide_nes/common` (make the folder if it isn't there). Subfolders are fine.
3. The core uses a package only when it has the same file name as your ROM, with `.pwp` in place of `.nes`, in the same subfolder of `/Saves/pocketwide_nes/common`. The zip's `Saves` folder already holds each package under its game's usual name (`pkg/setup/games.txt`), so ROMs with those names, straight in `common`, are ready. For any other names or subfolders, run the setup in `PocketWIDE-NES-setup` on the card: `setup.bat` on Windows, or `python3 setup.py` on macOS and Linux. It finds your games by their checksum and gives each package your ROM's file name. Blaster Master and Metroid need no package.
4. Docked: set the display size to **Integer**. It fills a 1080p TV exactly; Integer Plus crops the picture and Stretch has no effect.

If you install cores with a tool that copies only the core, download the zip from Releases as well and copy its `Saves` and `PocketWIDE-NES-setup` folders to the card.

When a game starts, the screen stays black for a moment while the core reads its package; then the game starts with the wide view from its first frame. A missing, wrong or damaged package never stops a game: it plays with the normal picture.

With a copy of this repository, `python -m tools.pwnes stage` does step 3 as well, for any package (see [docs/HOW-TO-ADD-A-GAME.md](docs/HOW-TO-ADD-A-GAME.md)). Neither it nor the setup touches ROMs, saves or `.resume` files.

Save states made with the earlier test builds (the `agg23.NESWide` folder) won't load in this core.

### Save states carry over

Upgrading from 2.0.0 needs nothing: saves, save states and `.resume` files for Blaster Master and Metroid carry on as they are.

From 2.0.0 every save state starts with a version tag that says which game and which memory layout it holds, and the core reads that tag when it loads. States from 1.0.0, 1.0.1 and the 2.0.0 test builds have no tag; the core recognises their layout by their size and loads them as they are, with nothing to do on your part. A state it can't use (one from another game, or from a newer version of the core) is refused: the Pocket shows an error and the game carries on. Later versions keep reading every earlier format.

From 1.0.1 the core has a platform of its own, **PocketWIDE NES** (`pocketwide_nes`), with its own menu art, so it no longer shares the NES platform's art with other NES cores. If you used 1.0.0, move your ROM from `/Assets/nes/common` to `/Assets/pocketwide_nes/common`; saves and save states made under the NES platform stay there and don't show in this core.

![PocketWIDE NES platform art](docs/media/platform-art-preview.png)

## What changed from openFPGA-NES

- `target/pocket/wv_feed.sv`: takes snapshots of the game's camera, player position and scroll, and copies of the nametables, for the wide view.
- `target/pocket/wv_comp.sv`: draws the wide map view at the beam and scales it to the 16:9 or 10:9 frame.
- `target/pocket/picorv32.v`: a small RISC-V CPU that runs the map program (`wv_fw.hex` for simulation, `wv_fw_lo.mif` and `wv_fw_hi.mif` for Quartus).
- `src/fw/`: the map program's source: `fw_core.c` for Blaster Master, `mt_core.c` for Metroid (area map, camera and room rules), `fw_main.c` the main loop.
- `rtl/upstream/savestates.vhd`, `rtl/nes_top.sv`, `target/pocket/core_top.v`, `target/pocket/save_state_controller.sv`: smaller save states (Blaster Master 4,872 bytes, Metroid 21,256 bytes) with a version tag, older states loaded by their layout, and the wide view's own state, so sleep, wake and save states keep the view.
- `rtl/resume_port.sv`, `target/pocket/core_top.v`, `target/pocket/save_state_controller.sv`: auto-resume. A snapshot goes into a hidden `.resume` data slot (kept in SDRAM) when the Pocket menu opens and before every Pocket save, and loads by itself when Blaster Master or Metroid starts; the menu has Auto-resume and Start fresh.
- Game packages (3.0.0): data slot 13 loads `<ROM name>.pwp` from the Saves folder into SDRAM; the map program (`src/fw/pkg_boot.c`) checks it and runs its code; `target/pocket/wv_feed.sv` gives that code a read port into SDRAM, 12 settable RAM captures, a settable camera formula and CHR capture, and holds the game, paused and black, from the end of its download until its package runs (5 s at most). Format: [docs/PACKAGE-SPEC.md](docs/PACKAGE-SPEC.md).
- Mappers (3.0.0): 14 of the upstream mappers are built in (NROM, MMC1, UxROM, CNROM, MMC3, AxROM, MMC2, MMC4, GxROM, 94, 118, 119, 180, 206); 2.0.0 built MMC1 only. List and roadmap: [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).
- Swap & Resume for other games (3.0.0): a game's `.resume` file names the ROM by a CRC-32 of its whole program and its size; a game whose header leaves its memory unclear keeps the full state and doesn't resume.
- `games/`: the packages for Super Mario Bros., Mega Man 2, Contra, Castlevania, Castlevania II and Mega Man, with their notes and checkers; `pkg/setup`: the setup that names them after your ROMs. `tools/pwnes`: builds, checks and places packages. [docs/HOW-TO-ADD-A-GAME.md](docs/HOW-TO-ADD-A-GAME.md) shows how to make one.
- Video timing, PLL and constraints updated for the larger frame.

## Building

1. Map program (only when `src/fw` changes): with `riscv64-unknown-elf-gcc` installed, run `src/fw/build.sh`. It builds `wv_fw.hex`, `wv_fw_lo.mif` and `wv_fw_hi.mif` in `src/fw`; copy all three into `target/pocket/`. The program must stay under 5888 words (the script checks).
2. Core: compile `projects/nes_pocket.qpf` with Quartus Prime Lite 21.1, for example `docker run --rm -v "$PWD":/build raetro/quartus:21.1 quartus_sh --flow compile projects/nes_pocket.qpf`. Check that every timing corner is positive.
3. Package the core: bit-reverse each byte of `projects/output_files/nes_pocket.rbf` (the openFPGA reverse step), add four `0xFF` bytes at the end, save it as `Cores/Interface2037.PocketWIDENES/nes_wide.rev`, and put it beside the files in `pkg/pocket/Cores/Interface2037.PocketWIDENES`. `scripts/build-3.0.sh VERSION` does steps 2 and 3 in the Docker image.
4. Game packages: `sh games/build_game.sh GAME ROM OUTDIR` builds `GAME.pwp` from `games/GAME/` and your ROM, read only (needs `riscv64-unknown-elf-gcc`). `tools/package_release.py CORE_ZIP PKGDIR OUTDIR` makes the release zip: the core zip's bitstream, the settings in `pkg/pocket`, the packages and the setup.

## License

GPL-3.0, the same as openFPGA-NES and the MiSTer NES core. See [LICENSE](LICENSE). PicoRV32 keeps its own ISC license notice in `target/pocket/picorv32.v`.

## Support

If this project is useful to you, you can support Interface 2037 on Buy Me a Coffee:
https://buymeacoffee.com/interface2037

Supporter donations help cover hardware, tools, and time for new releases and updates. Thank you!
