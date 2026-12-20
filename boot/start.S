/* The kernel is a flat position-independent image. Only R_X86_64_RELATIVE
 * entries are emitted. There is no runtime dynamic linker. */
.section .boot,"ax"
.globl _start
_start:
    cli
    cld
    lea _start(%rip),%rbx
    lea 0x4ffff0(%rbx),%rsp
    mov %rdi,%r12
    xor %eax,%eax
    mov %rax,%rbp
    lea __bss_start(%rip),%rdi
    lea __bss_end(%rip),%rcx
    sub %rdi,%rcx
    rep stosb
    lea __rela_start(%rip),%rsi
    lea __rela_end(%rip),%rcx
1:
    cmp %rcx,%rsi
    jae 2f
    cmpl $8,8(%rsi)
    jne 3f
    mov (%rsi),%rdi
    mov 16(%rsi),%rdx
    add %rbx,%rdx
    mov %rdx,(%rdi,%rbx)
    add $24,%rsi
    jmp 1b
2:
    mov %cr0,%rax
    and $-13,%rax
    or $2,%rax
    mov %rax,%cr0
    mov %cr4,%rax
    or $1536,%rax
    mov %rax,%cr4
    fninit
    mov %r12,%rdi
    call kmain
3:  cli
    hlt
    jmp 3b
.section .note.GNU-stack,"",@progbits
