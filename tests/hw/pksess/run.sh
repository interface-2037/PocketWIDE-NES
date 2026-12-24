#!/bin/sh
# pk_session unit test (candidate, Verilator 5)
set -e
B=$(cd "$(dirname "$0")" && pwd); R=$(cd "$B/../../.." && pwd); W=${W:-$B/work}; mkdir -p "$W"; cd "$W"
verilator --binary --timing -Wno-fatal -Wno-lint -Wno-style --top-module tb_pksess -Mdir obj -o sim "$B/tb_pksess.sv" "$R/target/pocket/pk_session.sv" > build.log 2>&1 || { tail -20 build.log; exit 1; }
obj/sim | grep -E "PASS|FAIL|=="
