#!/bin/bash
# The held-out case: a level set written after the freeze, packaged by the public command alone.
#   1 the generator and decoder are unchanged since the freeze (check_frozen.py)
#   2 tests/rooms/make_rooms.sh with this folder's facts and the heldout variant: build the ROM, `pwnes make`,
#     run it on the core's 6502, replay it on the frozen beta2 bench, score it against the ROM build's own map
# usage: run.sh OUT ; env BENCH as for make_rooms.sh
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd)
python3 -B "$H/check_frozen.py"
bash "$R/tests/rooms/make_rooms.sh" "$1" "$H/heldout.facts.json" heldout
