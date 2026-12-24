#!/bin/sh
# pictures.sh BENCHDIR WHAT SRC OUT: the picture checks of make_demo.sh / make_rooms.sh / synth run_suite.sh again,
# on another tb5 build (the candidate's), reusing SRC (that script's output: ROM, trace, package, references; the
# 6502 run is not repeated). The bench loads in the Pocket's own order (tb5's default): ROM, slots, package, 008F.
#   WHAT: rooms | demo | synth. Writes OUT/run (rooms, demo) or OUT/run_*.txt (synth) and runs the same check.
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd); B=$(cd "$1" && pwd); W=$2; S=$(cd "$3" && pwd)
O=$(mkdir -p "$4" && cd "$4" && pwd)
for f in "$S"/*; do n=$(basename "$f"); [ "$n" = run ] || [ -e "$O/$n" ] || ln -s "$f" "$O/$n"; done
cd "$B"
case $W in
rooms)
  mkdir -p "$O/run"; P="$O/pkg/pwide_rooms.pwp"
  LOGPKG=1 PKG="$P" ./obj_dir/tb5 "$O/pwide_rooms.nes" 0 "$O/rooms.trace" "$O/run/dock.txt" "$O/run/dock.tm" > "$O/run/dock.out" 2>&1 &
  LOGPKG=1 HANDHELD=1 PKG="$P" ./obj_dir/tb5 "$O/pwide_rooms.nes" 0 "$O/rooms.trace" "$O/run/hh.txt" "$O/run/hh.tm" > "$O/run/hh.out" 2>&1 &
  LOGPKG=1 PKG="$P" ./obj_dir/tb5 "$O/pwide_rooms.nes" 0 "$O/area0.trace" "$O/run/a0.txt" "$O/run/a0.tm" > "$O/run/a0.out" 2>&1 &
  LOGPKG=1 ./obj_dir/tb5 "$O/pwide_rooms.nes" 0 "$O/rooms.trace" "$O/run/nopkg.txt" "$O/run/nopkg.tm" > "$O/run/nopkg.out" 2>&1 &
  wait
  python3 -B "$R/tests/rooms/check_rooms.py" "$O" | tee "$O/run/check.txt" ;;
demo)
  mkdir -p "$O/run"
  LOGPKG=1 PKG="$O/pwide_demo.pwp" ./obj_dir/tb5 "$O/pwide_demo.nes" 0 "$O/demo.trace" "$O/run/dock.txt" "$O/run/dock.tm" > "$O/run/dock.out" 2>&1 &
  LOGPKG=1 HANDHELD=1 PKG="$O/pwide_demo.pwp" ./obj_dir/tb5 "$O/pwide_demo.nes" 0 "$O/demo.trace" "$O/run/hh.txt" "$O/run/hh.tm" > "$O/run/hh.out" 2>&1 &
  LOGPKG=1 ./obj_dir/tb5 "$O/pwide_demo.nes" 0 "$O/demo.trace" "$O/run/nopkg.txt" "$O/run/nopkg.tm" > "$O/run/nopkg.out" 2>&1 &
  wait
  python3 -B "$R/tests/demo/check_demo.py" "$O/ghdl/trace.txt" "$O/expected_tmap.bin" "$O/run/dock.txt" "$O/run/dock.tm" \
      "$O/run/hh.txt" "$O/run/hh.tm" "$O/run/nopkg.txt" | tee "$O/run/check.txt" ;;
synth)
  for f in "$S"/run_*; do rm -f "$O/$(basename "$f")"; done
  # late, in the real order: all complete 5.5 s after the ROM (the hold lets the game go at 5 s; the package must
  # still start when it comes). A package arriving after all complete can't happen on the Pocket.
  LATE_SLOTS=330 sh "$R/tests/synth/run_suite.sh" "$B" "$O" ;;
esac
