/* ---------- network card: PCI scan, Intel e1000, Realtek RTL8139 ---------- */
static inline u32 inl(u16 p) { u32 r; __asm__ volatile("inl %1,%0" : "=a"(r) : "Nd"(p)); return r; }
static inline void outl(u16 p, u32 v) { __asm__ volatile("outl %0,%1" :: "a"(v), "Nd"(p)); }

/* Everything the card writes to (rings, buffers) and all stack state live at one fixed place.
 * It is outside the kernel's BSS and outside the plugin area (0x200000-0x20FFFF), so neither a
 * growing kernel nor a running plugin can ever be hit by the card's DMA. */
#define NETMEM 0x300000u
#define E_RX 32
#define E_TX 8
struct desc { u32 lo, hi; u16 len; u8 x10, x11, x12, x13; u16 sp; };    /* e1000 legacy descriptor */
struct netmem {
    struct desc rx[E_RX] __attribute__((aligned(16)));
    struct desc tx[E_TX] __attribute__((aligned(16)));
    u8 rxbuf[E_RX][2048];
    u8 txbuf[E_TX][2048];
    u8 rtl_rx[8192 + 16 + 2048] __attribute__((aligned(16)));
    u8 rtl_tx[4][2048];
    u8 rxf[2048];            /* the frame being handled */
    u8 txf[1600];            /* frame under construction by the caller */
    u8 rpf[1600];            /* replies sent from inside the receive path (ACK, ping, ARP) */
    u8 tcpbuf[262144];       /* raw answer from the server (headers + body, or TLS records) */
    char req[12288];         /* the request being sent */
    struct tlsst tls;
    u8 vklsave[0x10000];     /* memory under a running plugin, put back when it ends */
};
#define nm ((struct netmem *)NETMEM)
_Static_assert(sizeof(struct netmem) <= 0x100000, "NETMEM would run into the kernel copy at 0x400000");

/* ---- millisecond clock from the PIT (no interrupts needed, just call ms() often) ---- */
static u32 pit_last, ms_acc, msec;
static u32 npit_read(void) { outb(0x43, 0x00); u32 lo = inb(0x40); u32 hi = inb(0x40); return lo | hi << 8; }
static void npit_init(void) { outb(0x43, 0x34); outb(0x40, 0); outb(0x40, 0); pit_last = npit_read(); }
/* snake and chess reprogram the timer: every network operation sets it up again first */
static void net_enter(void) { npit_init(); }
static u32 ms(void) {
    u32 c = npit_read(), d = (pit_last - c) & 0xFFFF;
    pit_last = c; ms_acc += d;
    while (ms_acc >= 1193) { ms_acc -= 1193; msec++; }
    return msec;
}
static void msleep(u32 n) { u32 t = ms(); while (ms() - t < n) ; }

/* ---- PCI ---- */
static u32 pci_read(int bus, int dev, int fn, int reg) {
    outl(0xCF8, 0x80000000u | (u32)bus << 16 | (u32)dev << 11 | (u32)fn << 8 | (reg & 0xFC));
    return inl(0xCFC);
}
static void pci_write(int bus, int dev, int fn, int reg, u32 v) {
    outl(0xCF8, 0x80000000u | (u32)bus << 16 | (u32)dev << 11 | (u32)fn << 8 | (reg & 0xFC));
    outl(0xCFC, v);
}

static int nic_type;                 /* 0 none, 1 Intel e1000, 2 Realtek RTL8139 */
static const char *nic_name = "none";
static u8 mac[6];
static volatile u8 *e_mmio;
static u16 r_io;
static int e_rxi, e_txi, r_off, r_txi;
static u8 r_used[4];

static u32 e_rd(u32 r) { return *(volatile u32 *)(e_mmio + r); }
static void e_wr(u32 r, u32 v) { *(volatile u32 *)(e_mmio + r) = v; }

static int e1000_id(u32 d) {
    return d == 0x100E || d == 0x100F || d == 0x1004 || d == 0x100C || d == 0x1010 || d == 0x1011 ||
           d == 0x1012 || d == 0x1015 || d == 0x1016 || d == 0x1017 || d == 0x101E || d == 0x1026 ||
           d == 0x1027 || d == 0x1028 || d == 0x1075 || d == 0x1076 || d == 0x1077 || d == 0x1078 ||
           d == 0x1079 || d == 0x107C || d == 0x10D3;
}

