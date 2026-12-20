ENTRY(_start)
SECTIONS {
    . = 0x10000;
    .text   : { *(.entry) *(.text*) }
    .rodata : { *(.rodata*) }
    .data   : { *(.data*) }
    . = 0x100000;
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) __bss_end = .; }
}
