/* ---------- the functions a plugin may call (struct vk_api in vk.c, vkl.h in SDK-Libs) ---------- */
static void a_putc(char c) { putc_(c); }
static void a_setcolor(u8 c) { color = c; }
static int  a_getkey(void) { int k; if (vid_kind != 2) return getkey(); while (!(k = pollkey())) vid_refresh(); return k; }
static int  a_pollkey(void) { vid_refresh(); return pollkey(); }
static int  a_fread(const char *path, char *buf, int max) {
    int f = resolve(path);
    if (f < 0 || fs[f].dir || max < 1) return -1;
    int n = fs[f].size < max - 1 ? fs[f].size : max - 1;
    memcpy(buf, fs[f].data, n); buf[n] = 0;
    return n;
}
static int a_fwrite(const char *path, const char *buf, int len, int append) {
    int f = resolve(path);
    if (f < 0) f = create(path, 0);
    if (f < 0 || fs[f].dir || len < 0) return -1;
    int n = append ? fs[f].size : 0;
    if (n + len > DATAN - 1) return -1;
    memcpy(fs[f].data + n, buf, len); n += len;
    fs[f].data[n] = 0; fs[f].size = n; now(&fs[f].mtime);
    return 0;
}
static int  a_fexists(const char *path) { int f = resolve(path); return f < 0 ? 0 : fs[f].dir ? 2 : 1; }
static void a_cell(int x, int y, char c, u8 col) { if (x >= 0 && x < W && y >= 0 && y < H) cell(x, y, c, col); }

