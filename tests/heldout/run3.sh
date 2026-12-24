#!/bin/bash
# Held-out run 3 (after the refreeze): as run.sh, with level set 3. usage: run2.sh OUT ; env BENCH
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd)
python3 -B "$H/check_frozen.py"
bash "$R/tests/rooms/make_rooms.sh" "$1" "$H/heldout3.facts.json" heldout3
