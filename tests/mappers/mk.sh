#!/bin/sh
# mk.sh: builds and runs the mapper bench for every module in the 3.0 whitelist
cd "$(dirname "$0")"; U=${U:-$(cd ../../rtl/upstream && pwd)}; rc=0
b() { n=$1; f=$2; shift 2
  verilator --cc --exe --build -j 8 -Wno-fatal -Wno-lint -Wno-style -Wno-WIDTH -Wno-MULTIDRIVEN --top-module top -Mdir obj_$n "-DMOD=$n" "$@" \
    -CFLAGS "-DT_$n -O1" $U/regs_savestates.sv imp.sv stub.sv $f top.sv mapt.cpp -o mapt > b_$n.log 2>&1 || { echo "$n build FAIL"; grep -E "error|Error" b_$n.log | head -5; rc=1; return; }
  ./obj_$n/mapt ${SEED:-1} || rc=1; }
b Mapper28 $U/mappers/generic.sv -DCHRDOUT
b Mapper66 $U/mappers/generic.sv
b MMC1 $U/mappers/MMC1.sv
b MMC2 $U/mappers/MMC2.sv -DAINO
b MMC4 $U/mappers/MMC2.sv -DAINO
b MMC3 $U/mappers/MMC3.sv -DAINO -DM2INV
exit $rc
