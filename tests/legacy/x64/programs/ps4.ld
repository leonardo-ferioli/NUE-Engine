/* Where the parts of a PlayStation 4 program go, so that make_title.cpp can hand them to the image writer as they are: three segments, each at a fixed place,
   the zeros behind the third, and out of the way what only an ordinary system's loader reads. The numbers are make_title.cpp's too. */
SECTIONS
{
    . = 0x40;
    .text : { *(.text .text.*) }
    .plt : { *(.plt) *(.plt.got) *(.iplt) }
    .rodata : { *(.rodata .rodata.*) }
    .gcc_except_table : { *(.gcc_except_table .gcc_except_table.*) }
    .eh_frame : { *(.eh_frame) }
    .eh_frame_hdr : { PROVIDE_HIDDEN(frame_table = .); *(.eh_frame_hdr) }
    ASSERT(. <= 0x60000, "the code does not fit")

    . = 0x60000;
    .data.rel.ro : { *(.data.rel.ro .data.rel.ro.*) }
    .got : { *(.got) *(.got.plt) }
    ASSERT(. <= 0x70000, "the data that is only relocated does not fit")

    . = 0x80000;
    .data : { *(.data .data.*) }
    ASSERT(. <= 0x90000, "the data does not fit")
    . = 0x90000;
    .bss : { *(.bss .bss.*) *(COMMON) }

    . = 0x1000000;
    .dynsym : { *(.dynsym) }
    .hash : { *(.hash) }
    .dynstr : { *(.dynstr) }
    .rela.dyn : { *(.rela.dyn) }
    .rela.plt : { *(.rela.plt) }
    .dynamic : { *(.dynamic) }
    /DISCARD/ : { *(.comment) *(.note .note.*) *(.gnu.version*) }
}
