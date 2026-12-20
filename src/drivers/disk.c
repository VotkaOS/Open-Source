/* ---------- hard disk (ATA PIO, primary master) ---------- */
#define FS_LBA 2048
static u32 disk_sectors;
static int installed;
static u8 shadow[FSSEC * 512], confshadow[512];

static int ata_wait(int drq) {
    for (int i = 0; i < 10000000; i++) {
        u8 st = inb(0x1F7);
        if (st & 0x80) continue;
        if (st & 0x21) return 0;
        if (!drq || (st & 8)) return 1;
    }
    return 0;
}
static void ata_detect(void) {
    u16 id[256];
    outb(0x1F6, 0xA0);
    for (int p = 0x1F2; p <= 0x1F5; p++) outb(p, 0);
    outb(0x1F7, 0xEC);
    u8 st = inb(0x1F7);
    if (st == 0 || st == 0xFF) return;
    for (int i = 0; i < 1000000 && (inb(0x1F7) & 0x80); i++) ;
    if (inb(0x1F4) || inb(0x1F5) || !ata_wait(1)) return;
    for (int i = 0; i < 256; i++) id[i] = inw(0x1F0);
    disk_sectors = id[60] | (u32)id[61] << 16;
}
static int ata_rw(u32 lba, u8 *buf, int wr) {
    if (!ata_wait(0)) return 0;
    outb(0x1F6, 0xE0 | (lba >> 24 & 15)); outb(0x1F2, 1);
    outb(0x1F3, lba); outb(0x1F4, lba >> 8); outb(0x1F5, lba >> 16);
    outb(0x1F7, wr ? 0x30 : 0x20);
    for (int i = 0; i < 4; i++) inb(0x3F6);
    if (!ata_wait(1)) return 0;
    for (int i = 0; i < 256; i++) {
        if (wr) outw(0x1F0, buf[2*i] | buf[2*i+1] << 8);
        else { u16 v = inw(0x1F0); buf[2*i] = v; buf[2*i+1] = v >> 8; }
    }
    if (wr) { outb(0x1F7, 0xE7); return ata_wait(0); }
    return 1;
}
/* write only the sectors that changed since the last save */
static int put_sector(u32 lba, const u8 *now_, u8 *old, int force) {
    int i = 0; while (i < 512 && now_[i] == old[i]) i++;
    if (i == 512 && !force) return 1;
    if (!ata_rw(lba, (u8 *)now_, 1)) return 0;
    memcpy(old, now_, 512); return 1;
}
static int save(int force) {
    for (u32 i = 0; i < FSSEC; i++)
        if (!put_sector(FS_LBA + 1 + i, fsmem + i * 512, shadow + i * 512, force)) return 0;
    return put_sector(FS_LBA, conf.raw, confshadow, force);   /* superblock last */
}
static void sync_(void) { if (installed && !save(0)) err("disk", 0, "write failed, changes not saved"); }
static int load(void) {
    static u8 sb[512];
    if (disk_sectors < 8192 || !ata_rw(FS_LBA, sb, 0) || *(u32 *)sb != MAGIC) return 0;
    for (u32 i = 0; i < FSSEC; i++) if (!ata_rw(FS_LBA + 1 + i, fsmem + i * 512, 0)) return 0;
    memcpy(conf.raw, sb, 512); memcpy(confshadow, sb, 512); memcpy(shadow, fsmem, sizeof shadow);
    return 1;
}
