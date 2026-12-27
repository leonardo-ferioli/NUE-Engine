/* Code and constants together, as in a cartridge, where nothing says which is which; variables in the console's fast memory. */
ENTRY(run)
SECTIONS
{
    .text 0x08000000 : { *(.text*) *(.rodata*) *(.data.rel.ro*) }
    .data 0x03000000 : { *(.data*) }
    .bss : { *(.bss*) *(COMMON) }
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
