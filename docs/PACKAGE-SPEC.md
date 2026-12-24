# PocketWIDE NES game packages (`.pwp`), format 1

A package teaches the 3.0 core the wide view of one game, from the SD card, with no change to the core. It holds
no ROM bytes: the core copies what it needs out of the ROM you loaded. Source of truth for the layout:
`src/fw/pwp.h`; the host tool `tools/pwnes` builds and checks packages the same way the core does.

## Where it lives and how it loads

- File: `/Saves/pocketwide_nes/common/<the ROM's subfolders>/<ROM file name without .nes>.pwp`, beside the
  saves (`pwnes stage` puts it there). Data slot 13, parameters 0x0C: file name taken from the cartridge (slot 0)
  with `.pwp`, looked up under /Saves in the ROM's own subfolders, not nonvolatile (the Pocket skips it at quit and
  never writes it back), not required. Size limit 64 KB. (Beta1 and beta2 shipped 0x0E and documented
  /Assets/pocketwide_nes/Interface2037.PocketWIDENES/: the Pocket never loaded a package from there.)
- The Pocket loads slot 0 (the ROM), the save and resume slots, then slot 13, then says all complete (0x008F).
  It writes the package into SDRAM at 0x1E00000. The built-in map program (`src/fw/pkg_boot.c`) waits for all
  complete, reads the package over DMA, checks it, and if all is well runs it. From the beta3 candidate the core
  holds the game (paused, black) from the end of its download until the package runs or is refused, so the
  game's first writes are seen; with no package, or no all complete within 5 s, the game goes at once. Beta2
  started the game at once and looked every half second.
- Packages apply only to games without a built-in profile (today: everything but Blaster Master and Metroid).
- No package, or a package that fails a check: the game runs as a plain NES game (if its mapper is in the build).

## Layout (little-endian)

| Offset | Size | Field | Rule |
|---|---|---|---|
| 0 | 4 | magic | `PWNP` (0x504E5750) |
| 4 | 2 | format | 1 |
| 6 | 2 | header_size | 64 |
| 8 | 4 | total_len | whole file, 128 .. 65536 |
| 12 | 4 | crc32 | CRC-32 (IEEE, as zlib) of bytes 64 .. total_len-1 |
| 16 | 4 | flags | 0 |
| 20 | 4 | fp | device fingerprint of the ROM (below) |
| 24 | 4 | prg_bytes | PRG ROM size |
| 28 | 4 | chr_bytes | CHR ROM size (0 for CHR RAM) |
| 32 | 2 | mapper | iNES / NES 2.0 mapper |
| 34 | 2 | submapper | |
| 36 | 4 | code_off | file offset of the program image, 8-aligned |
| 40 | 4 | code_len | multiple of 4 |
| 44 | 4 | code_load | where it goes in the PRG copy, 4-aligned; code_load + code_len <= 0xC000 |
| 48 | 4 | entry | offset in the PRG copy, inside the program, 4-aligned |
| 52 | 4 | cfg_off | config block (64 bytes), 8-aligned |
| 56 | 4 | dma_off | DMA table, 8-aligned |
| 60 | 4 | dma_count | 0 .. 256 entries of 12 bytes |

Config block (64 bytes): 12 × u16 capture addresses ($0000-$07FF; slots: area, camera x lo, x hi, y lo, y hi,
4 player bytes, 3 scroll bytes), u32 camera (x shift [2:0], y shift [6:4], y in rows of 240 lines [8], program
camera [9]), u32 CHR (base 4 KB bank [4:0], CHR RAM [8]), u32 HUD box (x [15:0], y [31:16], signed view pixels),
u32 flags (bit 0: no room grid), 24 reserved bytes (0).

DMA entry: u32 source (SDRAM byte address, 8-aligned: PRG at 0x000000, CHR ROM at 0x200000), u32 destination
(offset in the copy, 4-aligned; bit 31 set = CHR copy, 64 KB, else PRG copy, 48 KB), u32 length (multiple of 4).

Host identity tail (pwnes 3.0.1 and later): after the program image (8-aligned), 40 bytes: `PWID`, the bytes
1, 0, 0, 0, then the 32-byte SHA-256 of the ROM the package was built for (as `pwnes scan` computes it). It is
inside total_len and the CRC; the core doesn't read it (the beta 2 loader accepts packages with it, checked on the
frozen beta 2 bench). The host tools use it: `pwnes validate --rom` reports a package built for another ROM, and
`pwnes stage` refuses packages without it.

## Identity

- Host: SHA-256 (also SHA-1, CRC-32) of PRG + CHR with the header and any trainer removed. Unique; what
  `pwnes scan` and profiles use.
