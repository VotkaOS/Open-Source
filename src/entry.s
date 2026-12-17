.section .entry, "ax"
.global _start
_start:
    cld
    mov $__bss_start, %edi
    mov $__bss_end, %ecx
    sub %edi, %ecx
    xor %eax, %eax
    rep stosb
    call kmain
1:  cli
    hlt
    jmp 1b
