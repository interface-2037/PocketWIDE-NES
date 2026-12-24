#!/bin/sh
# run_wake_sweep.sh BENCHDIR ROOMSDIR OUT: a wake from sleep whose state load lands anywhere in the package check
# (review R2): PWIDE ROOMS with its package, the Pocket's state load (trace frame 150) starting 0 to 150 ms after
# all complete in 3 ms steps, and with a 64 KB package 0 to 1600 ms in 50 ms steps plus 1240-1360 ms in 3 ms steps
# (its copy window). State bytes go in at about the bridge's pace (LOAD_PACE=8). Every load must end wide with the
# CHR copy equal to the game's CHR RAM and every captured byte equal to the game's RAM: check_wake.py.
set -e
H=$(cd "$(dirname "$0")" && pwd); B=$1; R=$2; O=$(mkdir -p "$3" && cd "$3" && pwd)
P=$R/pkg/pwide_rooms.pwp
python3 -B "$H/make_big.py" "$P" "$O/rooms_64k.pwp"
{ for ms in $(seq 0 3 150); do echo "step w3k_$ms $R/pwide_rooms.nes $R/rooms.trace 30 pkg=$P wake=150 wakeat=$((ms * 1000))"; done
  for ms in $(seq 0 50 1600) $(seq 1240 3 1360); do echo "step w64k_$ms $R/pwide_rooms.nes $R/rooms.trace 30 pkg=$O/rooms_64k.pwp wake=150 wakeat=$((ms * 1000))"; done
} > "$O/script.txt"
cd "$B" && LOAD_PACE=8 ./obj_dir/tb6 "$O/script.txt" "$O/frames.log" > "$O/summary.txt"
