# PocketWIDE NES

A wide-view NES core for the Analogue Pocket. It shows **Blaster Master** and **Metroid** (USA) with the map of the surrounding area filling the screen: **16:9 when docked** (640x360) and **10:9 on the Pocket screen** (400x360), instead of the NES's 4:3 picture.

From 2.0.0 one core plays both games and picks the wide view for each by itself when the ROM loads. Other games are not supported in this build.

### Swap & Resume

Blaster Master and Metroid now resume on their own. Quit the core, switch cartridges, or turn the Pocket off, and next time you open that game it carries on from the moment you left, just like waking from sleep. Each game keeps its own spot in a small `.resume` file in the Saves folder. To start a game from the beginning, choose **Start fresh** in the core's settings; to turn the feature off, untick **Auto-resume**.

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

No game data is included in this repository or in its releases. You need your own legally obtained ROMs: Blaster Master and Metroid, the original NTSC US releases. The core recognises each by a checksum of its program data when it loads, so a ROM with an untidy header works too; the map program reads the game's own map tables from the loaded ROM while it runs.

## Installing

1. Download the latest zip from [Releases](https://github.com/interface-2037/PocketWIDE-NES/releases) and copy its `Cores` and `Platforms` folders to the root of the Pocket's SD card (merge, don't replace, on macOS).
2. Put your Blaster Master and Metroid ROMs in `/Assets/pocketwide_nes/common` (make the folder if it isn't there).
3. Docked: set the display size to **Integer**. It fills a 1080p TV exactly; Integer Plus crops the picture and Stretch has no effect.

Save states made with the earlier test builds (the `agg23.NESWide` folder) won't load in this core.

### Save states carry over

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
- Video timing, PLL and constraints updated for the larger frame.

## Building

1. Map program (only when `src/fw` changes): with `riscv64-unknown-elf-gcc` installed, run `src/fw/build.sh`. It builds `wv_fw.hex`, `wv_fw_lo.mif` and `wv_fw_hi.mif` in `src/fw`; copy all three into `target/pocket/`. The program must stay under 5888 words (the script checks).
2. Core: compile `projects/nes_pocket.qpf` with Quartus Prime Lite 21.1, for example `docker run --rm -v "$PWD":/build raetro/quartus:21.1 quartus_sh --flow compile projects/nes_pocket.qpf`. Check that every timing corner is positive.
3. Package: bit-reverse each byte of `projects/output_files/nes_pocket.rbf` (the openFPGA reverse step), add four `0xFF` bytes at the end, save it as `Cores/Interface2037.PocketWIDENES/nes_wide.rev`, and put it beside the files in `pkg/pocket/Cores/Interface2037.PocketWIDENES`.

## License

GPL-3.0, the same as openFPGA-NES and the MiSTer NES core. See [LICENSE](LICENSE). PicoRV32 keeps its own ISC license notice in `target/pocket/picorv32.v`.

## Support

If this project is useful to you, you can support Interface 2037 on Buy Me a Coffee:
https://buymeacoffee.com/interface2037

Supporter donations help cover hardware, tools, and time for new releases and updates. Thank you!
