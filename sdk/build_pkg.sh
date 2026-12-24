#!/bin/sh
# build_pkg.sh out.bin LOAD SIZE source.c...  : builds a package program image (rv32i) for the PRG copy
set -e
OUT=$1; LOAD=$2; SIZE=$3; shift 3
D=$(dirname "$0")
riscv64-unknown-elf-gcc -march=rv32i -mabi=ilp32 -Os -ffreestanding -nostdlib -nostartfiles -Wall \
    -I "$D/../src/fw" -Wl,--no-warn-rwx-segments -Wl,--defsym=LOAD=$LOAD -Wl,--defsym=SIZE=$SIZE \
    -T "$D/pkg.ld" -o "$OUT.elf" "$D/crt0.S" "$@" -lgcc
riscv64-unknown-elf-objcopy -O binary "$OUT.elf" "$OUT"
riscv64-unknown-elf-nm "$OUT.elf" | grep -q " _start$"
riscv64-unknown-elf-size "$OUT.elf"
