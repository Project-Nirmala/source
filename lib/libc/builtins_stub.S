#ifdef __NIRCC__
.text

.weak __builtin_bswap16
__builtin_bswap16:
    jmp nir_bswap16@PLT

.weak __builtin_bswap32
__builtin_bswap32:
    jmp nir_bswap32@PLT

.weak __builtin_bswap64
__builtin_bswap64:
    jmp nir_bswap64@PLT

.weak __builtin_expect
__builtin_expect:
    jmp nir_expect@PLT

.weak __builtin_strlen
__builtin_strlen:
    jmp nir_strlen@PLT

.weak __builtin_clz
__builtin_clz:
    jmp nir_clz@PLT

.weak __builtin_clzl
__builtin_clzl:
    jmp nir_clzl@PLT

.weak __builtin_clzll
__builtin_clzll:
    jmp nir_clzll@PLT

.weak __builtin_ctz
__builtin_ctz:
    jmp nir_ctz@PLT

.weak __builtin_ctzl
__builtin_ctzl:
    jmp nir_ctzl@PLT

.weak __builtin_ctzll
__builtin_ctzll:
    jmp nir_ctzll@PLT

.weak __builtin_popcount
__builtin_popcount:
    jmp nir_popcount@PLT

.weak __builtin_popcountl
__builtin_popcountl:
    jmp nir_popcountl@PLT

.weak __builtin_huge_val
__builtin_huge_val:
    jmp nir_huge_val@PLT

.weak __builtin_inf
__builtin_inf:
    jmp nir_inf@PLT

.weak __builtin_isnan
__builtin_isnan:
    jmp nir_isnan@PLT

.weak __builtin_isinf
__builtin_isinf:
    jmp nir_isinf@PLT

.weak __builtin_isfinite
__builtin_isfinite:
    jmp nir_isfinite@PLT

.weak __builtin_fabs
__builtin_fabs:
    jmp nir_fabs@PLT

.weak __builtin_memcpy
__builtin_memcpy:
    jmp nir_memcpy@PLT

.weak __builtin_memmove
__builtin_memmove:
    jmp nir_memmove@PLT

.weak __builtin_memset
__builtin_memset:
    jmp nir_memset@PLT

.weak __builtin_memcmp
__builtin_memcmp:
    jmp nir_memcmp@PLT

.weak __builtin_strcmp
__builtin_strcmp:
    jmp nir_strcmp@PLT

.weak __builtin_strncmp
__builtin_strncmp:
    jmp nir_strncmp@PLT

.weak __builtin_strcpy
__builtin_strcpy:
    jmp nir_strcpy@PLT

.weak __builtin_abs
__builtin_abs:
    jmp nir_abs@PLT

.weak __builtin_nan
__builtin_nan:
    movabsq $0x7ff8000000000000, %rax
    movq %rax, %xmm0
    ret

.weak __builtin_nanf
__builtin_nanf:
    movl $0x7fc00000, %eax
    movd %eax, %xmm0
    ret

.weak __builtin_inff
__builtin_inff:
    movl $0x7f800000, %eax
    movd %eax, %xmm0
    ret
#endif

.section .note.GNU-stack,"",@progbits
