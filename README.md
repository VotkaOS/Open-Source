<div align="center">

# VotkaOS

**A tiny operating system built from scratch in C and x86 assembly.**<br>
Own bootloader · own shell · no GRUB · no Linux underneath

![Version](https://img.shields.io/badge/version-0.3-brightgreen)
![Arch](https://img.shields.io/badge/arch-i386%20(BIOS)-blue)
![Language](https://img.shields.io/badge/language-C%20%2B%20ASM-orange)
[![License](https://img.shields.io/badge/license-GPL--3.0-lightgrey)](LICENSE)

<img src="assets/aboltb/img/Screenshot%202026-12-17%20093149.png" alt="VotkaOS 0.3 shell after first-boot setup" width="720">

</div>

## What’s new in VotkaOS 0.3

- Installs itself on an empty IDE hard disk, and saves files automatically.
- First-boot setup: user name, computer name, password and time zone.
- New commands: `install`, `sync`, `passwd`, `timezone`.

## Features

- **Own bootloader** that loads the kernel straight from disk.
- **Installs to a hard disk:** system, settings and files all live on the drive.
- **Auto-save** after every command and on `Ctrl+S` in `nano`.
- **First-boot setup:** user name, computer name, password and time zone.
- **Linux-like shell** with pipes `|`, redirection `>` `>>`, chaining `;` and quotes.
- **Tab completion**, command history and grey suggestions.
- **File system** with files and folders.
- **Built-in editor:** `nano`.

## Quick start

Download [`src/votkaos.img`](src/votkaos.img), then create an empty virtual disk and boot with [QEMU](https://www.qemu.org/download/):

```sh
qemu-img create -f raw hd.img 32M
qemu-system-i386 -drive format=raw,file=votkaos.img,if=floppy -drive format=raw,file=hd.img,if=ide -boot a
```

After setup, VotkaOS installs itself on the empty disk. From then on, boot from the disk alone:

```sh
qemu-system-i386 -drive format=raw,file=hd.img,if=ide
```

In **VirtualBox** or **VMware**, create a **BIOS** (not UEFI) virtual machine with an **IDE** hard disk, and boot `votkaos.iso` (created by the build) as a CD. Remove it after installation.

> [!WARNING]
> Installing erases the target disk. If the disk is not empty, VotkaOS asks you to type `ERASE` first.

Type `help` to list the commands and `man NAME` for details.

## Commands

| Group | Commands |
|---|---|
| Files | `ls` `cd` `pwd` `mkdir` `rmdir` `touch` `rm` `cp` `mv` `cat` `write` `find` `tree` `stat` `chmod` `du` `df` |
| Text | `echo` `grep` `head` `tail` `sort` `uniq` `wc` `nl` `rev` `tac` `hexdump` |
| System | `help` `man` `history` `clear` `date` `cal` `uptime` `uname` `whoami` `hostname` `free` `which` `type` `seq` `sleep` |
| Setup and disk | `install` `sync` `passwd` `timezone` |
| Power | `reboot` `poweroff` `shutdown` `halt` |
| Editor | `nano` |

## Keyboard

| Key | Action |
|---|---|
| `Tab` | Complete a command or file name (press twice to list matches) |
| `↑` `↓` | Previous and next command |
| `→` | Accept the grey suggestion |
| `Ctrl+C` / `Ctrl+L` | Cancel the line / clear the screen |
| `Ctrl+S` / `Ctrl+X` | Save / exit in `nano` |

## Build from source

1. Copy `build.bat` from the `help` folder into the `src` folder.
2. In `src`, double-click `build.bat`.

It uses the portable [Zig](https://ziglang.org) compiler (downloaded on first run if needed) and creates `votkaos.img` and `votkaos.iso` inside `src`.

## Project layout

| File | Purpose |
|---|---|
| `src/kernel.c` | Kernel, shell, commands, file system, disk driver and setup |
| `src/boot.s`, `src/boot.ld` | Bootloader |
| `src/entry.s`, `src/linker.ld` | Kernel entry point and memory layout |
| `src/mkimage.c` | Creates the bootable images |

## Limitations

- Only IDE/ATA disks (primary master) are supported: no AHCI, NVMe or USB.
- Up to 128 files and folders, 4 KB per file.
- The password only protects login. Files are not encrypted.
- No automatic daylight saving time.
- Tested in QEMU only.
- Commands are simplified versions of their Linux counterparts.
- `poweroff` only halts the system on VMware.

## Authors

- **Kernel:** [BenyVK](https://github.com/BenyVK)
- **System:** [AbolTB](https://github.com/AbolTB)

## License

[GNU GPL v3.0](LICENSE)
