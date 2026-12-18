#!/bin/sh
# Start VotkaOS in QEMU with a serial port for 'vk install' (then run: python3 tools/vkbridge.py)
# First run: boots the CD and installs onto disk.img; later runs boot from disk.img.
cd "$(dirname "$0")/.."
[ -f disk.img ] || qemu-img create -f raw disk.img 64M >/dev/null
exec qemu-system-i386 -cdrom votkaos.iso -hda disk.img -boot order=dc -m 64 \
     -serial tcp:127.0.0.1:4555,server=on,wait=off "$@"
