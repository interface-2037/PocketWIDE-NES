#!/bin/sh
# builds the wide-view map program: wv_fw.hex (Verilator) and wv_fw_lo.mif + wv_fw_hi.mif (Quartus), 6144 words (24 KB)
set -e
cd "$(dirname "$0")"
riscv64-unknown-elf-gcc -march=rv32i -mabi=ilp32 -Os -ffreestanding -nostdlib -nostartfiles -Wall -Wno-unused-function \
    -Wl,--no-warn-rwx-segments -T link.ld -o fw.elf start.S fw_main.c mt_core.c pkg_boot.c -lgcc
riscv64-unknown-elf-objcopy -O binary fw.elf fw.bin
python3 - <<'PY'
import struct
b = open('fw.bin', 'rb').read()
b += b'\0' * ((-len(b)) % 4)
w = list(struct.unpack('<%dI' % (len(b) // 4), b))
assert len(w) <= 6144 - 256, 'program too big: %d words' % len(w)
w += [0] * (6144 - len(w))
open('wv_fw.hex', 'w').write(''.join('%08x\n' % x for x in w))
def mif(name, words, what):
    with open(name, 'w') as f:
        f.write('-- wide view map program (fw_main.c), built by build.sh: %s\nWIDTH=32;\nDEPTH=%d;\nADDRESS_RADIX=HEX;\nDATA_RADIX=HEX;\nCONTENT BEGIN\n' % (what, len(words)))
        last = max([i for i, x in enumerate(words) if x], default=-1)
        for i in range(last + 1):
            f.write('%03X : %08X;\n' % (i, words[i]))
        if last + 1 < len(words):
            f.write('[%03X..%03X] : 00000000;\n' % (last + 1, len(words) - 1))
        f.write('END;\n')
mif('wv_fw_lo.mif', w[:4096], 'words 0-4095')
mif('wv_fw_hi.mif', w[4096:], 'words 4096-6143')
print('program', len(b), 'bytes')
# (review R4) the stack grows down from the top of the 24 KB into what .bss leaves: the deepest call path measured
# 592 bytes (review model/stack.py, Dec 23); keep at least STACK_NEED free
import subprocess
nm = subprocess.run(['riscv64-unknown-elf-nm', 'fw.elf'], capture_output=True, text=True).stdout
end = int([l.split()[0] for l in nm.splitlines() if l.endswith(' _bss_end')][0], 16)
free, need = 24 * 1024 - end, 640
print('stack room', free, 'bytes (need', need, ')')
assert free >= need, 'not enough room for the stack: %d bytes free, %d needed' % (free, need)
PY
riscv64-unknown-elf-size fw.elf

# copy the map program into the core build
[ -d ../../target/pocket ] && cp wv_fw.hex wv_fw_lo.mif wv_fw_hi.mif ../../target/pocket/ || true
