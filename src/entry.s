.section .entry, "ax"
.global _start
_start:
    cld
    movzwl 0x7DFC, %ecx           # keep a clean copy of the kernel for 'install'
    shl $7, %ecx
    mov $0x10000, %esi
    mov $0x400000, %edi
    rep movsl
    mov $__bss_start, %edi
    mov $__bss_end, %ecx
    sub %edi, %ecx
    xor %eax, %eax
    rep stosb
    call kmain
1:  cli
    hlt
    jmp 1b

.global bootsec
.set bootsec, 0x7C00
