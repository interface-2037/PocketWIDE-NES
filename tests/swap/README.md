# Same-ROM swap and stale packages (Phase 2, item 1)

`run_swap.sh` runs one wide-view device (wv_feed + map-program firmware) and one SDRAM through 11 cartridge loads
without clearing anything between them, the way the Pocket keeps its SDRAM between games. Built from beta2's
sources (d5011b5) it shows what the shipped core does; built from branch `v3-pkg-session` (with `-DCAND`) it
shows the candidate fix.

What a load is in the bench: the ROM's PRG and CHR written to SDRAM, the loader's download pulse (which restarts the
map program), and, when the step says so, the package bytes written at 0x1E00000 (all, the first N, or late).
`fw_pkg_status` is the map program's verdict (1 bad magic, 3 bad length, 4 bad CRC, 5 not this ROM, 7 running,
0 none / no package this load).

What it bypasses: the Pocket's file selection and SD timing, the bridge, the slot-13 data_loader and the
resume_port write queue (the bench writes SDRAM directly; the queue is tested on its own in tb_dm, and the
candidate's load tracking in tests/hw/pksess), the NES itself (a recorded trace stands in for the game).
