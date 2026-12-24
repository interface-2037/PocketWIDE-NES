#!/bin/bash
# every scenario for one game: $1 = bm or mt; $2 = the other game's file (for the cross-game check)
g=$1
r() { timeout 1500 obj_$g/sim_$g "$@" 2>&1 | grep -E "PASS|FAIL|==|hold lasted|TIMEOUT|\[eng\]"; }
r +sc=fresh +out=${g}_A.bin
r +sc=resume +in=${g}_A.bin +out=${g}_B.bin
r +sc=resume_menu +in=${g}_A.bin
case $g in g*) r +sc=resume_pkg +in=${g}_A.bin ;; esac   # candidate: the resume waits for the package
r +sc=auto_off +in=${g}_A.bin
r +sc=wake +in=${g}_A.bin
r +sc=fresh_start +in=${g}_A.bin +out=${g}_Z.bin
r +sc=empty_file +in=${g}_Z.bin
r +sc=stale +in=${g}_A.bin
r +sc=sleep +in=${g}_A.bin
[ -n "$2" ] && r +sc=empty_file +in=$2
# candidate (review R6): menu snapshot, sleep, wake, resume and Start fresh while package reads run (game 0 boards)
case $g in g*)
  r +sc=fresh +dm=1 +out=${g}_D.bin
  r +sc=sleep +in=${g}_A.bin +dm=1
  r +sc=wake +in=${g}_A.bin +dm=1
  r +sc=resume +in=${g}_A.bin +dm=1
  r +sc=fresh_start +in=${g}_A.bin +dm=1 ;;
esac