static int e1000_init(u32 bar) {
    e_mmio = (volatile u8 *)(bar & ~15u);
    e_wr(0x00D8, 0xFFFFFFFFu);                   /* no interrupts, we poll */
    e_wr(0x0100, 0); e_wr(0x0400, 0);
    e_wr(0x0000, e_rd(0x0000) | (1u << 26));     /* reset */
    for (int i = 0; i < 100 && (e_rd(0x0000) & (1u << 26)); i++) msleep(1);
    msleep(10);
    e_wr(0x00D8, 0xFFFFFFFFu); e_rd(0x00C0);
    e_wr(0x0000, (e_rd(0x0000) | (1u << 6) | (1u << 5)) & ~((1u << 3) | (1u << 31)));   /* link up, auto speed */
    u32 ral = e_rd(0x5400), rah = e_rd(0x5404);
    if (!ral && !(rah & 0xFFFF)) {               /* no address in the registers: read the EEPROM */
        for (int w = 0; w < 3; w++) {
            e_wr(0x0014, 1u | (u32)w << 8);
            int ok = 0;
            for (int i = 0; i < 1000 && !ok; i++) { u32 v = e_rd(0x0014); if (v & 0x10) { ok = 1; ral = v >> 16; } else msleep(1); }
            mac[w * 2] = ral & 255; mac[w * 2 + 1] = ral >> 8;
        }
    } else {
        mac[0] = ral; mac[1] = ral >> 8; mac[2] = ral >> 16; mac[3] = ral >> 24; mac[4] = rah; mac[5] = rah >> 8;
    }
    e_wr(0x5400, mac[0] | mac[1] << 8 | (u32)mac[2] << 16 | (u32)mac[3] << 24);
    e_wr(0x5404, mac[4] | mac[5] << 8 | (1u << 31));
    for (int i = 0; i < 128; i++) e_wr(0x5200 + i * 4, 0);
    memset(nm->rx, 0, sizeof nm->rx); memset(nm->tx, 0, sizeof nm->tx);
    for (int i = 0; i < E_RX; i++) nm->rx[i].lo = (u32)nm->rxbuf[i];
    for (int i = 0; i < E_TX; i++) { nm->tx[i].lo = (u32)nm->txbuf[i]; nm->tx[i].x12 = 1; }
    e_wr(0x2800, (u32)nm->rx); e_wr(0x2804, 0); e_wr(0x2808, sizeof nm->rx);
    e_wr(0x2810, 0); e_wr(0x2818, E_RX - 1);
    e_wr(0x3800, (u32)nm->tx); e_wr(0x3804, 0); e_wr(0x3808, sizeof nm->tx);
    e_wr(0x3810, 0); e_wr(0x3818, 0);
    e_rxi = e_txi = 0;
    e_wr(0x0100, (1u << 1) | (1u << 15) | (1u << 26));            /* receive: enable, broadcast, strip CRC */
    e_wr(0x0410, 0x0060200Au);
    e_wr(0x0400, (1u << 1) | (1u << 3) | (0x0Fu << 4) | (0x40u << 12));   /* transmit: enable, pad short frames */
    for (int i = 0; i < 300 && !(e_rd(0x0008) & 2); i++) msleep(10);      /* wait for the link (3 s at most) */
    return 1;
}

static int rtl_init(u32 bar) {
    r_io = bar & ~3u;
    outb(r_io + 0x52, 0);                                          /* power on */
    outb(r_io + 0x37, 0x10);                                       /* reset */
    for (int i = 0; i < 100 && (inb(r_io + 0x37) & 0x10); i++) msleep(1);
    for (int i = 0; i < 6; i++) mac[i] = inb(r_io + i);
    memset(nm->rtl_rx, 0, 64);
    outl(r_io + 0x30, (u32)nm->rtl_rx);
    outw(r_io + 0x3C, 0);                                          /* no interrupts */
    outb(r_io + 0x37, 0x0C);                                       /* receiver + transmitter on */
    outl(r_io + 0x44, 0x0000000Fu | 0x80u | 0xF00u);               /* take everything addressed to us, broadcast, multicast; wrap */
    outl(r_io + 0x40, 0x03000700u);
    r_off = 0; r_txi = 0;
    for (int i = 0; i < 4; i++) r_used[i] = 0;
    for (int i = 0; i < 300 && !(inb(r_io + 0x58) & 4) && 0; i++) msleep(10);
    return 1;
}

