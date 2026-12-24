#!/bin/sh
# build_game.sh GAME ROM OUTDIR : builds games/GAME's map program and its package for ROM (read only).
set -e
G=$1; ROM=$2; O=$3
D=$(cd "$(dirname "$0")" && pwd); mkdir -p "$O"; O=$(cd "$O" && pwd)
# The ROM windows the package loads into the same 48 KB must stay clear of the program, its RAM and its stack: BSS_MAX is where
# the first window above the RAM begins (or the stack's last 512 bytes), and the link fails if the RAM reaches it.
A=$(python3 -I -c "
import json,sys
c=json.load(open(sys.argv[1]))['package']; w=c['wide_view'].get('dma',[]); c=c['code']
n=lambda v:int(str(v),0)
load,size,bss,stack=(n(c[k]) for k in ('load','max','bss','stack')); top=stack-512
for d in w:
    if d.get('to'): continue
    a=n(d['dst']); b=a+n(d['len'])
    if a<load+size and b>load: sys.exit('build_game: the ROM window at %#x overlaps the program'%a)
    if a<=bss<b: sys.exit('build_game: the ROM window at %#x overlaps the RAM'%a)
    if a<=stack and b>stack-512: sys.exit('build_game: the ROM window at %#x overlaps the stack'%a)
    if a>bss: top=min(top,a)
print(c['load'],c['max'],c['bss'],c['stack'],top,' '.join(c['sources']))" "$D/$G/profile.json")
set -- $A
L=$1; M=$2; B=$3; S=$4; BSS_MAX=$5; export BSS_MAX; shift 5
SRC=""; for f in "$@"; do SRC="$SRC $D/$G/$f"; done
"$D/common/build.sh" "$O/$G.bin" $L $M $B $S $SRC
cd "$D/.." && python3 -m tools.pwnes build "$D/$G/profile.json" --rom "$ROM" --program "$O/$G.bin" -o "$O/$G.pwp"
