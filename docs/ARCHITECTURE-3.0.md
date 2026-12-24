# PocketWIDE NES 3.0: universal core architecture (decision record)

Written Dec 22, 2026, before implementation. Baseline: 2.0.0, main abd9665 (tree 59436050). Cloud mode.

## What 2.0.0 is (measured, not assumed)

- Fit (fresh report from the build that produced the shipped core; its rbf bit-reverses to the shipped nes_wide.rev, SHA-256 06f64511...028): Quartus 21.1.1 Lite, 12,995 / 18,480 ALMs (70 %), 304 / 308 M10K (99 %), 2,420,608 block bits (77 %), 8 / 66 DSP, 224 / 224 pins, worst setup +2.685 ns (Slow 1100 mV 0C) and worst hold +0.127 ns (Fast 1100 mV 0C), across all four corners.
- M10K by module: wv_comp 205 (tile map 80, frame buffer 60, CHR copy 64), wv_feed 78 (program RAM 24, PRG copy 48, nametables 4, rest small), save-state load FIFO 16, the NES itself about 5. The wide view owns 283 of the 304.
- Game choice: nes_top computes a rotate-left-5 xor over the first 128 KB of PRG and compares two constants (Blaster Master 0x0900E316, Metroid 0xD3125CBF) plus mapper 1 and board flags. Two bits (wv_game) drive: RAM addresses captured at each $2005 write, the camera formula, the PRG copy plan (plain 48 KB or Metroid's windows), CHR capture (ROM banks 8-23 or CHR RAM writes), the HUD box, save-state layout and resume size.
- Mappers: the build defines WV_MMC1_ONLY, so cart.sv enables mapper 1 only. NROM, UxROM, CNROM and MMC3 games do not run at all in 2.0.0, wide view or not.
- Map program: picorv32 (rv32i) on the NES master clock, 24 KB program RAM initialised from .mif at build time. Changing it means a rebuild.

## Goal and the shortest credible path

Goal: add games by SD card file, with no core edit, relink or resynthesis.

What would have to be true to finish in a day: no new M10K (we have 4), no change to the 2.0.0 behaviour of Blaster Master and Metroid, and every game-specific piece expressed as data or code loaded at run time. The path that meets all three:

1. **Package file per game** (`.pwp`, ROM-free), loaded by the Pocket into SDRAM through a new data slot (id 13).
2. **One new hardware primitive: a DMA read port.** The map CPU asks for any 8 bytes of SDRAM (ROM PRG at 0x000000, CHR at 0x200000, package at 0x1E00000) through SDRAM channel 2, using the same request/answer handshake the resume buffer uses. Logic only, no block RAM.
3. **Package code runs from the PRG copy.** The 48 KB PRG copy is plain RAM on the CPU bus; for a package game the built-in supervisor fills it with the package's code and the ROM windows the package asks for, then jumps there. No new program RAM.
4. **Game-specific hardware becomes registers**, defaulting to the 2.0.0 values: 12 programmable capture addresses, a camera formula (two 16-bit values with shifts, or rows of 240 lines, or the program's own camera), the area byte for the "new area" counter, CHR capture mode and base bank, HUD box, room grid on/off.
5. **Built-in games stay built in.** Blaster Master and Metroid keep the 2.0.0 firmware and hardware paths, bit for bit. Packages apply only to games without a built-in profile (game id 0). A package override for built-ins is a later flag.
6. **Mapper coverage** comes from enabling more of the upstream mappers already in cart.sv (a whitelist instead of MMC1 only), within the logic budget.

Rejected for 3.0, with reasons:
- Map CPU reading PRG straight from SDRAM instead of a copy: frees 48 M10K but every table read would stall for 7-21 SDRAM clocks; Blaster Master's per-frame work already fills most of a frame. Risks 2.0.0 behaviour.
- Writable program RAM loaded from the bridge: needs a second copy of the built-in program (24 more M10K) to survive a swap back to a built-in game. We have 4.
- An interpreter (bytecode map language): slower than native rv32i on the same CPU and needs its own compiler; native code with a fixed register ABI gives the same isolation.
- Hard-wiring more games: every new game is a rebuild, the opposite of the goal.

## How the Pocket gets the package to the core

Analogue's data.json documentation (read Dec 22): parameter bit 2 "the filename is cloned from slot 0, with this slot's extension appended"; bit 1 core-specific folder; bit 3 read-only; `required: false` loads the file if present and skips it silently otherwise; at most 32 slots; the documentation gives no load order for slots.

Slot 13 "Game package": parameters 0x0C (filename from slot 0, looked up under /Saves, not nonvolatile), extension pwp, address 0x60000000, size_maximum 0x10000. So `Assets/pocketwide_nes/common/Homebrew/Rooms.nes` picks up `/Saves/pocketwide_nes/common/Homebrew/Rooms.pwp` with no extra step, and the slot is skipped at quit (nothing written back). Seen on the author's Pocket (OS 3.0 debug log, beta2 with slot 13 set to 0xC, Dec 22); the 0x0E that beta1 and beta2 shipped made the Pocket look under /Saves too, so packages in /Assets were never loaded.

Load order on the Pocket (same log): slot 0 (the ROM), 10, 12, 10, 13, then 0x008F (all complete), then 0x0011 (reset exit). The NES runs from the end of the slot 0 download, before the package arrives. From the beta3 candidate the core holds a game without a built-in wide view (paused and black) from the end of its download until its package is running or refused, at most 5 s, and the auto-resume waits for that too. The same bit 2 rule already carries the Resume slot (12) across Load Cartridge swaps on the author's Pocket (2.0.0, hardware-tested for a nonvolatile slot). For the package slot it is now seen on a device too (0xC, above). Fallback documented in the guide: an instance JSON (slot-0 instance bit) naming the ROM and the package.

Load order (corrected Dec 23 from the author's Pocket logs; the earlier claim that order never matters was wrong): the Pocket sends the ROM, then the save and resume slots, then the package, then all complete (008F). On beta2 the game ran before its package, so a game that writes its area or CHR RAM only at boot (PWIDE ROOMS) never went wide. From the beta3 candidate the core holds a game without a built-in view until 008F and until its package runs or is refused (at most 5 s), and the map program copies the game's CHR RAM and captured bytes from SDRAM before letting it go, again if a state load overlapped the copy. A package read never shares the SDRAM channel with a running state load (resume_port). Stale packages: identity alone does not catch one, because the very same ROM loaded again without a package has the same identity (seen on the Pocket with beta2). The candidate's loader takes only a package the Pocket wrote in this load (pk_session).

## Identity

- Host (CLI): SHA-256 and CRC32 of PRG+CHR with the 16-byte header and any 512-byte trainer removed; the header is parsed (iNES / NES 2.0) for mapper, submapper, sizes, battery, mirroring, region. This is the unique identity.
- Device: the same rotate-left-5 xor nes_top already computes, but over all of PRG (not just the first 128 KB), plus PRG size, CHR size and mapper. Weak (32 bits), so it only confirms that the package belongs to the loaded ROM; the host check is the real one. From 3.0.1 each package also carries the SHA-256 of its ROM (an identity tail the core ignores), and `pwnes stage` matches packages to ROMs by that alone.

## Package (`.pwp`, version 1)

Little-endian. 64-byte header: magic `PWNP`, format 1, header size, total length, CRC32 of everything after the header, flags, device identity (fingerprint, PRG bytes, CHR bytes, mapper), code offset/length/load address/entry, config offset, DMA table offset/count. Then config (capture addresses, camera mode, CHR mode/base, HUD box, room grid, area byte, wide flags), the DMA table (source SDRAM byte address, destination in the PRG or CHR copy, length) and rv32i code linked to run from the PRG copy (0x1000_0000 + load address). No ROM bytes: tables come out of the ROM at run time through the DMA table. Full spec: PACKAGE-SPEC.md.

Safety: the supervisor checks magic, version, sizes, CRC and identity, and every DMA and code range against the copy sizes, before turning package mode on. In package mode the CPU can still only reach its own regions (copies, tile map, IO); NES timing never depends on it. A hardware watchdog: if the package program stops committing frames for 180 NES frames, the core drops package mode, resets the map CPU and shows the plain picture until the next ROM load.

## Capabilities per game (milestones)

0 identified, 1 standard gameplay, 2 save states, 3 Swap & Resume and auto-resume, 4 working wide view, 5 validated wide view. For package games in 3.0: 1 and 2 come from the mapper and the existing generic save-state layouts; 4 from the package; 3 (auto-resume) still needs the core to size a resume file for game 0: designed, not implemented in 3.0 (needs a resume size from the package before the Pocket asks for it).
