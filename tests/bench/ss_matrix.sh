#!/bin/bash
# ss_matrix.sh: the save-state engine (savestates.vhd) in GHDL: save in one layout, load in another, forged headers.
# Modes: 0 full, 1 lite, 2 Blaster Master, 3 Metroid, 4 another game on a CHR-RAM board (3.0). Prints one line per
# pair; load_done 1 = taken, 0 = refused.
B=$(cd "$(dirname "$0")" && pwd); U=$B/../../rtl/upstream; mkdir -p $B/work/ghdl; cd $B/work/ghdl
ghdl -a --std=08 -frelaxed $U/bus_savestates.vhd $U/savestates.vhd $B/tb_ss3.vhd 2>/dev/null && ghdl -e --std=08 -frelaxed tb || exit 1
run() { ghdl -r --std=08 -frelaxed tb -gSM=$1 -gLM=$2 -gFORGE=$3 --ieee-asserts=disable 2>&1 | grep "LOAD mode" | sed "s/.*LOAD/SM=$1 LOAD/"; }
export -f run
(for sm in 1 2 3 4; do for lm in 0 1 2 3 4; do echo "$sm $lm 0"; done; done
 for f in 1 2 3 4; do for m in 2 3 4; do echo "$m $m $f"; done; done; echo "0 3 0"; echo "0 4 0") | xargs -P 8 -L1 bash -c 'run $0 $1 $2' | sort
