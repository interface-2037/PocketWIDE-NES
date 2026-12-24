#!/bin/sh
# build.sh OUT.bin CODE_AT CODE_MAX BSS_AT STACK_AT source.c : a game's map program (rv32i), with clang and lld, or
# with riscv64-unknown-elf-gcc when CC_RV=gcc. The two give different bytes; each package records which one was used.
# BSS_MAX in the environment: the RAM must end at or before it (default: 512 bytes below the stack's top).
set -e
OUT=$1; CA=$2; CM=$3; BA=$4; SA=$5; shift 5
D=$(cd "$(dirname "$0")" && pwd)
FL="-march=rv32i -mabi=ilp32 ${OPT:--O2} -ffreestanding -nostdlib -fno-builtin -Wall -Wno-unused-function -I $D/../../src/fw -I $D"
LD="-Wl,--defsym=CODE_AT=$CA -Wl,--defsym=CODE_MAX=$CM -Wl,--defsym=BSS_AT=$BA -Wl,--defsym=STACK_AT=$SA -Wl,--defsym=BSS_MAX=${BSS_MAX:-$((SA - 512))} -T $D/pkg.ld"
if [ "$CC_RV" = gcc ]; then
  riscv64-unknown-elf-gcc $FL -nostartfiles -Wl,--no-warn-rwx-segments $LD -o "$OUT.elf" "$D/../../sdk/crt0.S" "$@" "$D/rt.c"
  riscv64-unknown-elf-objcopy -O binary -j .text "$OUT.elf" "$OUT"
else
  clang --target=riscv32 -mno-relax -fuse-ld=lld $FL $LD -o "$OUT.elf" "$D/../../sdk/crt0.S" "$@" "$D/rt.c"
  llvm-objcopy -O binary -j .text "$OUT.elf" "$OUT"
fi
ls -l "$OUT" | awk '{print "program", $5, "bytes"}'
