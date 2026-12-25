.section .text.start
.global _start
_start:
    xorl %ebp, %ebp
    movq (%rsp), %rdi
    leaq 8(%rsp), %rsi
    leaq 16(%rsp,%rdi,8), %rdx
    movq %rdx, environ(%rip)
    movq 8(%rsp), %rax
    movq %rax, __argv0(%rip)
    andq $-16, %rsp
    pushq %rdi
    pushq %rsi
    pushq %rdx
    pushq %rdx
    call __init_progname
    popq %rdx
    popq %rdx
    popq %rsi
    popq %rdi
    call main
    movl %eax, %edi
    call exit
    ud2

.section .note.GNU-stack,"",@progbits
