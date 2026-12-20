OUTPUT_FORMAT("elf64-x86-64")
ENTRY(_start)
PHDRS {
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
    dyn PT_DYNAMIC FLAGS(6);
}
SECTIONS {
    . = 0;
    .text : { KEEP(*(.boot)) *(.text .text.*) } :text
    . = ALIGN(4096);
    __text_end = .;
    .rodata : { *(.rodata .rodata.*) } :text
    .rela.dyn : { __rela_start = .; *(.rela.dyn) *(.rela.*) __rela_end = .; } :text
    . = ALIGN(4096);
    __readonly_end = .;
    .data : { *(.data .data.*) *(.got .got.*) } :data
    .dynamic : { *(.dynamic) } :data :dyn
    .bss (NOLOAD) : { __bss_start = .; *(.bss .bss.* COMMON) __bss_end = .; } :data
    /DISCARD/ : { *(.comment .note.* .eh_frame* .gnu.* .hash .dynsym .dynstr) }
    ASSERT(__bss_end < 0x400000, "kernel extends into stack")
}
