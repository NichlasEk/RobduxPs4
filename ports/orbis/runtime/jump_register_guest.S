.text
.globl cordial_jump_register_test
.type cordial_jump_register_test,@function
cordial_jump_register_test:
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $104,%rsp
    movabsq $0x1111111122222222,%rbx
    movabsq $0x3333333344444444,%rbp
    movabsq $0x5555555566666666,%r12
    movabsq $0x7777777788888888,%r13
    movabsq $0x99999999aaaaaaaa,%r14
    movabsq $0xbbbbbbbbcccccccc,%r15
    movq %rsp,%rdi
    call setjmp@PLT
    testl %eax,%eax
    jne 1f
    xorq %rbx,%rbx
    xorq %rbp,%rbp
    xorq %r12,%r12
    xorq %r13,%r13
    xorq %r14,%r14
    xorq %r15,%r15
    movq %rsp,%rdi
    movl $1,%esi
    call longjmp@PLT
1:
.macro check reg,value
    movabsq $\value,%r10
    cmpq %r10,\reg
    jne 2f
.endm
    check %rbx,0x1111111122222222
    check %rbp,0x3333333344444444
    check %r12,0x5555555566666666
    check %r13,0x7777777788888888
    check %r14,0x99999999aaaaaaaa
    check %r15,0xbbbbbbbbcccccccc
    xorl %eax,%eax
    jmp 3f
2:
    movl $1,%eax
3:
    addq $104,%rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    ret
.size cordial_jump_register_test,.-cordial_jump_register_test
.section .note.GNU-stack,"",@progbits
