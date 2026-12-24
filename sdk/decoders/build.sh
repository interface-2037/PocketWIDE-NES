#!/bin/sh
# builds the generic decoder image pwdec.bin (rv32i, LOAD 0x8000, SIZE 0x4000) from pwdec.c with the SDK's crt0.
# The committed pwdec.bin is this build; tests/host checks they match when the toolchain is present.
set -e
D=$(cd "$(dirname "$0")" && pwd); O=${1:-$D}
riscv64-unknown-elf-gcc -march=rv32i -mabi=ilp32 -Os -ffreestanding -nostdlib -nostartfiles -Wall \
    -I "$D/../../src/fw" -I "$D" -Wl,--no-warn-rwx-segments -Wl,--defsym=LOAD=0x8000 -Wl,--defsym=SIZE=0x4000 \
    -T "$D/pwdec.ld" -o "$O/pwdec.elf" "$D/../crt0.S" "$D/pwdec.c" -lgcc
riscv64-unknown-elf-objcopy -O binary -j .text -j .data "$O/pwdec.elf" "$O/pwdec.bin"
riscv64-unknown-elf-nm "$O/pwdec.elf" | awk '$3 == "_params" { print "_params", $1 }'
riscv64-unknown-elf-size "$O/pwdec.elf"
