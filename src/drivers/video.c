/* ---------- high resolution, 32 bits per pixel ----------
 * Bochs/QEMU "std" and VirtualBox cards (ports 0x1CE, 0x1CF) and the VMware SVGA card. No BIOS calls needed. */
static u32 *vid_fb; static int vid_pitch, vid_w, vid_h, vid_kind;
static u16 vid_io;
static void bga(int i, int v) { outw(0x1CE, i); outw(0x1CF, v); }
static int bga_rd(int i) { outw(0x1CE, i); return inw(0x1CF); }
static void svga(u32 i, u32 v) { outl(vid_io, i); outl(vid_io + 1, v); }
static u32 svga_rd(u32 i) { outl(vid_io, i); return inl(vid_io + 1); }

static int vid_find(u32 *bar) {                             /* the VGA card on the PCI bus */
    for (int bus = 0; bus < 3; bus++) for (int dev = 0; dev < 32; dev++) for (int fn = 0; fn < 8; fn++) {
        u32 id = pci_read(bus, dev, fn, 0);
        if (id == 0xFFFFFFFFu) { if (!fn) break; continue; }
        if (pci_read(bus, dev, fn, 8) >> 24 == 3) {
            pci_write(bus, dev, fn, 4, pci_read(bus, dev, fn, 4) | 3);
            bar[0] = pci_read(bus, dev, fn, 0x10); bar[1] = pci_read(bus, dev, fn, 0x14); bar[2] = pci_read(bus, dev, fn, 0x18);
            return id == 0x040515ADu ? 2 : 1;
        }
        if (!fn && !(pci_read(bus, dev, fn, 12) >> 16 & 0x80)) break;
    }
    return 0;
}
/* VMware shows a change only after an "update" command in this queue; plugins need not know: see vid_refresh in api.c */
static volatile u32 *vid_fifo;
#define FIFO_END 65536u
static void vid_refresh(void) {
    static u32 last; if (vid_kind != 2 || ms() - last < 30) return;
    last = ms(); const u32 cmd[5] = { 1, 0, 0, (u32)vid_w, (u32)vid_h }; u32 next = vid_fifo[2], stop = vid_fifo[3], used = (next - stop + (next < stop ? FIFO_END - 16 : 0));
    if (used > FIFO_END - 200) return;                      /* the card is behind */
    for (int i = 0; i < 5; i++) { vid_fifo[next / 4] = cmd[i]; next += 4; if (next >= FIFO_END) next = 16; }
    vid_fifo[2] = next; svga(21, 1);
}
static int video_on(int w, int h) {
    u32 bar[3]; int kind = vid_find(bar);
    if (!kind || w < 320 || h < 200 || w > 1920 || h > 1200) return 0;
    if (kind == 1) { int id = bga_rd(0); if (id < 0xB0C2 || id > 0xB0CF || !(bar[0] & ~15u)) return 0; }
    else { vid_io = bar[0] & ~3u; svga(0, 0x90000002u); if (svga_rd(0) != 0x90000002u) return 0; }
    if (!in_gfx) { fontio(1); outb(0x3C7, 0); for (int i = 0; i < 768; i++) dac[i] = inb(0x3C9); }
    in_gfx = 1; vid_kind = kind; vid_w = w; vid_h = h;
    if (kind == 1) {
        bga(4, 0); bga(1, w); bga(2, h); bga(3, 32); bga(4, 0x41);
        vid_fb = (u32 *)(bar[0] & ~15u); vid_pitch = w * 4;
        if (bga_rd(1) != w || bga_rd(3) != 32) { bga(4, 0); gfx_off(); clear(); return 0; }
    } else {
        vid_fifo = (volatile u32 *)(bar[2] & ~15u); if (!vid_fifo) { gfx_off(); clear(); vid_kind = 0; return 0; }
        svga(2, w); svga(3, h); svga(7, 32); svga(1, 1);
        vid_fifo[0] = 16; vid_fifo[1] = FIFO_END; vid_fifo[2] = vid_fifo[3] = 16; svga(20, 1);
        vid_fb = (u32 *)(svga_rd(13) + svga_rd(14)); vid_pitch = svga_rd(12);
    }
    return 1;
}
static void video_off(void) {
    if (!vid_kind) return;
    if (vid_kind == 1) bga(4, 0); else { svga(20, 0); svga(1, 0); }
    vid_kind = 0; gfx_off(); clear();
}
