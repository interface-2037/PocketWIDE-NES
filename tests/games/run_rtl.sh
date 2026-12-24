#!/bin/sh
# run_rtl.sh ROMDIR PKGDIR BENCHDIR OUT [RUN...]: the game packages on the RTL bench, against the core model.
#   ROMDIR   your ROMs as smb.nes, mm2.nes, contra.nes (read only; never copied into OUT)
#   PKGDIR   smb.pwp, mm2.pwp, contra.pwp (sh games/build_game.sh GAME ROM PKGDIR)
#   BENCHDIR a candidate tb6 build: TB=tb6 CF="-DV2 -DCAND -DHOLD -DDMSTALL -DFWPS=0x<pkg_status in src/fw/fw.elf> -Os"
#            bash tests/bench/mk.sh BENCHDIR target/pocket
#   OUT      traces, logs and tile maps (they hold what the game wrote: keep them private, like the ROMs)
# Each run: games/check/rtltrace plays a flow (tests/games/flows) on the core model and writes the NES's bus events;
# tb6 plays those events with the same package on the real wv_feed, map CPU and firmware, in the Pocket's load order;
# check_rtl.py compares the view at every frame and the tile map at the end. Two runs at a time.
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd)
RD=$(cd "$1" && pwd); PD=$(cd "$2" && pwd); B=$(cd "$3" && pwd); O=$(mkdir -p "$4" && cd "$4" && pwd); shift 4
RUNS=${*:-"smb_play smb_auto mm2_menu_death contra_e5 contra_e7 contra_ego"}
g++ -O2 -std=c++17 -o "$O/rtltrace" "$R/games/check/rtltrace.cpp"
frames() { case $1 in smb_play) echo 1500;; smb_auto) echo 3600;; mm2_*) echo 2500;; contra_ego) echo 1000;; *) echo 1900;; esac; }
game() { case $1 in smb*) echo smb;; mm2*) echo mm2;; *) echo contra;; esac; }
one() {
  r=$1; g=$(game $r); n=$(frames $r)
  [ -f "$H/flows/$r.txt" ] || { echo "no flow $H/flows/$r.txt" > "$O/$r.check.txt"; echo "== rtl: 1 failures ==" >> "$O/$r.check.txt"; return; }
  "$O/rtltrace" "$RD/$g.nes" "$PD/$g.pwp" "$R/target/pocket/wv_fw.hex" "$H/flows/$r.txt" $n \
      "$O/$r.trace" "$O/$r.model.log" "$O/$r.model.tm" > "$O/$r.model.out"
  echo "step $r $RD/$g.nes $O/$r.trace $n pkg=$PD/$g.pwp log=$O/$r.rtl.log tm=$O/$r.rtl.tm" > "$O/$r.sc"
  (cd "$B" && ./obj_dir/tb6 "$O/$r.sc" "$O/$r.frames" > "$O/$r.rtl.out" 2>&1)
  python3 -B "$H/check_rtl.py" "$O/$r.model.log" "$O/$r.model.tm" "$O/$r.rtl.log" "$O/$r.rtl.tm" > "$O/$r.check.txt" || true
}
set -- $RUNS
while [ $# -gt 0 ]; do
  one $1 & a=$1; shift
  if [ $# -gt 0 ]; then one $1 & shift; fi
  wait
done
for r in $RUNS; do echo "== $r: $(cat "$O/$r.model.out")"; cat "$O/$r.rtl.out" | tail -1; cat "$O/$r.check.txt"; done | tee "$O/summary.txt"
grep -h "== rtl:" "$O"/*.check.txt | awk '{s+=$3} END {print "== games on the RTL bench: " NR " runs, " s " failures =="}' | tee -a "$O/summary.txt"
