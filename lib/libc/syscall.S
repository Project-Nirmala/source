.text

.globl __syscall6
__syscall6:
    movq %rdi, %rax
    movq %rsi, %rdi
    movq %rdx, %rsi
    movq %rcx, %rdx
    movq %r8, %r10
    movq %r9, %r8
    movq 8(%rsp), %r9
    syscall
    ret

.globl __sigreturn_tramp
__sigreturn_tramp:
    movl $15, %eax
    syscall

.section .note.GNU-stack,"",@progbits
