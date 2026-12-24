# Simulation benches (no ROM data in this folder)

| Bench | What it checks | Build and run |
|---|---|---|
| `tb4.cpp` | wv_feed + map CPU + wv_comp against a recorded RAM trace of a game (2.0.0 bench); prints per-frame state and the tile map | `TB=tb4 ./mk.sh DIR SRCDIR`, then from DIR: `./obj_dir/tb4 ROM GAME TRACE out.txt out.tm` |
| `tb5.cpp` | tb4 plus an SDRAM model holding the ROM and a package: the 3.0 package path (env `PKG`, `PKG_AT`, `DM_LAT`, `LOGPKG`) | `TB=tb5 ./mk.sh DIR SRCDIR`; `tests/synth/run_suite.sh DIR SYNTHDIR` runs the 9 package cases |
| `tb.sv`, `models.sv`, `engine_model.sv`, `sdram_model.sv`, `runall.sh` | auto-resume, Swap & Resume, sleep/wake (10 scenarios per game) | `./mk_resume.sh`, then `cd work && ../runall.sh bm` |
| `tb_dm.sv` | resume_port with package writes, DMA reads and resume traffic mixed | `./mk_resume.sh`, then `work/obj_dm/sim_dm +verilator+seed+N` (0 failures expected) |

SRCDIR holds `wv_feed.sv picorv32.v wv_comp.sv wv_fw.hex` (from `target/pocket`). ROMs and traces are passed by path
at run time and never stored here. `tests/synth/make_synth.py` makes the synthetic test game, its trace and the
expected tile map; `tests/synth/check_run.py` scores a run against them.
