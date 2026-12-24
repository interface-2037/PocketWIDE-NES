/* Link script of the generic decoder: code and constants at LOAD, then the parameter block `pwnes make` appends
 * (_params, 8-aligned), with .bss kept apart at LOAD + 0x3000 so the parameters never meet it. */
LOAD = DEFINED(LOAD) ? LOAD : 0x8000;
SIZE = DEFINED(SIZE) ? SIZE : 0x4000;
MEMORY { COPY (rwx) : ORIGIN = 0x10000000 + LOAD, LENGTH = SIZE }
SECTIONS {
    .text : { *(.text.start) *(.text*) *(.rodata*) *(.srodata*) . = ALIGN(4); } > COPY
    .data : { . = ALIGN(4); *(.data*) *(.sdata*) . = ALIGN(8); } > COPY
    _params = .;
    .bss ORIGIN(COPY) + 0x3000 (NOLOAD) : { _bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > COPY
    _stack_top = ORIGIN(COPY) + LENGTH(COPY) - 16;
}
