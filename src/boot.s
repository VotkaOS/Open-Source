# VotkaOS boot sector (our own bootloader, no GRUB)
.code16
.section .text
.global _start
_start:
    cli
    xor %ax, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    mov $0x7C00, %sp
    ljmp $0, $next
next:
    sti
    cld
    mov %dl, drive
    mov $8, %ah               # disk geometry
    int $0x13
    jc disk_err
    and $0x3F, %cl
    mov %cl, spt
    inc %dh
    mov %dh, heads
    mov $1, %si               # LBA
    mov $0x1000, %bp          # load segment
load:
    cmp ksect, %si
    ja loaded
    mov %si, %ax
    xor %dx, %dx
    movzbw spt, %bx
    div %bx
    mov %dl, %cl
    inc %cl                   # sector
    xor %dx, %dx
    movzbw heads, %bx
    div %bx
    mov %al, %ch              # cylinder
    mov %dl, %dh              # head
    mov drive, %dl
    mov %bp, %es
    xor %bx, %bx
    mov $0x0201, %ax
    int $0x13
    jc disk_err
    add $0x20, %bp
    inc %si
    jmp load
loaded:
    mov $0x2401, %ax          # A20
    int $0x15
    in $0x92, %al
    or $2, %al
    and $0xFE, %al
    out %al, $0x92
    mov $3, %ax               # 80x25 text
    int $0x10
    cli
    lgdt gdtr
    mov %cr0, %eax
    or $1, %eax
    mov %eax, %cr0
    ljmp $8, $pm
disk_err:
    mov $msg, %si
1:  lodsb
    test %al, %al
    jz 2f
    mov $0x0E, %ah
    int $0x10
    jmp 1b
2:  hlt
    jmp 2b
.code32
pm:
    mov $16, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    mov $0x90000, %esp
    mov $0x10000, %eax
    jmp *%eax
msg:   .asciz "VotkaOS: disk error"
drive: .byte 0
spt:   .byte 0
heads: .byte 0
.align 8
gdt:
    .quad 0
    .quad 0x00CF9A000000FFFF
    .quad 0x00CF92000000FFFF
gdtr:
    .word 23
    .long gdt
.org 508
ksect: .word 0                # filled by mkimage
.word 0xAA55
