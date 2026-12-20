/* Turns boot.elf + kernel.elf into votkaos.img (floppy) and votkaos.iso (bootable CD). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define FLOPPY 1474560
static uint8_t img[FLOPPY];

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }

/* copy the loadable bytes of a 32-bit ELF into out; returns size */
static size_t flatten(const char *path, uint32_t base, uint8_t *out, size_t max) {
    static uint8_t f[1 << 22];
    FILE *in = fopen(path, "rb");
    if (!in) { perror(path); exit(1); }
    size_t len = fread(f, 1, sizeof f, in), end = 0;
    fclose(in);
    if (len < 52 || memcmp(f, "\x7f" "ELF", 4)) { fprintf(stderr, "bad ELF: %s\n", path); exit(1); }
    for (uint32_t i = 0; i < rd16(f + 44); i++) {
        const uint8_t *ph = f + rd32(f + 28) + i * rd16(f + 42);
        uint32_t off = rd32(ph + 4), addr = rd32(ph + 12), sz = rd32(ph + 16);
        if (rd32(ph) != 1 || sz == 0 || addr < base) continue;
        if (addr - base + sz > max) { fprintf(stderr, "%s is too big\n", path); exit(1); }
        memcpy(out + addr - base, f + off, sz);
        if (addr - base + sz > end) end = addr - base + sz;
    }
    return end;
}

static void le32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = v >> (8 * i); }
static void both32(uint8_t *p, uint32_t v) { le32(p, v); for (int i = 0; i < 4; i++) p[4 + i] = v >> (24 - 8 * i); }
static void both16(uint8_t *p, int v) { p[0] = p[3] = v; p[1] = p[2] = v >> 8; }
static void dirrec(uint8_t *p, int lba, int name) {
    p[0] = 34; both32(p + 2, lba); both32(p + 10, 2048); p[25] = 2; both16(p + 28, 1); p[32] = 1; p[33] = name;
}

static void write_iso(const char *path) {
    /* sectors: 16 PVD, 17 boot record, 18 end, 19 catalog, 20/21 path tables, 22 root, 23+ image */
    enum { S = 2048, IMG = 23, TOTAL = IMG + FLOPPY / S };
    static uint8_t iso[TOTAL * S];
    uint8_t *p = iso + 16 * S;
    p[0] = 1; memcpy(p + 1, "CD001", 5); p[6] = 1;
    memset(p + 8, ' ', 64); memcpy(p + 40, "VOTKAOS", 7);
    both32(p + 80, TOTAL); both16(p + 120, 1); both16(p + 124, 1); both16(p + 128, S);
    both32(p + 132, 10); le32(p + 140, 20); p[151] = 21;
    dirrec(p + 156, 22, 0);
    memset(p + 190, ' ', 623); p[881] = 1;
    p = iso + 17 * S;
    memcpy(p + 1, "CD001", 5); p[6] = 1; memcpy(p + 7, "EL TORITO SPECIFICATION", 23); le32(p + 71, 19);
    p = iso + 18 * S;
    p[0] = 255; memcpy(p + 1, "CD001", 5); p[6] = 1;
    p = iso + 19 * S;
    p[0] = 1; p[30] = 0x55; p[31] = 0xAA;
    int sum = 0;
    for (int i = 0; i < 32; i += 2) sum += rd16(p + i);
    p[28] = (-sum) & 255; p[29] = ((-sum) >> 8) & 255;
    p[32] = 0x88; p[33] = 2; p[38] = 1; le32(p + 40, IMG);   /* 1.44MB floppy emulation */
    p = iso + 20 * S; p[0] = 1; p[2] = 22; p[6] = 1;
    p = iso + 21 * S; p[0] = 1; p[5] = 22; p[7] = 1;
    dirrec(iso + 22 * S, 22, 0); dirrec(iso + 22 * S + 34, 22, 1);
    memcpy(iso + IMG * S, img, FLOPPY);
    FILE *o = fopen(path, "wb");
    if (!o || fwrite(iso, 1, sizeof iso, o) != sizeof iso) { perror(path); exit(1); }
    fclose(o);
}

int main(void) {
    if (flatten("boot.elf", 0x7C00, img, 512) != 512) { fprintf(stderr, "boot sector must be 512 bytes\n"); return 1; }
    size_t n = flatten("kernel.elf", 0x10000, img + 512, 0x70000);
    int sectors = (n + 511) / 512;
    img[508] = sectors; img[509] = sectors >> 8;
    FILE *o = fopen("votkaos.img", "wb");
    if (!o || fwrite(img, 1, FLOPPY, o) != FLOPPY) { perror("votkaos.img"); return 1; }
    fclose(o);
    write_iso("votkaos.iso");
    printf("OK: kernel %u bytes -> votkaos.img, votkaos.iso\n", (unsigned)n);
    return 0;
}
