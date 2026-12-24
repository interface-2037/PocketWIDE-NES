#!/bin/bash
# 3.0.1 resume identity (review finding 2), after mk_resume.sh, from ./work: which file each game-0 ROM takes.
# g3 and g3b: 256 KB of PRG, the same first 128 KB (so the same beta 2 fingerprint), different PRG after it.
# g3s: 128 KB of PRG. legacy(): a file's trailer rewritten as beta 2 wrote it ({"PWFP", the 128 KB fingerprint}).
cd "$(dirname "$0")/work"
r() { g=$1; shift; echo "-- $g $*"; timeout 1500 obj_$g/sim_$g "$@" 2>&1 | grep -E "PASS|FAIL|TIMEOUT"; }
legacy() { python3 -B -c "import sys,struct; f=bytearray(open(sys.argv[1],'rb').read()); n=int(sys.argv[3]); f[8*n:8*n+8]=struct.pack('<Q',(0x50574650<<32)|int(sys.argv[4])); open(sys.argv[2],'wb').write(f)" "$@"; }
r g3 +sc=fresh +out=fp_g3.bin
r g3b +sc=fresh +out=fp_g3b.bin
r g3s +sc=fresh +out=fp_g3s.bin
echo "== g3b given g3's file (same first 128 KB): must be refused"; r g3b +sc=empty_file +in=fp_g3.bin
echo "== g3 given g3b's file: must be refused"; r g3 +sc=empty_file +in=fp_g3b.bin
echo "== g3 given its own file: resumes"; r g3 +sc=resume +in=fp_g3.bin +out=fp_g3_2.bin
legacy fp_g3.bin fp_g3_old.bin 2657 195948557
legacy fp_g3s.bin fp_g3s_old.bin 2657 2596069104
echo "== g3 given its own state with a beta 2 trailer (256 KB: the old fingerprint can't prove it): refused"; r g3 +sc=empty_file +in=fp_g3_old.bin
echo "== g3b given that file: refused"; r g3b +sc=empty_file +in=fp_g3_old.bin
echo "== g3s given its own state with a beta 2 trailer (128 KB: fully covered): resumes, next file has the new trailer"; r g3s +sc=resume +in=fp_g3s_old.bin +out=fp_g3s_2.bin
echo "== g3 given g3s's beta 2 file: refused"; r g3 +sc=empty_file +in=fp_g3s_old.bin
