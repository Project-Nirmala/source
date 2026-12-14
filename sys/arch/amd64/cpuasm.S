.section .text

.global outb
outb:
    movw %di, %dx
    movl %esi, %eax
    outb %al, %dx
    ret

.global outw
outw:
    movw %di, %dx
    movl %esi, %eax
    outw %ax, %dx
    ret

.global outl
outl:
    movw %di, %dx
    movl %esi, %eax
    outl %eax, %dx
    ret

.global inb
inb:
    movw %di, %dx
    xorl %eax, %eax
    inb %dx, %al
    ret

.global inw
inw:
    movw %di, %dx
    xorl %eax, %eax
    inw %dx, %ax
    ret

.global inl
inl:
    movw %di, %dx
    inl %dx, %eax
    ret

.global insw
insw:
    movl %edx, %ecx
    movzwl %di, %edx
    movq %rsi, %rdi
    cld
    rep insw
    ret

.global outsw
outsw:
    movl %edx, %ecx
    movzwl %di, %edx
    cld
    rep outsw
    ret

.global cli
cli:
    cli
    ret

.global sti
sti:
    sti
    ret

.global hlt
hlt:
    hlt
    ret

.global cpu_int3
cpu_int3:
    int3
    ret

.global cpu_pause
cpu_pause:
    pause
    ret

.global cpu_mfence
cpu_mfence:
    mfence
    ret

.global cpu_sfence
cpu_sfence:
    sfence
    ret

.global cpu_barrier
cpu_barrier:
    ret

.global rdmsr
rdmsr:
    movl %edi, %ecx
    rdmsr
    shlq $32, %rdx
    movl %eax, %eax
    orq %rdx, %rax
    ret

.global wrmsr
wrmsr:
    movl %edi, %ecx
    movq %rsi, %rax
    movq %rsi, %rdx
    shrq $32, %rdx
    wrmsr
    ret

.global read_cr0
read_cr0:
    movq %cr0, %rax
    ret

.global read_cr2
read_cr2:
    movq %cr2, %rax
    ret

.global read_cr3
read_cr3:
    movq %cr3, %rax
    ret

.global read_cr4
read_cr4:
    movq %cr4, %rax
    ret

.global write_cr0
write_cr0:
    movq %rdi, %cr0
    ret

.global write_cr3
write_cr3:
    movq %rdi, %cr3
    ret

.global write_cr4
write_cr4:
    movq %rdi, %cr4
    ret

.global invlpg
invlpg:
    invlpg (%rdi)
    ret

.global lidt
lidt:
    lidt (%rdi)
    ret

.global ltr
ltr:
    movw %di, %ax
    ltr %ax
    ret

.global fninit
fninit:
    fninit
    ret

.global ldmxcsr
ldmxcsr:
    ldmxcsr (%rdi)
    ret

.global fxsave
fxsave:
    fxsave (%rdi)
    ret

.global fxrstor
fxrstor:
    fxrstor (%rdi)
    ret

.global cpu_rdtsc
cpu_rdtsc:
    rdtsc
    shlq $32, %rdx
    orq %rdx, %rax
    ret

.global cpuid
cpuid:
    pushq %rbx
    movq %rdx, %r8
    movl %edi, %eax
    movl %esi, %ecx
    cpuid
    movl %eax, (%r8)
    movl %ebx, 4(%r8)
    movl %ecx, 8(%r8)
    movl %edx, 12(%r8)
    popq %rbx
    ret

.global cpu_rdrand
cpu_rdrand:
    rdrand %rax
    jc 1f
    xorl %eax, %eax
    ret
1:
    movq %rax, (%rdi)
    movl $1, %eax
    ret
