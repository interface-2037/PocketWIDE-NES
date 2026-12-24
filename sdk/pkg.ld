/* Package program link script. The program sits in the PRG copy at CPU address 0x1000_0000 + LOAD; ROM windows
 * copied by the DMA table go elsewhere in the copy (0x0000-0xBFFF in all). Set LOAD and SIZE with -defsym. */
LOAD = DEFINED(LOAD) ? LOAD : 0x8000;
SIZE = DEFINED(SIZE) ? SIZE : 0x4000;
MEMORY { COPY (rwx) : ORIGIN = 0x10000000 + LOAD, LENGTH = SIZE }
SECTIONS {
    .text : { *(.text.start) *(.text*) *(.rodata*) *(.srodata*) } > COPY
    /* 3.0.1: .data and .bss start word-aligned. crt0 clears .bss a word at a time, so an unaligned start
     * (after an odd-length .rodata) wiped the last bytes of .text: a string's tail read back as zero. */
    .data : { . = ALIGN(4); *(.data*) *(.sdata*) } > COPY
    .bss : { . = ALIGN(4); _bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > COPY
    _stack_top = ORIGIN(COPY) + LENGTH(COPY) - 16;
}
