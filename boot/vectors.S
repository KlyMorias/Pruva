.section .text
.globl cpu_load
cpu_load:
    lgdt (%rdi)
    pushq $0x08
    leaq 1f(%rip),%rax
    pushq %rax
    lretq
1:  mov $0x10,%eax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    xor %eax,%eax
    mov %ax,%fs
    mov %ax,%gs
    lldt %ax
    lidt (%rsi)
    ret
.globl vectors
/* Each 16-byte slot presents vector + error code to a common entry point. */
.balign 16
vectors:
.set vec,0
.rept 256
    .if vec != 8 && vec != 10 && vec != 11 && vec != 12 && vec != 13 && vec != 14 && vec != 17 && vec != 21 && vec != 29 && vec != 30
        pushq $0
    .endif
    pushq $vec
    jmp common
    .balign 16,0x90
    .set vec,vec+1
.endr
common:
    cld
    testb $3,24(%rsp)
    jnz from_user
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %rbx
    mov %rsp,%rbx
    leaq 80(%rsp),%rdi
    andq $-16,%rsp
    call interrupt_entry
    mov %rbx,%rsp
    popq %rbx
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rax
    addq $16,%rsp
    iretq
.section .note.GNU-stack,"",@progbits

/* The user interrupt path always switches to TSS.RSP0. Hardware saved
 * SS:RSP, RFLAGS and CS:RIP there. Copy a complete register image into
 * the selected task, then resume the kernel call made by the scheduler. */
.section .bss
.balign 16
host_fx: .skip 512
host_rsp: .quad 0
host_cr3: .quad 0
active_frame: .quad 0
.section .text
.globl enter_user
enter_user:
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    pushfq
    cli
    movq %rsp,host_rsp(%rip)
    movq %cr3,%rax
    movq %rax,host_cr3(%rip)
    fxsave64 host_fx(%rip)
    movq %rdi,active_frame(%rip)
    movq %rsi,%cr3
    mov $0x1b,%eax
    mov %ax,%ds
    mov %ax,%es
    fxrstor64 176(%rdi)
    movq %rdi,%rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    popq %rdx
    popq %rcx
    popq %rax
    addq $16,%rsp
    iretq
from_user:
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq active_frame(%rip),%rdi
    fxsave64 176(%rdi)
    movq %rsp,%rsi
    movl $22,%ecx
    rep movsq
    movq host_cr3(%rip),%rax
    movq %rax,%cr3
    mov $0x10,%eax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    xor %eax,%eax
    mov %ax,%fs
    mov %ax,%gs
    fxrstor64 host_fx(%rip)
    movq host_rsp(%rip),%rsp
    popfq
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    ret
