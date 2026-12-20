OUTPUT_FORMAT("elf64-x86-64")
ENTRY(pruva_main)
PHDRS {
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}
SECTIONS {
    __base = 0x400000000000;
    . = __base;
    .text : {
        LONG(0x31415650); LONG(1); LONG(pruva_main-__base); LONG(__end-__base);
        *(.text .text.*) *(.rodata .rodata.*)
    } :text
    ASSERT(. <= __base + 0x40000, "read-only app section exceeds 256 KiB")
    . = __base + 0x40000;
    .data : { *(.data .data.*) *(.got .got.*) } :data
    .bss (NOLOAD) : { *(.bss .bss.* COMMON) } :data
    __end = .;
    ASSERT(__end <= __base + 0xa0000, "app data exceeds 384 KiB")
    /DISCARD/ : { *(.comment .note.* .eh_frame* .gnu.* .hash .dynsym .dynstr) }
}
