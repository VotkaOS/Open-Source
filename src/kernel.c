// Created Kernel BenyVK(Github.com/BenyVK)
// Created System TBS AbolTB(Github.com/AbolTB)

/* VotkaOS: a small standalone OS with its own bootloader, shell and in-memory filesystem */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

static inline u8 inb(u16 p) { u8 r; __asm__ volatile("inb %1,%0" : "=a"(r) : "Nd"(p)); return r; }
static inline void outb(u16 p, u8 v) { __asm__ volatile("outb %0,%1" :: "a"(v), "Nd"(p)); }
static inline u16 inw(u16 p) { u16 r; __asm__ volatile("inw %1,%0" : "=a"(r) : "Nd"(p)); return r; }
static inline void outw(u16 p, u16 v) { __asm__ volatile("outw %0,%1" :: "a"(v), "Nd"(p)); }

/* The build compiles only this file; every part is included in this order. */
#include "lib/string.c"
#include "drivers/screen.c"
#include "drivers/clock.c"
#include "drivers/keyboard.c"
#include "net/crypto.c"
#include "net/nic.c"
#include "net/stack.c"
#include "net/tcp.c"
#include "net/tls.c"
#include "net/http.c"
#include "drivers/pointer.c"
#include "fs/fs.c"
#include "drivers/disk.c"
#include "system/setup.c"
#include "Games/snake.c"
#include "Games/chess_engine.c"
#include "drivers/vga.c"
#include "drivers/video.c"
#include "Games/chess.c"
#include "shell/calc.c"
#include "shell/vk.c"
#include "shell/net.c"
#include "shell/script.c"
#include "shell/script_sh.c"
#include "shell/script_bat.c"
#include "shell/script_vk.c"
#include "shell/runner.c"
#include "shell/commands.c"
#include "shell/api.c"
#include "shell/shell.c"
#include "system/main.c"
