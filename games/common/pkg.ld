/* Link script for a game's map program: code and constants from CODE (at most CODE_MAX bytes, all that goes into the
 * package), its RAM from BSS, the stack down from STACK. ROM windows go elsewhere in the 48 KB copy. */
MEMORY { CODE (rx) : ORIGIN = 0x10000000 + CODE_AT, LENGTH = CODE_MAX  RAM (rw) : ORIGIN = 0x10000000 + BSS_AT, LENGTH = STACK_AT - BSS_AT }
SECTIONS {
    .text : { *(.text.start) *(.text*) *(.rodata*) *(.srodata*) . = ALIGN(4); *(.data*) *(.sdata*) . = ALIGN(4); } > CODE
    .bss (NOLOAD) : { . = ALIGN(4); _bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > RAM
    _stack_top = 0x10000000 + STACK_AT;
    ASSERT(_bss_end + 512 <= _stack_top, "less than 512 bytes of stack")
    ASSERT(_bss_end <= 0x10000000 + BSS_MAX, "the RAM reaches a ROM window (or the stack)")
    /DISCARD/ : { *(.comment) *(.riscv.attributes) *(.note*) *(.eh_frame*) }
}
