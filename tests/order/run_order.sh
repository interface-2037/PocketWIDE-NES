#!/bin/sh
# run_order.sh BENCHDIR ROOMSDIR DEMODIR OUT: every way a cartridge reaches the core, in the Pocket's own order
# (OS 3.0 debug log: slot 0, 10, 12, 10, 13, then 008F), on one device and SDRAM: power-on, the same ROM without a
# package, Load Cartridge, Start fresh, auto-resume, wake, a 64 KB package, another ROM with and without its
# package, a built-in game, and a load where 008F never comes. BENCHDIR: a tb6 build (tests/bench/mk.sh, TB=tb6);
# ROOMSDIR: tests/rooms/make_rooms.sh output; DEMODIR: tests/demo/make_demo.sh output. Check: check_order.py.
set -e
H=$(cd "$(dirname "$0")" && pwd); B=$1; R=$2; D=$3; O=$(mkdir -p "$4" && cd "$4" && pwd)
P=$R/pkg/pwide_rooms.pwp
python3 -B "$H/make_big.py" "$P" "$O/rooms_64k.pwp"
cat > "$O/script.txt" <<EOS
step 01_power_on_rooms   $R/pwide_rooms.nes $R/rooms.trace 5000 pkg=$P log=$O/01.txt tm=$O/01.tm
step 02_same_rom_no_pkg  $R/pwide_rooms.nes $R/rooms.trace 150
step 03_load_cart_rooms  $R/pwide_rooms.nes $R/rooms.trace 300 pkg=$P
step 04_start_fresh      $R/pwide_rooms.nes $R/rooms.trace 300 restart
step 05_resume_rooms     $R/pwide_rooms.nes $R/rooms.trace 200 pkg=$P resume=150
step 06_wake_rooms       $R/pwide_rooms.nes $R/rooms.trace 200 pkg=$P wake=150
step 07_rooms_64k_pkg    $R/pwide_rooms.nes $R/rooms.trace 300 pkg=$O/rooms_64k.pwp
step 08_demo_no_pkg      $D/pwide_demo.nes $D/demo.trace 150
step 09_demo_pkg         $D/pwide_demo.nes $D/demo.trace 240 pkg=$D/pwide_demo.pwp
step 10_builtin_game_id  $D/pwide_demo.nes $D/demo.trace 120 game=1
step 11_rooms_after_demo $R/pwide_rooms.nes $R/rooms.trace 300 pkg=$P
step 12_no_all_complete  $R/pwide_rooms.nes $R/rooms.trace 60 pkg=$P noslots
EOS
cd "$B" && ./obj_dir/tb6 "$O/script.txt" "$O/frames.log" | tee "$O/summary.txt"
