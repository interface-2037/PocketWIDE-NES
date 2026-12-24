#!/bin/bash
# ss_layout unit test (Verilator 5): headers through the real game loader; 3.0.1 against beta 2's conditions.
set -e
B=$(cd "$(dirname "$0")" && pwd); R=$(cd "$B/../../.." && pwd); W=${W:-$B/work}; mkdir -p "$W"; cd "$W"
# beta 2's conditions, from the commit beta 2 was built from
git -C "$R" show d5011b5:rtl/upstream/nes.v | python3 -B -c '
import sys; s = sys.stdin.read(); a = s.index("wire [7:0] ss_mapper"); b = s.index("// wide view taps")
print("module ss_layout_beta2 (input wire [63:0] mapper_flags, input wire ss_mt, output wire ss_lite, output wire ss_short3);")
print(s[a:b]); print("endmodule")' > ss_layout_beta2.sv
verilator --binary --timing -Wno-fatal -Wno-lint -Wno-style -Wno-WIDTH --top-module tb_lay -Mdir obj -o sim \
  "$B/tb_lay.sv" "$R/rtl/ss_layout.sv" ss_layout_beta2.sv "$R/rtl/gameloader.sv" > build.log 2>&1 || { tail -20 build.log; exit 1; }
fails=0
while IFS='|' read -r left exp what; do
  [[ "$left" =~ ^# || -z "$left" ]] && continue
  name=$(echo $left | cut -d' ' -f1); hdr=$(echo $left | cut -d' ' -f2- | tr -d ' ')
  out=$(obj/sim +name=$name +hdr=$hdr | grep "^$name")
  got=$(echo $out | awk '{print $3, $4}'); old=$(echo $out | awk '{print $6, $7}'); exp=$(echo $exp)
  if [ "$got" = "$exp" ]; then r=PASS; else r=FAIL; fails=$((fails+1)); fi
  ch=""; [ "$got" != "$old" ] && ch=" (beta 2: lite/short $old)"
  echo "  $r $name: lite/short $got$ch -$what"
done < "$B/cases.txt"
echo "== ss_layout: $fails failures =="
[ $fails = 0 ]