/* find a network card on the PCI bus and start it; returns 1 on success */
static int nic_start(void) {
    if (nic_type) return 1;
    npit_init();
    for (int bus = 0; bus < 16; bus++)
        for (int dev = 0; dev < 32; dev++)
            for (int fn = 0; fn < 8; fn++) {
                u32 id = pci_read(bus, dev, fn, 0);
                if (id == 0xFFFFFFFFu || id == 0) { if (!fn) break; continue; }
                u32 ven = id & 0xFFFF, devid = id >> 16;
                int kind = (ven == 0x8086 && e1000_id(devid)) ? 1 : (ven == 0x10EC && devid == 0x8139) ? 2 : 0;
                if (kind) {
                    u32 cmd = pci_read(bus, dev, fn, 4);
                    pci_write(bus, dev, fn, 4, cmd | 7);            /* I/O, memory, bus master */
                    u32 bar = pci_read(bus, dev, fn, 0x10);
                    if (kind == 1) { nic_name = "Intel e1000"; nic_type = e1000_init(bar); }
                    else { nic_name = "Realtek RTL8139"; nic_type = rtl_init(bar) ? 2 : 0; }
                    if (nic_type) return 1;
                }
                if (!fn && !(pci_read(bus, dev, fn, 0x0C) >> 16 & 0x80)) break;   /* single function device */
            }
    return 0;
}

static void nic_send(const u8 *f, int len) {
    if (len > 1514) return;
    if (nic_type == 1) {
        struct desc *d = &nm->tx[e_txi];
        u32 t = ms();
        while (!(d->x12 & 1) && ms() - t < 100) ;
        memcpy(nm->txbuf[e_txi], f, len);
        d->lo = (u32)nm->txbuf[e_txi]; d->hi = 0; d->len = len; d->x10 = 0; d->x11 = 0x0B; d->x12 = 0;
        e_txi = (e_txi + 1) % E_TX;
        e_wr(0x3818, e_txi);
    } else if (nic_type == 2) {
        int i = r_txi;
        u32 t = ms();
        while (r_used[i] && !(inl(r_io + 0x10 + 4 * i) & 0x2000) && ms() - t < 100) ;
        memcpy(nm->rtl_tx[i], f, len);
        if (len < 60) { memset(nm->rtl_tx[i] + len, 0, 60 - len); len = 60; }
        outl(r_io + 0x20 + 4 * i, (u32)nm->rtl_tx[i]);
        outl(r_io + 0x10 + 4 * i, len);
        r_used[i] = 1; r_txi = (i + 1) & 3;
    }
}

/* copies one received frame to nm->rxf, returns its length or 0 */
static int nic_recv(void) {
    if (nic_type == 1) {
        struct desc *d = &nm->rx[e_rxi];
        if (!(d->x12 & 1)) return 0;
        int len = d->len, ok = (d->x12 & 2) && !d->x13 && len <= 2048;
        ent_add(npit_read() ^ ms());
        if (ok) memcpy(nm->rxf, nm->rxbuf[e_rxi], len);
        d->x12 = 0; d->x13 = 0;
        e_wr(0x2818, e_rxi);
        e_rxi = (e_rxi + 1) % E_RX;
        return ok ? len : 0;
    }
    if (nic_type == 2) {
        if (inb(r_io + 0x37) & 1) return 0;                        /* buffer empty */
        u8 *p = nm->rtl_rx + r_off;
        int st = p[0] | p[1] << 8, ln = p[2] | p[3] << 8;
        if (!(st & 1) || ln < 18 || ln > 1600) {                   /* bad header: restart the receiver */
            outb(r_io + 0x37, 0x04); outb(r_io + 0x37, 0x0C);
            outl(r_io + 0x30, (u32)nm->rtl_rx); outl(r_io + 0x44, 0x0000008Fu | 0xF00u);
            r_off = 0; return 0;
        }
        int len = ln - 4;
        memcpy(nm->rxf, p + 4, len);
        r_off = (r_off + ln + 4 + 3) & ~3; r_off %= 8192;
        outw(r_io + 0x38, (u16)(r_off - 16));
        return len;
    }
    return 0;
}
