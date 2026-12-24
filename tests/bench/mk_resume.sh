#!/bin/sh
# builds the auto-resume / DMA benches from the repo's own RTL into ./work (Verilator 5)
set -e
B=$(cd "$(dirname "$0")" && pwd); R=$(cd "$B/../.." && pwd); mkdir -p "$B/work"; cd "$B/work"
RTL="$R/target/pocket/save_state_controller.sv $R/rtl/resume_port.sv $R/target/pocket/data_loader.sv $R/target/pocket/data_unloader.sv"
# bm, mt: Blaster Master and Metroid; g1: another game on a CHR-ROM board (lite layout, 4,705 words); g3/g3b:
# another game on a CHR-RAM board (layout 3), 256 KB of PRG, two ROMs with the same first 128 KB (beta 2's
# fingerprint P) and different PRG after it (3.0.1 CRC-32 F); g3s: a 128 KB one (a beta 2 file may resume)
for g in bm mt g3 g3b g3s g1; do
  F=305419896; K=16; P=195948557; O=0
  case $g in bm) G=1; L=2; N=609;; mt) G=2; L=3; N=2657;; g3) G=0; L=3; N=2657;; g3b) G=0; L=3; N=2657; F=287454020;;
    g3s) G=0; L=3; N=2657; F=1450744508; K=8; P=2596069104; O=1;; g1) G=0; L=1; N=4705;; esac
  verilator --binary --timing -j 8 -Wno-fatal -Wno-lint -Wno-style -Wno-WIDTH --top-module tb -Mdir obj_$g -GGAME=$G -GLAY=$L -GN=$N -GFP=$F -GBANKS=$K -GFP128=$P -GLEGOK=$O -o sim_$g \
    $B/models.sv $B/sdram_model.sv $B/engine_model.sv $B/tb.sv $RTL > build_$g.log 2>&1 || { tail -30 build_$g.log; exit 1; }
done
verilator --binary --timing -j 8 -Wno-fatal -Wno-lint -Wno-style -Wno-WIDTH --top-module tb_dm -Mdir obj_dm -o sim_dm \
  $B/sdram_model.sv $B/tb_dm.sv $R/rtl/resume_port.sv > build_dm.log 2>&1 || { tail -30 build_dm.log; exit 1; }
echo built in $B/work
