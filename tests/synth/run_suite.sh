#!/bin/sh
# run_suite.sh BENCHDIR SYNTHDIR: the package suite on a built tb5 bench (frozen candidate). Prints one line per case.
B=$1; S=$2; cd "$B"
run() { name=$1; rom=$2; shift 2; env "$@" LOGPKG=1 ./obj_dir/tb5 "$rom" 0 "$S/synth.trace" "$S/run_$name.txt" "$S/run_$name.tm" > "$S/run_$name.out" 2>&1; }
run vscroll  "$S/pwtest_vscroll.nes"     PKG="$S/vscroll.pwp"
# late: the package after the game starts. LATE_SLOTS=n (the real order, for a core that holds the game): the package
# and all complete come n frames after the ROM; otherwise (beta 2, old order) the package lands at frame 200 alone
if [ -n "$LATE_SLOTS" ]; then run late "$S/pwtest_vscroll.nes" PKG="$S/vscroll.pwp" SLOTS="$LATE_SLOTS"
else run late "$S/pwtest_vscroll.nes" PKG="$S/vscroll.pwp" PKG_AT=200; fi
run slowdma  "$S/pwtest_vscroll.nes"     PKG="$S/vscroll.pwp" DM_LAT=400
run nopkg    "$S/pwtest_vscroll.nes"
run badcrc   "$S/pwtest_vscroll.nes"     PKG="$S/neg_badcrc.pwp"
run badrange "$S/pwtest_vscroll.nes"     PKG="$S/neg_badrange.pwp"
run trunc    "$S/pwtest_vscroll.nes"     PKG="$S/neg_trunc.pwp"
run wrongrom "$S/pwtest_vscroll_alt.nes" PKG="$S/vscroll.pwp"
run hang     "$S/pwtest_vscroll.nes"     PKG="$S/hang.pwp"
for n in vscroll late slowdma nopkg badcrc badrange trunc wrongrom hang; do
  f="$S/run_$n.txt"
  echo "$n: $(tail -1 "$S/run_$n.out") shown=$(grep -c 'show=1' "$f") pkg_frames=$(grep -c 'pkg=1' "$f") last_pkg=$(grep 'pkg=1' "$f" | tail -1 | cut -d' ' -f1)"
done
