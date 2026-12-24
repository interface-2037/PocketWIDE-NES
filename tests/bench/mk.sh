#!/bin/bash
# mk.sh dir srcdir(with wv_feed.sv picorv32.v wv_comp.sv wv_fw.hex)
set -e
D=$1; S=$2; mkdir -p $D; cp $S/wv_feed.sv $S/picorv32.v $S/wv_comp.sv $S/wv_fw.hex $D/; cd $D
verilator --cc wv_feed.sv picorv32.v wv_comp.sv --top-module wv_feed --exe ../${TB-tb4}.cpp -CFLAGS "${CF--DV2 -Os}" -Wno-fatal -Wno-lint -Wno-style --build -j 8 -o ${TB-tb4} > build.log 2>&1 || { tail -30 build.log; exit 1; }
echo built $D
