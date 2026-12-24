#!/bin/bash
# The PWIDE DEMO, end to end, from this folder's sources only (no game data):
#   1 assemble the ROM, build the package program and the package (tools/pwnes, sdk)
#   2 run the ROM on the core's own 6502 (rtl/upstream/t65, GHDL) with a scripted controller: it writes its own
#     scroll, nametables and sprites; the trace records every CPU and PPU write (FRAMES frames, ~0.8 s each)
#   3 replay that trace through the frozen beta 2 wide-view bench (tests/bench/tb5.cpp, built from d5011b5's
#     wv_feed/firmware into BENCH): with the package docked and handheld, and without it
#   4 check (check_demo.py) and draw pictures (render_demo.py, labelled as rendered from simulation)
# usage: make_demo.sh OUT [FRAMES] ; env BENCH=dir with obj_dir/tb5 (skip step 3-4 if unset)
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd); O=$(mkdir -p "$1" && cd "$1" && pwd); N=${2:-920}
cd "$R"
python3 -B "$H/build_demo.py" "$O"
sdk/build_pkg.sh "$O/pkg_demo.bin" 0x8000 0x4000 "$H/pkg_demo.c" > /dev/null
python3 -B -m tools.pwnes build "$O/profile.json" --rom "$O/pwide_demo.nes" --program "$O/pkg_demo.bin" -o "$O/pwide_demo.pwp"
python3 -B -m tools.pwnes validate "$O/pwide_demo.pwp" --rom "$O/pwide_demo.nes"
# controller: 60 idle, 200 Right, 100 Right+B, 120 Left, 20 Up, 20 Down, then idle (the demo walks on its own)
mkdir -p "$O/ghdl"; cd "$O/ghdl"
python3 -c "
seq = [(60,0),(200,1),(100,65),(120,2),(20,8),(20,4),(400,0)]
open('pads.txt','w').write(''.join('%d\n' % v for n, v in seq for _ in range(n)))
rom = open('../pwide_demo.nes','rb').read(); open('prg.hex','w').write(''.join('%d\n' % b for b in rom[16:16+32768]))"
T=$R/rtl/upstream/t65
ghdl -a --std=08 -frelaxed -fsynopsys $R/rtl/upstream/bus_savestates.vhd $T/T65_Pack.vhd $T/T65_ALU.vhd $T/T65_MCode.vhd $T/T65.vhd "$H/tb_t65.vhd"
ghdl -e --std=08 -frelaxed -fsynopsys tb_t65
ghdl -r --std=08 -frelaxed -fsynopsys tb_t65 -gFRAMES=$N -gOUTF=trace.txt --ieee-asserts=disable > run.log 2>&1
python3 -B "$H/trace2bin.py" trace.txt "$O/demo.trace"
[ -z "$BENCH" ] && { echo "trace in $O/ghdl/trace.txt (set BENCH to run the wide-view bench)"; exit 0; }
mkdir -p "$O/run"; cd "$BENCH"
LOGPKG=1 PKG="$O/pwide_demo.pwp" ./obj_dir/tb5 "$O/pwide_demo.nes" 0 "$O/demo.trace" "$O/run/dock.txt" "$O/run/dock.tm" > "$O/run/dock.out" 2>&1 &
LOGPKG=1 HANDHELD=1 PKG="$O/pwide_demo.pwp" ./obj_dir/tb5 "$O/pwide_demo.nes" 0 "$O/demo.trace" "$O/run/hh.txt" "$O/run/hh.tm" > "$O/run/hh.out" 2>&1 &
LOGPKG=1 ./obj_dir/tb5 "$O/pwide_demo.nes" 0 "$O/demo.trace" "$O/run/nopkg.txt" "$O/run/nopkg.tm" > "$O/run/nopkg.out" 2>&1 &
wait
python3 -B "$H/check_demo.py" "$O/ghdl/trace.txt" "$O/expected_tmap.bin" "$O/run/dock.txt" "$O/run/dock.tm" "$O/run/hh.txt" "$O/run/hh.tm" "$O/run/nopkg.txt" | tee "$O/run/check.txt"
mkdir -p "$O/img"
for F in 250 600; do
  python3 -B "$H/render_demo.py" "$O/pwide_demo.nes" "$O/ghdl/trace.txt" $F "$O/img/f$F" "$O/run/dock.txt" "$O/run/dock.tm" 640 2 > /dev/null
  python3 -B "$H/render_demo.py" "$O/pwide_demo.nes" "$O/ghdl/trace.txt" $F "$O/img/hh$F" "$O/run/hh.txt" "$O/run/hh.tm" 400 2 > /dev/null
  python3 -B "$H/render_demo.py" "$O/pwide_demo.nes" "$O/ghdl/trace.txt" $F "$O/img/np$F" "$O/run/nopkg.txt" "$O/run/nopkg.tm" 640 2 > /dev/null
done
