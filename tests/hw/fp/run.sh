#!/bin/sh
# rom_fp unit test (Verilator 5): synthetic ROMs only. Prints PASS/FAIL lines.
set -e
B=$(cd "$(dirname "$0")" && pwd); R=$(cd "$B/../../.." && pwd); W=${W:-$B/work}; mkdir -p "$W"; cd "$W"
python3 -B "$B/mk_roms.py" "$W/roms" > /dev/null
verilator --binary --timing -Wno-fatal -Wno-lint -Wno-style --top-module tb_fp -Mdir obj -o sim "$B/tb_fp.sv" "$R/rtl/rom_fp.sv" > build.log 2>&1 || { tail -20 build.log; exit 1; }
: > got.txt
while read name flags rest; do obj/sim +rom=roms/$name.nes +name=$name +flags=$flags | grep -v '^-' >> got.txt; done < roms/expect.txt
python3 -B "$B/check.py" roms/expect.txt got.txt "$R"
