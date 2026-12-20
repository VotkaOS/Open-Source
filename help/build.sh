#!/bin/sh
set -e
CF="-m32 -ffreestanding -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -fcf-protection=none -mno-sse -mno-mmx -nostdlib -O2 -Wall"
as --32 boot.s -o boot.o
ld -m elf_i386 -T boot.ld boot.o -o boot.elf
as --32 entry.s -o entry.o
gcc $CF -c kernel.c -o kernel.o
ld -m elf_i386 -T linker.ld entry.o kernel.o -o kernel.elf
gcc -O2 mkimage.c -o mkimage
./mkimage
