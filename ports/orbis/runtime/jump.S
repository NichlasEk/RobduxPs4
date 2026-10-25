.text
.globl cordial_guest_setjmp
.type cordial_guest_setjmp,@function
cordial_guest_setjmp:
    movl $1,%esi
    jmp cordial_guest_sigsetjmp
.size cordial_guest_setjmp,.-cordial_guest_setjmp
.globl cordial_guest__setjmp
.type cordial_guest__setjmp,@function
cordial_guest__setjmp:
    xorl %esi,%esi
    jmp cordial_guest_sigsetjmp
.size cordial_guest__setjmp,.-cordial_guest__setjmp
.globl cordial_guest_sigsetjmp
.type cordial_guest_sigsetjmp,@function
cordial_guest_sigsetjmp:
    movq %rbx,0(%rdi)
    movq %rbp,8(%rdi)
    movq %r12,16(%rdi)
    movq %r13,24(%rdi)
    movq %r14,32(%rdi)
    movq %r15,40(%rdi)
    leaq 8(%rsp),%rax
    movq %rax,48(%rdi)
    movq (%rsp),%rax
    movq %rax,56(%rdi)
    pushq %rdi
    call cordial_jump_save_mask@PLT
    popq %rdi
    xorl %eax,%eax
    ret
.size cordial_guest_sigsetjmp,.-cordial_guest_sigsetjmp
.globl cordial_guest_longjmp
.type cordial_guest_longjmp,@function
cordial_guest_longjmp:
    pushq %rdi
    pushq %rsi
    subq $8,%rsp
    call cordial_jump_restore_mask@PLT
    addq $8,%rsp
    popq %rsi
    popq %rdi
    movl %esi,%eax
    testl %eax,%eax
    jne 1f
    incl %eax
1:
    movq 0(%rdi),%rbx
    movq 8(%rdi),%rbp
    movq 16(%rdi),%r12
    movq 24(%rdi),%r13
    movq 32(%rdi),%r14
    movq 40(%rdi),%r15
    movq 48(%rdi),%rsp
    jmp *56(%rdi)
.size cordial_guest_longjmp,.-cordial_guest_longjmp
.section .note.GNU-stack,"",@progbits
