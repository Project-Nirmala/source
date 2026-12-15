.section .text

/*
 * Entry point for application processors, jumped to by the bootloader with
 * the address of our struct limine_mp_info in %rdi, interrupts off, on the
 * bootloader's page tables and stack. extra_argument (offset 24) holds the
 * struct cpu we prepared for this CPU; its boot_stack_top is at offset 32.
 *
 * EFER.NXE must be on before we load the kernel page tables: they contain
 * NX mappings and would raise reserved-bit faults otherwise.
 */
.global ap_entry
ap_entry:
    movl $0xC0000080, %ecx
    rdmsr
    orl $0x801, %eax
    wrmsr
    movq kernel_pml4(%rip), %rax
    movq %rax, %cr3
    movq 24(%rdi), %rdi
    movq 32(%rdi), %rsp
    xorl %ebp, %ebp
    call ap_main
1:  hlt
    jmp 1b
