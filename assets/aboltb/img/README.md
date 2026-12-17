My open project<br>
I’m ABolTB
<br>
<h1>Open Project 0.1.0</h1>

## VotkaOS

A small standalone operating system written in C and x86 assembly, with its own bootloader, shell and in-memory file system.

## First user experience

<p align="center">
  <img src="Screenshot%202026-12-17%20044246.png" alt="First user experience in VotkaOS" width="720">
</p>

## What’s new in VotkaOS 0.2

### Boot and build
- Own bootloader. GRUB, Ubuntu and WSL are no longer needed.
- Ready-to-boot `votkaos.iso` (CD) and `votkaos.img` (floppy).
- `build.bat` builds on Windows with the portable Zig compiler, downloaded on first run if Zig is not installed.

### Shell
- Tab completion for commands, files and folders.
- Command history with the Up and Down arrows.
- Grey suggestions from history, accepted with the Right arrow.
- Pipes `|`, redirection `>` and `>>`, command chaining `;` and quoted text.
- Line editing with Left, Right, Home, End, Delete and Ctrl shortcuts.

### Commands

| Group | Commands |
|---|---|
| Files | `ls` `cd` `pwd` `mkdir` `rmdir` `touch` `rm` `cp` `mv` `cat` `write` `find` `tree` `stat` `chmod` `du` `df` |
| Text | `echo` `grep` `head` `tail` `sort` `uniq` `wc` `nl` `rev` `tac` `hexdump` |
| System | `help` `man` `history` `clear` `date` `cal` `uptime` `uname` `whoami` `hostname` `free` `which` `type` `seq` `sleep` |
| Power | `reboot` `poweroff` `shutdown` `halt` |
| Editor | `nano` (Ctrl+S to save, Ctrl+X to exit) |

## Run

- **VMware / VirtualBox:** create a BIOS (not UEFI) virtual machine and attach `votkaos.iso` as a CD.
- **QEMU:** run `run.bat`.

## Known limitations
- Files are kept in RAM and are lost on shutdown.
- Commands are simplified versions of their Linux counterparts.
- `poweroff` only halts the system on VMware.
