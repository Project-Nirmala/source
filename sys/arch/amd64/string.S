.section .text

.global memset
memset:
    cld
    movq %rdi, %r8
    movzbl %sil, %eax
    movabsq $0x0101010101010101, %rcx
    imulq %rcx, %rax
    movq %rdx, %rcx
    shrq $3, %rcx
    rep stosq
    movq %rdx, %rcx
    andq $7, %rcx
    rep stosb
    movq %r8, %rax
    ret

.global memcpy
memcpy:
    cld
    movq %rdi, %rax
    movq %rdx, %rcx
    shrq $3, %rcx
    rep movsq
    movq %rdx, %rcx
    andq $7, %rcx
    rep movsb
    ret

.global memmove
memmove:
    movq %rdi, %rax
    cmpq %rsi, %rdi
    jbe 3f
    leaq (%rsi,%rdx), %rcx
    cmpq %rcx, %rdi
    jae 3f
    movq %rdx, %rcx
1:
    cmpq $8, %rcx
    jb 2f
    subq $8, %rcx
    movq (%rsi,%rcx), %r8
    movq %r8, (%rdi,%rcx)
    jmp 1b
2:
    testq %rcx, %rcx
    jz 4f
    decq %rcx
    movb (%rsi,%rcx), %r8b
    movb %r8b, (%rdi,%rcx)
    jmp 2b
3:
    cld
    movq %rdx, %rcx
    shrq $3, %rcx
    rep movsq
    movq %rdx, %rcx
    andq $7, %rcx
    rep movsb
4:
    ret
