#!/bin/sh
# Start VotkaOS in QEMU with networking (QEMU gives it an Intel e1000 card on a NAT network by itself).
# First run: boots the CD and installs onto disk.img; later runs boot from disk.img.
cd "$(dirname "$0")/.."
[ -f disk.img ] || qemu-img create -f raw disk.img 64M >/dev/null
exec qemu-system-i386 -cdrom votkaos.iso -hda disk.img -boot order=dc -m 64 \
     -netdev user,id=n0 -device e1000,netdev=n0 "$@"
