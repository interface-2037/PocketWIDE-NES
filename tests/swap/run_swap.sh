#!/bin/sh
# run_swap.sh BENCHDIR DEMODIR SYNTHDIR OUT: one device and one SDRAM through 11 cartridge loads (tests/bench/tb6.cpp),
# nothing cleared between them, as the Pocket keeps its SDRAM: no package, a package, the same ROM again with no
# package, another ROM, back, shorter files and a cut-off transfer, a late package.
#   BENCHDIR: a tb6 build (tests/bench/mk.sh with TB=tb6) and its wv_fw.hex; DEMODIR: tests/demo/make_demo.sh output;
#   SYNTHDIR: tests/synth/make_synth.py + make_packages.sh output. Prints one line per load.
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd); B=$1; D=$2; S=$3; O=$(mkdir -p "$4" && cd "$4" && pwd)
cd "$R"
# a package for the demo with other code (and so another CRC), to cut short after a good one
python3 -B -m tools.pwnes build "$D/profile.json" --rom "$D/pwide_demo.nes" --program "$S/hang.bin" -o "$O/demo_other_code.pwp" > /dev/null
DT=$D/demo.trace; DR=$D/pwide_demo.nes
cat > "$O/script.txt" <<EOS
step 1_cold_no_pkg        $DR $DT 240
step 2_valid_pkg          $DR $DT 240 pkg=$D/pwide_demo.pwp
step 3_same_rom_no_pkg    $DR $DT 240
step 4_other_rom_no_pkg   $S/pwtest_vscroll.nes $S/synth.trace 240
step 5_back_demo_no_pkg   $DR $DT 240
step 6_trunc_same_prefix  $DR $DT 240 pkg=$D/pwide_demo.pwp pkgtrunc=500
step 6b_cut_off_transfer  $DR $DT 240 pkg=$D/pwide_demo.pwp pkgint=500
step 7b_trunc_new_code    $DR $DT 240 pkg=$O/demo_other_code.pwp pkgtrunc=200
step 2r_valid_again       $DR $DT 240 pkg=$D/pwide_demo.pwp
step 8_other_rom_late_pkg $S/pwtest_vscroll.nes $S/synth.trace 300 pkg=$S/vscroll.pwp pkgat=200
step 9_demo_after_late    $DR $DT 240
EOS
cd "$B" && ./obj_dir/tb6 "$O/script.txt" "$O/frames.log" | tee "$O/summary.txt"