- Device: rotate-left-5 xor over every PRG byte in load order, plus PRG and CHR sizes. 32 bits, only to confirm
  on the Pocket that the package belongs to the loaded ROM. Two different ROMs with the same device identity are
  possible (about 1 in 86 for a 10,000-ROM library, by the birthday bound, and easy to make on purpose: equal
  changes 32 bytes apart cancel out). The core can't tell such ROMs apart, so the host decides who gets a package:
  `pwnes stage` matches a package to ROMs by the SHA-256 in its identity tail only. A ROM that merely shares the
  device identity gets nothing (stage prints a note naming both). Two packages for the same ROM, two ROMs that
  would get the same file name, or an existing different file at the destination (without `--replace`) stop the
  whole staging with nothing written; files are written to a temporary name, read back and then renamed, so a
  failed staging never leaves a half-written or overwritten package. A package copied to the card by hand skips
  these checks.
- Profiles: `identity.sha256` (one or a list) is required; `pwnes build` refuses a ROM whose SHA-256 isn't in it,
  and a mapper, PRG or CHR size in the profile that doesn't match the ROM.
- Header variants: the device fingerprint covers PRG only, so a re-headered or trainer-free copy of the same dump
  matches; a different revision or region doesn't (and must not).

## Checks the core makes (in this order)

magic, format and header size, total length (<= 64 KB, >= header + config), identity (fingerprint, PRG and CHR
sizes), every offset inside the file and aligned, program inside the PRG copy and entry inside the program, CRC,
every DMA entry inside the 32 MB SDRAM and inside its copy. Any failure: plain picture, and a verdict in
`pkg_status` (fw RAM) for a debugger: 1 bad magic, 2 bad version, 3 bad length, 4 bad CRC, 5 not this ROM,
6 bad range, 7 running, 8 stopped by the watchdog.

## The program

rv32i (no multiply), built with `sdk/build_pkg.sh`, linked to run from 0x1000_0000 + code_load. It starts with
package mode on: the capture, camera, CHR, HUD and room-grid settings from the config block are live. It must:

- write `IO_COMMIT` once every NES frame (0 for no wide view): 180 frames without it and the hardware watchdog
  switches package mode off and resets the map CPU; the game then runs with the plain picture until the next ROM;
- never return;
- keep its stack in its own part of the PRG copy (`sdk/crt0.S` does).

SDK note: before 3.0.1, `sdk/pkg.ld` could start `.bss` on an odd address after `.rodata`, and `crt0.S` cleared it
a word at a time, wiping up to 3 bytes at the end of the program (the end of a string, typically). Rebuild older
package programs with the current SDK.

It can read: the PRG copy (its windows and its own memory), the nametables, the registers in `src/fw/fw_hw.h`
(captures, frame and line counters, mirroring, docked, loads, fingerprint, header bytes, DMA); and write: the
PRG and CHR copies, the tile map (0x4000_0000), the view registers. It can't reach the NES itself: a broken
package can spoil the wide view, never the game.

## Swap & Resume for package games (from 3.0.0-beta2; identity and layout rules as of beta3)

Not part of the package: the core decides by the board. CHR-RAM boards on mappers 0, 1, 2, 4, 7, 94 and 180 with
8 KB of CHR RAM and at most 8 KB of cart RAM save a 21 KB state (Metroid's layout, tagged as another game);
CHR-ROM boards on the lite mappers save 37 KB. Both resume. Everything else keeps the full 1.3 MB state and doesn't
resume. The layout is chosen only when the header settles the memory the core runs (`rtl/ss_layout.sv`):

- iNES 1.0: the core runs these mappers with 8 KB of cart RAM and 8 KB of CHR RAM (MMC1 banks cart RAM only for
  NES 2.0 SOROM/SXROM sizes, CHR is masked to its size), which is what the short layout saves. A header whose byte 8
  claims more than 8 KB of PRG RAM gets the full state.
- NES 2.0: cart RAM as before (one RAM of up to 8 KB), CHR RAM of 8 KB or less, no CHR NVRAM. The lite layout
  also needs CHR ROM, no CHR NVRAM and a mapper number below 256.

The resume file is the state plus one 8-byte trailer word: "PW2", the PRG size in 16 KB banks, and the CRC-32 (as
zlib) of all the PRG (`rtl/rom_fp.sv`). A file left by another ROM is ignored, also one whose first 128 KB of PRG
are the same. Beta2 wrote "PWFP" and the rotate-left-5 xor of the first 128 KB; beta3 still takes such a file
once when the ROM's PRG is 128 KB or less (the old fingerprint covered all of it) and writes the new trailer at the
next snapshot. For a larger ROM a beta2 file is ignored: the game starts normally, once.

## What a package can't do in format 1 (needs a core change)

- Override a built-in game (Blaster Master, Metroid).
- Capture more than 12 RAM bytes per frame, or a camera that isn't one of the three modes (the program camera
  covers the rest, a frame late).
- Background CHR beyond 16 × 4 KB banks at once.
- A mapper not in the build (`pwnes coverage`).
