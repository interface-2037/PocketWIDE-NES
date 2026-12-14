#!/bin/sh
# builds the wide-view map program: wv_fw.hex (Verilator) and wv_fw.mif (Quartus), 3072 words
set -e
cd "$(dirname "$0")"
riscv64-unknown-elf-gcc -march=rv32i -mabi=ilp32 -Os -ffreestanding -nostdlib -nostartfiles -Wall -Wno-unused-function \
    -Wl,--no-warn-rwx-segments -T link.ld -o fw.elf start.S fw_main.c -lgcc
riscv64-unknown-elf-objcopy -O binary fw.elf fw.bin
python3 - <<'PY'
import struct
b = open('fw.bin', 'rb').read()
b += b'\0' * ((-len(b)) % 4)
w = list(struct.unpack('<%dI' % (len(b) // 4), b))
assert len(w) <= 3072 - 256, 'program too big: %d words' % len(w)
w += [0] * (3072 - len(w))
open('wv_fw.hex', 'w').write(''.join('%08x\n' % x for x in w))
with open('wv_fw.mif', 'w') as f:
    f.write('-- wide view map program (fw_main.c), built by build.sh\nWIDTH=32;\nDEPTH=3072;\nADDRESS_RADIX=HEX;\nDATA_RADIX=HEX;\nCONTENT BEGIN\n')
    last = max(i for i, x in enumerate(w) if x) if any(w) else -1
    for i in range(last + 1):
        f.write('%03X : %08X;\n' % (i, w[i]))
    if last + 1 < len(w):
        f.write('[%03X..%03X] : 00000000;\n' % (last + 1, len(w) - 1))
    f.write('END;\n')
print('program', len(b), 'bytes')
PY
riscv64-unknown-elf-size fw.elf

# copy the map program into the core build
cp wv_fw.hex wv_fw.mif ../../target/pocket/
