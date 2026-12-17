<div align="center">

# VotkaOS

**A tiny operating system built from scratch in C and x86 assembly.**<br>
Own bootloader · own shell · no GRUB · no Linux underneath

![Version](https://img.shields.io/badge/version-0.2-brightgreen)
![Arch](https://img.shields.io/badge/arch-i386%20(BIOS)-blue)
![Language](https://img.shields.io/badge/language-C%20%2B%20ASM-orange)
[![License](https://img.shields.io/badge/license-GPL--3.0-lightgrey)](LICENSE)

<img src="assets/aboltb/img/Screenshot%202026-12-17%20044246.png" alt="VotkaOS shell running cat readme.txt" width="720">

</div>

## Features

- **Own bootloader** that loads the kernel straight from disk.
- **Linux-like shell** with pipes `|`, redirection `>` `>>`, chaining `;` and quotes.
- **Tab completion**, command history and grey suggestions.
- **In-memory file system** with files and folders.
- **Built-in editor:** `nano`.

## Quick start

Download [`src/votkaos.img`](src/votkaos.img), then run it with [QEMU](https://www.qemu.org/download/):

```sh
qemu-system-i386 -drive format=raw,file=votkaos.img,if=floppy -boot a -rtc base=localtime
```

In VMware or VirtualBox, attach the image as a **floppy** in a **BIOS** (not UEFI) virtual machine.

Type `help` to list the commands and `man NAME` for details.

## Commands

| Group | Commands |
|---|---|
| Files | `ls` `cd` `pwd` `mkdir` `rmdir` `touch` `rm` `cp` `mv` `cat` `write` `find` `tree` `stat` `chmod` `du` `df` |
| Text | `echo` `grep` `head` `tail` `sort` `uniq` `wc` `nl` `rev` `tac` `hexdump` |
| System | `help` `man` `history` `clear` `date` `cal` `uptime` `uname` `whoami` `hostname` `free` `which` `type` `seq` `sleep` |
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
| `src/kernel.c` | Kernel, shell, commands and file system |
| `src/boot.s`, `src/boot.ld` | Bootloader |
| `src/entry.s`, `src/linker.ld` | Kernel entry point and memory layout |
| `src/mkimage.c` | Creates the bootable images |

## Limitations

- Files are kept in RAM and are lost on shutdown.
- Commands are simplified versions of their Linux counterparts.
- `poweroff` only halts the system on VMware.

## Authors

- **Kernel:** [BenyVK](https://github.com/BenyVK)
- **System:** [AbolTB](https://github.com/AbolTB)

## License

[GNU GPL v3.0](LICENSE)
