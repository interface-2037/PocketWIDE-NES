#!/bin/bash
# Held-out run 4 (after the refreeze): as run.sh, with level set 4. usage: run2.sh OUT ; env BENCH
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$(cd "$H/../.." && pwd)
python3 -B "$H/check_frozen.py"
bash "$R/tests/rooms/make_rooms.sh" "$1" "$H/heldout4.facts.json" heldout4
