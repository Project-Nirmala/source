.text
.globl setjmp
setjmp:
movq %rbx, 0(%rdi)
movq %rbp, 8(%rdi)
movq %r12, 16(%rdi)
movq %r13, 24(%rdi)
movq %r14, 32(%rdi)
movq %r15, 40(%rdi)
leaq 8(%rsp), %rdx
movq %rdx, 48(%rdi)
movq (%rsp), %rdx
movq %rdx, 56(%rdi)
xorl %eax, %eax
ret
/* must not have its own frame: setjmp has to record our caller's */
.globl sigsetjmp
sigsetjmp:
movslq %esi, %rax
movq %rax, 64(%rdi)
testl %esi, %esi
jz setjmp
pushq %rdi
leaq 72(%rdi), %rdx
xorl %esi, %esi
xorl %edi, %edi
call sigprocmask
popq %rdi
xorl %esi, %esi
jmp setjmp
.globl longjmp
longjmp:
movl %esi, %eax
testl %eax, %eax
jnz 1f
movl $1, %eax
1:
movq 0(%rdi), %rbx
movq 8(%rdi), %rbp
movq 16(%rdi), %r12
movq 24(%rdi), %r13
movq 32(%rdi), %r14
movq 40(%rdi), %r15
movq 48(%rdi), %rsp
jmp *56(%rdi)

.section .note.GNU-stack,"",@progbits