/* ---- API 2: network ---- */
static const char *a_http(struct vk_http *r) { const char *e = http_do(r); stopkey = 0; return e; }
static const char *a_tcp_open(const char *host, int port) {
    u32 ip; net_enter();
    if (port < 1 || port > 65535) return "bad port";
    if (!net_up && !net_start(0)) return "no network";
    const char *e = dns_resolve(host, &ip);
    return e ? e : tcp_open(ip, port, nm->tcpbuf, sizeof nm->tcpbuf);
}
static const char *a_tcp_send(const void *d, int n) { return t.state == TS_OPEN ? tcp_send(d, n) : "not connected"; }
/* bytes received, 0 = nothing came in time, -1 = the connection is closed */
static int a_tcp_recv(void *buf, int max, int wait) {
    u32 start = ms();
    for (;;) {
        net_poll();
        if (t.rlen) {
            int n = t.rlen < max ? t.rlen : max;
            memcpy(buf, t.rbuf, n); memmove(t.rbuf, t.rbuf + n, t.rlen - n); t.rlen -= n;
            return n;
        }
        if (t.fin || t.state != TS_OPEN) return -1;
        if (ms() - start >= (u32)wait) return 0;
    }
}
/* ---- files ---- */
static int file_info(int f, struct vk_file *o) {
    struct tm *m = &fs[f].mtime;
    scopy(o->name, fs[f].name, 32); o->size = fs[f].size; o->isdir = fs[f].dir; o->mode = fs[f].mode;
    o->time.year = m->year; o->time.mon = m->mon; o->time.day = m->day; o->time.h = m->h; o->time.m = m->m; o->time.s = m->s;
    return 1;
}
static int a_readdir(const char *path, int i, struct vk_file *o) {
    int d = resolve(path), l[MAXN];
    if (d < 0 || !fs[d].dir || i < 0 || i >= list(d, l)) return 0;
    return file_info(l[i], o);
}
static int a_stat(const char *path, struct vk_file *o) { int f = resolve(path); return f < 0 ? 0 : file_info(f, o); }
static int a_remove(const char *path) {                     /* a file or an empty folder */
    int f = resolve(path);
    if (f <= 0 || has_children(f) || inside(cwd, f)) return -1;
    fs[f].used = 0; return 0;
}
static int a_mkdir(const char *path) { return resolve(path) >= 0 || create(path, 1) < 0 ? -1 : 0; }
static int a_rename(const char *from, const char *to) {
    char name[NAMEN]; int f = resolve(from), p = parent_of(to, name);
    if (f <= 0 || p < 0 || !*name || resolve(to) >= 0 || (fs[f].dir && inside(p, f))) return -1;
    fs[f].parent = p; scopy(fs[f].name, name, NAMEN); return 0;
}
/* ---- system ---- */
/* runs a shell line. out = 0: its output goes to the screen. Returns the status, 0 = fine */
static int a_run(const char *line, char *out, int max) {
    int m = pooln; u8 col = color; char *b = out ? palloc() : 0;
    if (out && !b) return -1;
    struct cap c = { capture, caplen };
    if (b) cap_begin(b);
    run(line);
    if (b) { cap_end(c); scopy(out, b, max); }
    pooln = m; color = col; stopkey = 0; npit_init();       /* a game may have changed the timer */
    return status;
}
static const char *a_env(int what) {
    static char p[256];
    if (what == 0) return cfg.user;
    if (what == 1) return cfg.host;
    if (what == 2) { fullpath(cwd, p); return p; }
    return "";
}
static void a_wait(int n) { u32 s = ms(); while (n > 0 && ms() - s < (u32)n) vid_refresh(); }
static void a_now(struct vk_time *o) { struct tm m; now(&m); o->year = m.year; o->mon = m.mon; o->day = m.day; o->h = m.h; o->m = m.m; o->s = m.s; }
static u32 a_random(void) { return sc_random() << 1 ^ sc_random(); }
static void a_gotoxy(int x, int y) { if (x >= 0 && x < W && y >= 0 && y < H) { cx = x; cy = y; cursor(); } }
static int a_getcell(int x, int y) { return x >= 0 && x < W && y >= 0 && y < H ? vga[y * W + x] : 0; }
/* ---- graphics, mouse, sound ---- */
static int api_gfx;
static int a_gfx(int on) {
    if (on && !api_gfx) {                                   /* colors: rrrgggbb */
        gfx_on(); api_gfx = 1;
        outb(0x3C8, 0); for (int i = 0; i < 256; i++) { outb(0x3C9, (i >> 5) * 9); outb(0x3C9, (i >> 2 & 7) * 9); outb(0x3C9, (i & 3) * 21); }
        memset((void *)0xA0000, 0, 64000);
    } else if (!on && api_gfx) { gfx_off(); api_gfx = 0; clear(); }
    return 1;
}
static void a_present(const u8 *px) { if (api_gfx && !vid_kind) memcpy((void *)0xA0000, px, 64000); }
static void a_palette(int first, int n, const u8 *rgb) {
    if (first < 0 || n < 0 || first + n > 256) return;
    outb(0x3C8, first); for (int i = 0; i < n * 3; i++) outb(0x3C9, rgb[i] >> 2);
}
static const u8 *a_font(void) { if (!api_gfx) fontio(1); return font; }
static int a_mouse(struct vk_mouse *o) {
    static int failed; if (o == 0) { failed = 0; return 0; }
    if (!mouse_on && (failed || !mouse_start())) { failed = 1; return 0; }
    int k; while ((k = rawkey())) addkey(k);                /* keys arrive on the same wire */
    o->x = mouse_x; o->y = mouse_y; o->buttons = mouse_btn; return 1;
}
static void a_beep(int hz, int n) {                         /* PC speaker */
    if (hz >= 20 && hz <= 20000) {
        u32 d = 1193182u / hz;
        outb(0x43, 0xB6); outb(0x42, d); outb(0x42, d >> 8); outb(0x61, inb(0x61) | 3);
    }
    a_wait(n); outb(0x61, inb(0x61) & 0xFC);
}
/* API 3: v->w, v->h = wanted size (0 = back to text). 0 = this video card is not supported */
static int a_video(struct vk_video *v) {
    if (!v || !v->w) { video_off(); return 1; }
    a_gfx(0);
    if (!video_on(v->w, v->h)) return 0;
    v->w = vid_w; v->h = vid_h; v->pitch = vid_pitch; v->pixels = vid_fb;
    return 1;
}
/* the memory above the plugin area, nobody else uses it */
static void *a_memory(int *size) {
    u32 top = 0x100000u + (u32)(cmos(0x31) << 8 | cmos(0x30)) * 1024u, high = (u32)(cmos(0x35) << 8 | cmos(0x34)) * 65536u;
    if (high) top = 0x1000000u + high;
    u32 from = VKL2_BASE + VKL2_MEM; top -= 0x40000u;       /* the BIOS keeps tables at the very end */
    if (top > 0x7F000000u) top = 0x7F000000u;
    *size = top > from ? top - from : 0;
    return (void *)from;
}
static int a_pointer(struct vk_pointer *p) {
    static int failed; if (!p) { failed = 0; return 0; }
    if (!mouse_on && (failed || !mouse_start())) { failed = 1; return 0; }
    int k; while ((k = rawkey())) addkey(k);
    p->dx = mouse_dx; p->dy = mouse_dy; p->wheel = mouse_wheel; p->buttons = mouse_btn;
    mouse_dx = mouse_dy = mouse_wheel = 0; return 1;
}
/* mouse in the shell: on 1 / 0, or -1 = only tell. Kept in /etc/mouse. Returns on | speed << 1, or -1 = no mouse */
static int a_sysmouse(int on, int speed) {
    char s[16] = "off ", n[12];
    if (on >= 0) {
        if (on) scopy(s, "on ", 16);
        scat(s, itos(speed < 1 ? 5 : speed > 20 ? 20 : speed, n), 16); scat(s, "\n", 16);
        mouse_setup(s);
        if (on && !sysmouse) return -1;
        if (resolve("/etc") < 0) create("/etc", 1);
        a_fwrite("/etc/mouse", s, slen(s), 0);
    }
    return sysmouse | mouse_speed << 1;
}
/* whatever the plugin left switched on */
static void api_cleanup(void) {
    video_off(); a_gfx(0); if (!sysmouse) mouse_stop(); a_mouse(0); a_pointer(0); mouse_dx = mouse_dy = mouse_wheel = 0; pt_btn = mouse_btn; outb(0x61, inb(0x61) & 0xFC); tcp_close();
    color = textcolor; stopkey = 0;
}
static const struct vk_api vkapi = {
    VKL_API, VK_OSVER, print, a_putc, printn, a_setcolor, clear, a_getkey, a_pollkey, ask,
    a_fread, a_fwrite, a_fexists, daysec, delay_sec, a_cell,
    a_http, a_tcp_open, a_tcp_send, a_tcp_recv, tcp_close, a_readdir, a_stat, a_remove, a_mkdir, a_rename, sync_,
    a_run, a_env, ms, a_wait, a_now, a_random, a_gotoxy, a_getcell,
    a_gfx, a_present, a_palette, a_font, a_mouse, a_beep,
    a_video, a_memory, a_pointer, a_sysmouse
};
