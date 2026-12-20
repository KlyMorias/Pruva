/* This tiny position-independent block is copied into one physical page
 * explicitly set aside by the loader. Its GDT is read-only, including
 * pre-set accessed bits. APs start one at a time and use the BSP's
 * already protected PML4, never the firmware's page tables. */
.section .rodata
.balign 16
.globl ap_stub,ap_stub_end,ap_page_root,ap_mode,ap_far,ap_gd,ap_gdt,ap_long,ap_target
.code16
ap_stub:
    cli
    cld
    movw %cs,%ax
    movw %ax,%ds
    lgdtl (ap_gd-ap_stub)
    movl $0x620,%eax
    movl %eax,%cr4
    movl (ap_page_root-ap_stub),%eax
    movl %eax,%cr3
    movl $0xc0000080,%ecx
    rdmsr
    orl (ap_mode-ap_stub),%eax
    wrmsr
    movl %cr0,%eax
    andl $0x9ffffff3,%eax
    orl $0x80010023,%eax
    movl %eax,%cr0
    .byte 0x66,0xea
ap_far:
    .long 0
    .word 8
.code64
ap_long:
    mov $0x10,%eax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    xor %eax,%eax
    mov %ax,%fs
    mov %ax,%gs
    fninit
    jmp *ap_target(%rip)
.balign 8
ap_target: .quad 0
ap_page_root: .long 0
ap_mode: .long 0
ap_gd:
    .word 23
    .long 0
.balign 8
ap_gdt:
    .quad 0,0x00af9b000000ffff,0x00cf93000000ffff
ap_stub_end:

.section .text
.globl ap_arrive
ap_arrive:
    movq ap_stack_top(%rip),%rsp
    xorq %rbp,%rbp
    call worker_entry
1:
    cli
    hlt
    jmp 1b
.section .note.GNU-stack,"",@progbits
