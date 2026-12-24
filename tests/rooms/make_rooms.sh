#!/bin/bash
# PWIDE ROOMS end to end, from this folder's sources and the public command only:
#   1 build the ROM (build_rooms.py), then its package with `pwnes make` from the facts file (no per-game code)
#   2 run the ROM on the core's own 6502 (rtl/upstream/t65, GHDL, UxROM banking) with a scripted controller
#   3 replay the trace through the frozen beta 2 wide-view bench (tests/bench/tb5.cpp built from d5011b5): the whole
#     run docked and handheld, the run cut before the door (area 0), and the whole run without the package
#   4 check it against the expected tile maps the ROM's own build wrote (check_rooms.py)
# usage: make_rooms.sh OUT [FACTS] [VARIANT] ; env BENCH=dir with obj_dir/tb5 (steps 3-4 skipped if unset)
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd); O=$(mkdir -p "$1" && cd "$1" && pwd)
FACTS=${2:-$H/pwide_rooms.facts.json}; VAR=${3:+--variant $3}
cd "$R"
python3 -B "$H/build_rooms.py" "$O" $VAR
python3 -B -m tools.pwnes make "$FACTS" --rom "$O/pwide_rooms.nes" --out "$O/pkg" --json --report "$O/make.json" > /dev/null \
  || { echo "pwnes make refused the facts (see $O/make.json)"; exit 1; }
# controller: the script in layout.json (build_rooms.py PADS, or the variant's own "pads")
mkdir -p "$O/ghdl"; cd "$O/ghdl"
FRAMES=$(python3 -c "
import json; lay = json.load(open('../layout.json'))
open('pads.txt','w').write(''.join('%d\n' % v for n, v in lay['pads'] for _ in range(n)))
rom = open('../pwide_rooms.nes','rb').read(); open('prg.hex','w').write(''.join('%d\n' % b for b in rom[16:16+65536]))
print(lay['frames'])")
T=$R/rtl/upstream/t65
ghdl -a --std=08 -frelaxed -fsynopsys $R/rtl/upstream/bus_savestates.vhd $T/T65_Pack.vhd $T/T65_ALU.vhd $T/T65_MCode.vhd $T/T65.vhd "$R/tests/demo/tb_t65.vhd"
ghdl -e --std=08 -frelaxed -fsynopsys tb_t65
ghdl -r --std=08 -frelaxed -fsynopsys tb_t65 -gFRAMES=$FRAMES -gOUTF=trace.txt -gPRGSIZE=65536 -gMAPPER=2 --ieee-asserts=disable > run.log 2>&1
python3 -B "$R/tests/demo/trace2bin.py" trace.txt "$O/rooms.trace"
DOORF=$(python3 -B "$H/check_rooms.py" --door trace.txt)
python3 -c "
import sys; n = int(sys.argv[1]) - 8; out = []; f = 0
for l in open('trace.txt'):
    out.append(l)
    if l.startswith('4 '):
        f += 1
        if f >= n: break
open('area0.txt','w').writelines(out)" "$DOORF"
python3 -B "$R/tests/demo/trace2bin.py" area0.txt "$O/area0.trace"
[ -z "$BENCH" ] && { echo "trace in $O/ghdl/trace.txt (set BENCH to run the wide-view bench)"; exit 0; }
mkdir -p "$O/run"; cd "$BENCH"
P="$O/pkg/pwide_rooms.pwp"
LOGPKG=1 PKG="$P" ./obj_dir/tb5 "$O/pwide_rooms.nes" 0 "$O/rooms.trace" "$O/run/dock.txt" "$O/run/dock.tm" > "$O/run/dock.out" 2>&1 &
LOGPKG=1 HANDHELD=1 PKG="$P" ./obj_dir/tb5 "$O/pwide_rooms.nes" 0 "$O/rooms.trace" "$O/run/hh.txt" "$O/run/hh.tm" > "$O/run/hh.out" 2>&1 &
LOGPKG=1 PKG="$P" ./obj_dir/tb5 "$O/pwide_rooms.nes" 0 "$O/area0.trace" "$O/run/a0.txt" "$O/run/a0.tm" > "$O/run/a0.out" 2>&1 &
LOGPKG=1 ./obj_dir/tb5 "$O/pwide_rooms.nes" 0 "$O/rooms.trace" "$O/run/nopkg.txt" "$O/run/nopkg.tm" > "$O/run/nopkg.out" 2>&1 &
wait
python3 -B "$H/check_rooms.py" "$O" | tee "$O/run/check.txt"
