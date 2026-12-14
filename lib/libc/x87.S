.text

.globl __x87_sqrt
__x87_sqrt:
    sqrtsd %xmm0, %xmm0
    ret

.globl __x87_fmod
__x87_fmod:
    movsd %xmm0, -8(%rsp)
    movsd %xmm1, -16(%rsp)
    fldl -16(%rsp)
    fldl -8(%rsp)
    1:
    fprem
    fnstsw %ax
    testb $4, %ah
    jnz 1b
    fstp %st(1)
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_log2
__x87_log2:
    movsd %xmm0, -8(%rsp)
    fld1
    fldl -8(%rsp)
    fyl2x
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_exp
__x87_exp:
    movsd %xmm0, -8(%rsp)
    fldl -8(%rsp)
    fldl2e
    fmulp
    fld %st(0)
    frndint
    fxch
    fsub %st(1), %st
    f2xm1
    fld1
    faddp
    fscale
    fstp %st(1)
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_log
__x87_log:
    movsd %xmm0, -8(%rsp)
    fldln2
    fldl -8(%rsp)
    fyl2x
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_log10
__x87_log10:
    movsd %xmm0, -8(%rsp)
    fldlg2
    fldl -8(%rsp)
    fyl2x
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_sin
__x87_sin:
    movsd %xmm0, -8(%rsp)
    fldl -8(%rsp)
    fsin
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_cos
__x87_cos:
    movsd %xmm0, -8(%rsp)
    fldl -8(%rsp)
    fcos
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_tan
__x87_tan:
    movsd %xmm0, -8(%rsp)
    fldl -8(%rsp)
    fptan
    fstp %st(0)
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_pow
__x87_pow:
    movsd %xmm0, -8(%rsp)
    movsd %xmm1, -16(%rsp)
    fldl -8(%rsp)
    fldl -16(%rsp)
    fyl2x
    fld %st(0)
    frndint
    fxch
    fsub %st(1), %st
    f2xm1
    fld1
    faddp
    fscale
    fstp %st(1)
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __x87_atan2
__x87_atan2:
    movsd %xmm0, -8(%rsp)
    movsd %xmm1, -16(%rsp)
    fldl -8(%rsp)
    fldl -16(%rsp)
    fpatan
    fstpl -8(%rsp)
    movsd -8(%rsp), %xmm0
    ret

.globl __fnclex
__fnclex:
    fnclex
    ret

.globl __fnstsw
__fnstsw:
    fnstsw %ax
    ret

.globl __stmxcsr
__stmxcsr:
    stmxcsr -4(%rsp)
    movl -4(%rsp), %eax
    ret

.globl __ldmxcsr
__ldmxcsr:
    movl %edi, -4(%rsp)
    ldmxcsr -4(%rsp)
    ret

.section .note.GNU-stack,"",@progbits
