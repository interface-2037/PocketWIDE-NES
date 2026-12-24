/* PocketWIDE NES package program start: the built-in loader jumps here (header "entry") with package mode on.
 * The stack moves into the package's own part of the PRG copy (_stack_top from the link script), .bss is
 * cleared, then pkg_main runs. It must never return, and must write IO_COMMIT every NES frame. */
    .section .text.start
    .global _start
_start:
    la sp, _stack_top
    la t0, _bss_start
    la t1, _bss_end
1:  bgeu t0, t1, 2f
    sw zero, 0(t0)
    addi t0, t0, 4
    j 1b
2:  call pkg_main
3:  j 3b
