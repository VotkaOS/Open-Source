<div align="center">

# VotkaOS

**A tiny operating system built from scratch in C and x86 assembly.**<br>
Own bootloader · own shell · no GRUB · no Linux underneath

![Version](https://img.shields.io/badge/version-0.6.0-brightgreen)
![Arch](https://img.shields.io/badge/arch-i386%20(BIOS)-blue)
![Language](https://img.shields.io/badge/language-C%20%2B%20ASM-orange)
[![License](https://img.shields.io/badge/license-GPL--3.0-lightgrey)](LICENSE)

<img src="assets/benyvk/img/Screenshot 2026-12-17 145658.png" alt="VotkaOS graphical chess" width="420"> <img src="assets/benyvk/img/Screenshot 2026-12-17 143405.png" alt="VotkaOS VK snake game" width="420">

</div>

## What’s new in VotkaOS 0.6.0

- **VotkaOS is online:** it has its own internet stack now (IP and TCP), with no other OS and no helper program. It connects by itself the first time you use the network.
- **Drivers and protocols:** Intel e1000 (QEMU, VirtualBox, VMware) and Realtek RTL8139 cards, ARP, IPv4, ICMP, UDP, DHCP, DNS, TCP and an HTTP/1.1 client.
- **New commands:** `ifconfig`, `ping`, `nslookup`, `wget`, `curl`.
- **`vk` downloads on its own:** the serial bridge (`vkbridge.py`) is gone. `vk mirror` sets an `http://` copy of the libs list (see [Libraries](#libraries-vk)).
- **Safer plugins:** running a plugin no longer overwrites kernel memory.

<details>
<summary>Earlier: VotkaOS 0.5.2</summary>

- **Library manager `vk`:** install small plugins (`.vkl` files) with `vk install NAME`. See [Libraries](#libraries-vk).
- **First library:** `ascii` prints text as big ASCII letters.
- **Version:** the system, `uname -a`, `neofetch` and the welcome line now report 0.5.2.

</details>

<details>
<summary>Earlier: VotkaOS 0.4.1</summary>

- **Games:** an endless VK snake and graphical chess.
- **New commands:** `snake`, `chess`, `calc`, `color`, `neofetch`.
- **Easier time setup:** pick the correct time instead of answering a UTC question. `timezone clock` fixes a wrong one.
- **Cleaner source:** the single `kernel.c` is now split into folders.

</details>

## Games

`help` lists the games first.

### `snake`

The snake eats VKs. Edges wrap around, the speed rises every 5 VKs, and a golden VK sometimes appears. The menu sets speed, walls, VK count, rocks and skin. The best score is kept in `~/.snake`.

| Key | Action |
|---|---|
| Arrows / `WASD` | Move |
| `P` or `Space` | Pause |
| `+` / `-` | Change speed |
| `R` / `M` / `Q` | Restart / menu / quit |

### `chess`

VGA graphics (320×200). Play White or Black against the computer (Easy, Medium, Hard), or two players on one keyboard. Includes castling, en passant, promotion, checkmate and the draw rules.

| Key | Action |
|---|---|
| Arrows + `Enter` | Select a piece and move it |
| `U` / `N` / `Q` | Undo / new game / quit |

## Features

- **Own bootloader** that loads the kernel straight from disk.
- **Installs to a hard disk:** system, settings and files all live on the drive.
- **Auto-save** after every command and on `Ctrl+S` in `nano`.
- **First-boot setup:** user name, computer name, password and time zone.
- **Linux-like shell** with pipes `|`, redirection `>` `>>`, chaining `;` and quotes.
- **Tab completion**, command history and grey suggestions.
- **File system** with files and folders.
- **Built-in editor:** `nano`.
- **Built-in games:** `snake` and `chess`.
- **Library manager:** `vk` installs plugins from the [libs](https://github.com/VotkaOS/libs) list or from any link.
- **Internet:** own IP/TCP stack with DHCP, DNS and an HTTP client (`ifconfig`, `ping`, `nslookup`, `wget`, `curl`).

## Quick start

Download `votkaos.img` from the [latest release](https://github.com/VotkaOS/Open-Source/releases/latest), then create an empty virtual disk and boot with [QEMU](https://www.qemu.org/download/):

```sh
qemu-img create -f raw hd.img 32M
qemu-system-i386 -drive format=raw,file=votkaos.img,if=floppy -drive format=raw,file=hd.img,if=ide -boot a
```

After setup, VotkaOS installs itself on the empty disk. From then on, boot from the disk alone:

```sh
qemu-system-i386 -drive format=raw,file=hd.img,if=ide
```

In **VirtualBox** or **VMware**, create a **BIOS** (not UEFI) virtual machine with an **IDE** hard disk, and boot `votkaos.iso` (created by the build) as a CD. Remove it after installation. For the network use a **NAT** adapter of type *Intel PRO/1000 (e1000)*.

> [!WARNING]
> Installing erases the target disk. If the disk is not empty, VotkaOS asks you to type `ERASE` first.

Type `help` to list the commands and `man NAME` for details.

## Libraries (`vk`)

`vk` is the library (plugin) manager. Approved libraries are listed in [VotkaOS/libs](https://github.com/VotkaOS/libs).

```
vk list                      approved libraries, versions and status
vk info NAME                 details of one library
vk install NAME              download and install an approved library
vk install NAME -l LINK      install from any link (not approved, asks YES)
vk update                    update every installed approved library
vk installed                 what is installed
vk remove NAME               uninstall
NAME [ARGS]                  run an installed library (or: vk run NAME)
```

`vk` downloads with VotkaOS’s own network, there is nothing to start on the host. VotkaOS has no TLS yet and GitHub only serves `https://`, so `vk` reads the list from an `http://` copy (a *mirror*) that you set once: `vk mirror http://HOST/PATH/`. [`src/tools/vkmirror.py`](src/tools/vkmirror.py) (any computer) and [`src/tools/vkmirror.php`](src/tools/vkmirror.php) (any PHP web host) provide one, details in [`src/tools/README.md`](src/tools/README.md). Example:

```
vk install ascii
ascii hello
```

Want to write your own library? Use [SDK-Libs](https://github.com/VotkaOS/SDK-Libs).

## Commands

| Group | Commands |
|---|---|
| Games | `snake` `chess` |
| Files | `ls` `cd` `pwd` `mkdir` `rmdir` `touch` `rm` `cp` `mv` `cat` `write` `find` `tree` `stat` `chmod` `du` `df` |
| Text | `echo` `grep` `head` `tail` `sort` `uniq` `wc` `nl` `rev` `tac` `hexdump` |
| System | `help` `man` `history` `clear` `date` `cal` `uptime` `uname` `whoami` `hostname` `free` `which` `type` `seq` `sleep` `calc` `color` `neofetch` |
| Setup and disk | `install` `sync` `passwd` `timezone` |
| Power | `reboot` `poweroff` `shutdown` `halt` |
| Editor | `nano` |
| Network | `ifconfig` `ping` `nslookup` `wget` `curl` |
| Libraries | `vk` |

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

It uses the portable [Zig](https://ziglang.org) compiler (downloaded on first run if needed) and creates `votkaos.img` and `votkaos.iso` inside `src`. Compiler warnings from `snake.c` and `keyboard.c` are expected.

To try it quickly on Windows, copy `help/run.bat` into `src` and double-click it. It boots without a hard disk, so files are lost when you close it.

## Updating an installed system

Boot the new `votkaos.img` or `votkaos.iso` with your existing hard disk attached, then run `install`. Your files are kept.

## Project layout

| Path (in `src/`) | Purpose |
|---|---|
| `kernel.c` | Includes all the parts below |
| `Games/` | Snake, chess engine and chess screen |
| `drivers/` | Screen, keyboard, clock, disk and VGA graphics |
| `net/` | Network card drivers, IP/TCP stack, DHCP, DNS and HTTP |
| `fs/` | File system |
| `shell/` | Commands, line editor, `calc`, `vk` and the network commands |
| `system/` | Setup, install and startup |
| `lib/` | String functions |
| `tools/` | `vkmirror.py` / `vkmirror.php` (http mirror for `vk`) and `run-qemu.sh` |
| `boot.s`, `boot.ld` | Bootloader |
| `entry.s`, `linker.ld` | Kernel entry point and memory layout |
| `mkimage.c` | Creates the bootable images |

## Limitations

- Only IDE/ATA disks (primary master) are supported: no AHCI, NVMe or USB.
- Up to 128 files and folders, 4 KB per file. A library (`.vkl`) is also at most 4 KB.
- Network: IPv4 only, `http://` only (no TLS/HTTPS yet), one TCP connection at a time, Intel e1000 and Realtek RTL8139 cards (no Wi-Fi). Plain http can be changed on its way, so use a mirror you control.
- The password only protects login. Files are not encrypted.
- No automatic daylight saving time.
- Tested in QEMU only.
- The chess computer is meant for casual play.
- Commands are simplified versions of their Linux counterparts.
- `poweroff` only halts the system on VMware.

## Authors

- **Kernel:** [BenyVK](https://github.com/BenyVK)
- **System:** [AbolTB](https://github.com/AbolTB)

## License

[GNU GPL v3.0](LICENSE)
