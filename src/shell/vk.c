/* ---------- vk: plugin (library) manager ----------
 *
 *   vk list | info NAME | install NAME [-f] | install [NAME] -l LINK | update | remove NAME | installed | run NAME
 *
 * A plugin is a flat binary (*.vkl) built with SDK-Libs. It is stored in /lib and called with a table of
 * kernel functions (struct vk_api).
 *   API 1: max 4 KB, loaded at 0x200000, 64 KB of memory.
 *   API 2: max 64 KB, loaded at 0x700000, 768 KB of memory. A file holds 4 KB, so it is kept as
 *          /lib/NAME.vkl, /lib/NAME.v1, /lib/NAME.v2 ...
 *   API 3: like 2, but max 128 KB, high resolution video, all the free memory, mouse wheel.
 * Downloads use VotkaOS's own network stack (net/): network card, DHCP, DNS, TCP and HTTP.
 * The list of approved plugins is the table in the README.md of github.com/VotkaOS/libs.
 */
#define VK_OSVER   ((0u << 16) | (8u << 8) | 0u)          /* 0.8.0 */
#define VK_LIBS    "https://raw.githubusercontent.com/VotkaOS/libs/main/"
#define VKL_MAGIC  0x314C4B56u                              /* "VKL1" */
#define VKL_API    3u                                       /* newest; older plugins still work */
#define VKL_BASE   0x200000u
#define VKL_MEM    0x10000u                                 /* image + bss must fit here */
#define VKL_MAX    DATAN                                    /* an API 1 plugin lives in one file */
#define VKL2_BASE  0x700000u                                /* after SCMEM (script.c) */
#define VKL2_MEM   0xC0000u
#define VKL2_MAX   65536
#define VKL3_MAX   131072
#define IDX_MAX    16384

struct vkl_header {
    u32 magic, api;
    char name[16];
    u32 version;            /* major << 16 | minor << 8 | patch */
    u32 min_os;             /* same packing */
    u32 entry;              /* absolute address of vkl_main (the image is linked at VKL_BASE) */
    char desc[48];
    u32 end;                /* API 2: address after the last byte of the file */
    u32 reserved[2];
};

struct vk_time { int year, mon, day, h, m, s; };
struct vk_file { char name[32]; int size, isdir, mode; struct vk_time time; };
struct vk_mouse { int x, y, buttons; };
struct vk_video { int w, h, pitch; u32 *pixels; };
struct vk_pointer { int dx, dy, wheel, buttons; };

/* what a plugin may call; keep in sync with SDK-Libs/include/vkl.h */
struct vk_api {
    u32 api, os;
    void (*print)(const char *);
    void (*putc)(char);
    void (*printn)(int);
    void (*setcolor)(u8);
    void (*clear)(void);
    int  (*getkey)(void);
    int  (*pollkey)(void);
    void (*ask)(const char *prompt, char *out, int max, int hide);
    int  (*fread)(const char *path, char *buf, int max);
    int  (*fwrite)(const char *path, const char *buf, int len, int append);
    int  (*fexists)(const char *path);
    int  (*seconds)(void);
    void (*sleep)(int sec);
    void (*cell)(int x, int y, char c, u8 col);
    /* ---- since API 2 ---- */
    const char *(*http)(struct vk_http *r);
    const char *(*tcp_open)(const char *host, int port);
    const char *(*tcp_send)(const void *data, int len);
    int  (*tcp_recv)(void *buf, int max, int wait_ms);
    void (*tcp_close)(void);
    int  (*readdir)(const char *path, int index, struct vk_file *out);
    int  (*stat)(const char *path, struct vk_file *out);
    int  (*remove)(const char *path);
    int  (*mkdir)(const char *path);
    int  (*rename)(const char *from, const char *to);
    void (*sync)(void);
    int  (*run)(const char *command, char *out, int max);
    const char *(*env)(int what);
    u32  (*ms)(void);
    void (*wait)(int ms);
    void (*now)(struct vk_time *out);
    u32  (*random)(void);
    void (*gotoxy)(int x, int y);
    int  (*getcell)(int x, int y);
    int  (*gfx)(int on);
    void (*present)(const u8 *pixels);
    void (*palette)(int first, int count, const u8 *rgb);
    const u8 *(*font)(void);
    int  (*mouse)(struct vk_mouse *out);
    void (*beep)(int hz, int ms);
    /* ---- since API 3 ---- */
    int  (*video)(struct vk_video *v);
    void *(*memory)(int *size);
    int  (*pointer)(struct vk_pointer *p);
    int  (*sysmouse)(int on, int speed);
};

static const struct vk_api vkapi;                           /* shell/api.c */
static int a_fwrite(const char *path, const char *buf, int len, int append);
static int a_fexists(const char *path);

/* ---------- small helpers ---------- */
static int validname(const char *s) {
    int n = slen(s);
    if (n < 1 || n > 15) return 0;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '-' || *s == '_')) return 0;
    return 1;
}
static int parse_ver(const char *s, u32 *out) {
    u32 p[3] = {0, 0, 0};
    if (*s < '0' || *s > '9') return 0;
    for (int i = 0; i < 3; i++) {
        if (*s < '0' || *s > '9') break;
        while (*s >= '0' && *s <= '9') { p[i] = p[i] * 10 + (*s++ - '0'); if (p[i] > 255) return 0; }
        if (*s == '.') s++; else break;
    }
    *out = p[0] << 16 | p[1] << 8 | p[2];
    return 1;
}
static void print_ver(u32 v) { printn(v >> 16); putc_('.'); printn(v >> 8 & 255); putc_('.'); printn(v & 255); }
static void pad(const char *s, int n) { print(s); for (int k = slen(s); k < n; k++) putc_(' '); }
static void pad_ver(u32 v, int n) {
    int len = 0; u32 t[3] = { v >> 16, v >> 8 & 255, v & 255 };
    print_ver(v);
    for (int i = 0; i < 3; i++) len += t[i] >= 100 ? 3 : t[i] >= 10 ? 2 : 1;
    for (len += 2; len < n; len++) putc_(' ');
}
static void vk_err(const char *what, const char *msg) { err("vk", what, msg); }

/* ---------- download: VotkaOS's own network stack (net/) ---------- */
static char ferr[120];
static u8 dl[IDX_MAX + 1];
static char mirror[120];            /* optional http:// copy of the libs repository, kept in /etc/vk.mirror */

static void mirror_load(void) {
    mirror[0] = 0;
    int f = resolve("/etc/vk.mirror");
    if (f < 0 || fs[f].dir || fs[f].size < 8 || fs[f].size >= (int)sizeof mirror) return;
    memcpy(mirror, fs[f].data, fs[f].size); mirror[fs[f].size] = 0;
    for (int i = slen(mirror); i > 0 && (mirror[i - 1] == '\n' || mirror[i - 1] == '\r' || mirror[i - 1] == ' '); i--) mirror[i - 1] = 0;
    if (!starts(mirror, "http://") && !starts(mirror, "https://")) mirror[0] = 0;
}
static const char *vk_fetch(const char *url, u8 *buf, int max, int *outlen) {
    char u[260];
    int ul = slen(url);
    if (ul > 200) return "link too long";
    for (int i = 0; i < ul; i++) if ((u8)url[i] <= 32 || (u8)url[i] > 126) return "bad link";
    scopy(u, url, sizeof u);
    /* github.com/USER/REPO/blob/REF/PATH is the web page; the file itself is on raw.githubusercontent.com */
    if (starts(u, "https://github.com/")) {
        const char *p = u + 19, *q = p;
        int slashes = 0; while (*q && slashes < 2) { if (*q == '/') slashes++; q++; }
        if (slashes == 2 && (starts(q, "blob/") || starts(q, "raw/"))) {
            char o[260]; scopy(o, "https://raw.githubusercontent.com/", sizeof o);
            int n = slen(o); memcpy(o + n, p, q - p); o[n + (q - p)] = 0;
            scat(o, q[0] == 'b' ? q + 5 : q + 4, sizeof o);
            scopy(u, o, sizeof u);
        }
    }
    mirror_load();
    if (mirror[0] && starts(u, VK_LIBS)) { char o[260]; scopy(o, mirror, sizeof o); scat(o, u + slen(VK_LIBS), sizeof o); scopy(u, o, sizeof u); }
    http_dots = 1;
    const char *e = http_get(u, buf, max, outlen);
    http_dots = 0;
    if (e) { scopy(ferr, e, sizeof ferr); return ferr; }
    return 0;
}

static int ensure_dir(const char *path);
static void vk_mirror(const char *arg) {
    mirror_load();
    if (!arg) {
        print("Library list: "); print(mirror[0] ? mirror : VK_LIBS); putc_('\n');
        if (!mirror[0]) print("(the official list on GitHub; 'vk mirror LINK' reads it from another place instead)\n");
        return;
    }
    if (seq(arg, "-")) { int f = resolve("/etc/vk.mirror"); if (f >= 0) rm_tree(f); print("Mirror removed.\n"); return; }
    char m[120];
    if ((!starts(arg, "http://") && !starts(arg, "https://")) || slen(arg) < 9 || slen(arg) > 100) { vk_err(arg, "the mirror must be an http:// or https:// link (at most 100 characters)"); return; }
    scopy(m, arg, sizeof m);
    if (m[slen(m) - 1] != '/') scat(m, "/", sizeof m);
    if (!ensure_dir("/etc")) { vk_err("/etc", "cannot create directory"); return; }
    int f = resolve("/etc/vk.mirror"); if (f < 0) f = create("/etc/vk.mirror", 0);
    if (f < 0 || fs[f].dir) { vk_err("/etc/vk.mirror", "cannot write"); return; }
    fs[f].size = slen(m); memcpy(fs[f].data, m, fs[f].size + 1); now(&fs[f].mtime);
    print("Library list is now read from "); print(m); putc_('\n');
}

/* ---------- the index: the table in libs/README.md ---------- */
struct entry { char name[16], status[12], src[120], desc[64]; u32 ver, minos; };
static struct entry idx[48];
static int nidx;

static void trim_cell(char *out, const char *s, const char *e, int max) {
    while (s < e && (*s == ' ' || *s == '`' || *s == '*' || *s == '\t')) s++;
    while (e > s && (e[-1] == ' ' || e[-1] == '`' || e[-1] == '*' || e[-1] == '\t' || e[-1] == '\r')) e--;
    int n = e - s; if (n > max - 1) n = max - 1;
    memcpy(out, s, n); out[n] = 0;
}
/* rows look like:  | name | 1.0.0 | stable | 0.4.1 | libs | description |  */
static void parse_index(const char *s) {
    nidx = 0;
    while (*s && nidx < 48) {
        const char *eol = s; while (*eol && *eol != '\n') eol++;
        if (*s == '|') {
            char c[6][120]; int n = 0; const char *p = s + 1;
            while (p < eol && n < 6) {
                const char *q = p; while (q < eol && *q != '|') q++;
                trim_cell(c[n++], p, q, 120);
                p = q + 1;
            }
            struct entry *e = &idx[nidx];
            if (n >= 5 && validname(c[0]) && parse_ver(c[1], &e->ver) && parse_ver(c[3], &e->minos)) {
                scopy(e->name, c[0], 16); scopy(e->status, c[2], 12);
                for (char *t = e->status; *t; t++) *t = lower(*t);
                scopy(e->src, c[4], 120);
                scopy(e->desc, n >= 6 ? c[5] : "", 64);
                nidx++;
            }
        }
        s = *eol ? eol + 1 : eol;
    }
}
static const char *vk_load_index(void) {
    int n = 0;
    const char *e = vk_fetch(VK_LIBS "README.md", dl, IDX_MAX, &n);
    if (e) return e;
    dl[n] = 0;
    parse_index((const char *)dl);
    return 0;
}
static struct entry *find_entry(const char *name) {
    for (int i = 0; i < nidx; i++) if (seq(idx[i].name, name)) return &idx[i];
    return 0;
}
static void entry_url(const struct entry *e, char *url) {
    if (starts(e->src, "http://") || starts(e->src, "https://")) { scopy(url, e->src, 200); return; }
    scopy(url, VK_LIBS, 200); scat(url, e->name, 200); scat(url, "/", 200); scat(url, e->name, 200); scat(url, ".vkl", 200);
}

/* ---------- installed plugins: /lib/NAME.vkl and the record /etc/vk.db ---------- */
static const char *vkl_check(const u8 *d, int n) {
    const struct vkl_header *h = (const struct vkl_header *)d;
    if (n < (int)sizeof *h) return "not a VotkaOS plugin (too small)";
    if (h->magic != VKL_MAGIC) return "not a VotkaOS plugin (bad magic)";
    if (h->api < 1 || h->api > VKL_API) return "plugin was built for a newer API, update VotkaOS";
    if (!validname(h->name)) return "bad plugin name";
    u32 base = h->api == 1 ? VKL_BASE : VKL2_BASE;
    if (h->api > 1) {                                       /* n may be just the first part */
        u32 size = h->end - base;
        if (h->end < base || size > (h->api > 2 ? VKL3_MAX : VKL2_MAX) || (int)size < n || (n < DATAN && (int)size != n)) return "damaged plugin (wrong size)";
        n = size;
    } else if (n > VKL_MAX) return "plugin is too big";
    if (h->entry < base + sizeof *h || h->entry >= base + n) return "bad entry point";
    if (h->min_os > VK_OSVER) return "needs a newer VotkaOS";
    return 0;
}
static int ensure_dir(const char *path) { int d = resolve(path); if (d >= 0) return fs[d].dir; return create(path, 1) >= 0; }
static int lib_node(const char *name) {
    char p[40] = "/lib/"; scat(p, name, 40); scat(p, ".vkl", 40);
    int f = resolve(p);
    return f >= 0 && !fs[f].dir ? f : -1;
}
static u32 installed_ver(const char *name) {
    int f = lib_node(name);
    if (f < 0 || vkl_check((u8 *)fs[f].data, fs[f].size)) return 0;
    return ((struct vkl_header *)fs[f].data)->version;
}
/* part k of a plugin: NAME.vkl, NAME.v1, NAME.v2 ... */
static void part_path(char *p, const char *name, int k) {
    scopy(p, "/lib/", 40); scat(p, name, 40);
    if (!k) { scat(p, ".vkl", 40); return; }
    char n[8] = ".v"; port_str(n + 2, k); scat(p, n, 40);
}
static void drop_parts(const char *name, int from) {
    for (int k = from; k < VKL3_MAX / DATAN; k++) { char p[40]; part_path(p, name, k); int f = resolve(p); if (f >= 0 && !fs[f].dir) fs[f].used = 0; }
}
/* API 2 plugins need 8 MB of memory; the BIOS keeps the size in the CMOS */
static int big_memory(void) { return (cmos(0x31) << 8 | cmos(0x30)) >= (int)((VKL2_BASE + VKL2_MEM - 0x100000u) / 1024); }
/* writes the plugin into /lib; keeps the old one when there is no room */
static int save_parts(const char *name, const u8 *d, int n) {
    int need = (n + DATAN - 1) / DATAN, room = 0;
    for (int i = 1; i < MAXN; i++) room += !fs[i].used;
    for (int k = 0; k < VKL3_MAX / DATAN; k++) { char p[40]; part_path(p, name, k); room += resolve(p) >= 0; }
    if (room < need) return 0;
    drop_parts(name, 0);
    for (int k = 0; k < need; k++) {
        char p[40]; part_path(p, name, k);
        int f = create(p, 0), len = n - k * DATAN; if (len > DATAN) len = DATAN;
        if (f < 0) { drop_parts(name, 0); return 0; }
        memcpy(fs[f].data, d + k * DATAN, len); fs[f].size = len; fs[f].mode = 0755;
    }
    return 1;
}
/* db lines: "name approved|link\n" */
static void db_set(const char *name, const char *kind) {
    static char out[DATAN];
    ensure_dir("/etc");
    int f = resolve("/etc/vk.db"), n = 0;
    if (f < 0) f = create("/etc/vk.db", 0);
    if (f < 0) return;
    const char *s = fs[f].data;
    while (*s) {
        const char *eol = s; while (*eol && *eol != '\n') eol++;
        int nl = slen(name);
        int mine = eol - s > nl && starts(s, name) && s[nl] == ' ';
        if (!mine && n + (eol - s) + 1 < DATAN - 64) { memcpy(out + n, s, eol - s); n += eol - s; out[n++] = '\n'; }
        s = *eol ? eol + 1 : eol;
    }
    if (kind) { out[n] = 0; scat(out, name, DATAN); scat(out, " ", DATAN); scat(out, kind, DATAN); scat(out, "\n", DATAN); n = slen(out); }
    memcpy(fs[f].data, out, n); fs[f].data[n] = 0; fs[f].size = n; now(&fs[f].mtime);
}
static const char *db_kind(const char *name) {
    int f = resolve("/etc/vk.db");
    if (f < 0) return "?";
    const char *s = fs[f].data; int nl = slen(name);
    while (*s) {
        const char *eol = s; while (*eol && *eol != '\n') eol++;
        if (eol - s > nl && starts(s, name) && s[nl] == ' ') return s[nl + 1] == 'l' ? "link" : "approved";
        s = *eol ? eol + 1 : eol;
    }
    return "?";
}

/* ---------- run a plugin ---------- */
static void api_cleanup(void);                              /* shell/api.c */
static int vk_run(const char *name, int argc, char **argv) {
    int f = lib_node(name);
    if (f < 0) return 0;
    const char *e = vkl_check((u8 *)fs[f].data, fs[f].size);
    if (e) { vk_err(name, e); return 1; }
    const struct vkl_header *h = (const struct vkl_header *)fs[f].data;
    u32 entry = h->entry;
    static int running;
    if (running) { vk_err(name, "another plugin is still running"); return 1; }
    if (h->api > 1) {
        if (!big_memory()) { vk_err(name, "needs a machine with 8 MB of memory"); return 1; }
        int size = h->end - VKL2_BASE;
        memset((void *)VKL2_BASE, 0, VKL2_MEM);
        for (int k = 0; k * DATAN < size; k++) {
            char p[40]; part_path(p, name, k); int g = resolve(p), len = size - k * DATAN; if (len > DATAN) len = DATAN;
            if (g < 0 || fs[g].size != len) { vk_err(name, "a part of the plugin is missing, install it again"); return 1; }
            memcpy((void *)(VKL2_BASE + k * DATAN), fs[g].data, len);
        }
        int (*big)(const struct vk_api *, int, char **) = (int (*)(const struct vk_api *, int, char **))entry;
        npit_init(); running = 1; status = big(&vkapi, argc, argv) & 255; running = 0;
        api_cleanup();
        return 1;
    }
    memcpy(nm->vklsave, (void *)VKL_BASE, VKL_MEM);        /* the plugin area overlaps kernel memory: put it back afterwards */
    memset((void *)VKL_BASE, 0, VKL_MEM);
    memcpy((void *)VKL_BASE, fs[f].data, fs[f].size);
    int (*main_)(const struct vk_api *, int, char **) = (int (*)(const struct vk_api *, int, char **))entry;
    running = 1; main_(&vkapi, argc, argv); running = 0;
    memcpy((void *)VKL_BASE, nm->vklsave, VKL_MEM);
    return 1;
}

/* ---------- install ---------- */
static int confirm(const char *word) {
    char in[16];
    ask("", in, 16, 0);
    return seq(in, word);
}
static void vk_install(const char *name, const char *link, int force) {
    char url[208]; const char *kind = "approved"; struct entry *en = 0;
    if (!ensure_dir("/lib")) { vk_err("/lib", "cannot create directory"); return; }
    if (!link) {
        if (!validname(name)) { vk_err(name, "bad library name (a-z, 0-9, - and _)"); return; }
        print("Reading the library list...\n");
        const char *e = vk_load_index();
        if (e) { vk_err(0, e); return; }
        en = find_entry(name);
        if (!en) { vk_err(name, "not in the approved list (see 'vk list'). Use: vk install NAME -l LINK"); return; }
        if (seq(en->status, "soon")) { vk_err(name, "not released yet (status: soon)"); return; }
        if (en->minos > VK_OSVER) { print("vk: "); print(name); print(" needs VotkaOS "); print_ver(en->minos); print(" or newer\n"); return; }
        if (seq(en->status, "beta")) { color = 0x0E; print("Note: this library is still in beta.\n"); color = textcolor; }
        if (seq(en->status, "deprecated")) { color = 0x0E; print("Note: this library is deprecated.\n"); color = textcolor; }
        u32 have = installed_ver(name);
        if (have == en->ver && !force) {
            print(name); print(" "); print_ver(have); print(" is already installed and up to date (use -f to reinstall).\n"); return;
        }
        entry_url(en, url);
    } else {
        kind = "link";
        scopy(url, link, sizeof url);
        color = 0x0C;
        print("WARNING: this link is NOT in the approved list. Nobody from VotkaOS checked it.\n");
        print("A plugin runs with full control of the machine and can erase your disk.\n");
        print("Only continue if you trust the author. Type YES to download: ");
        color = textcolor;
        if (!confirm("YES")) { print("Cancelled.\n"); return; }
    }
    print("Downloading "); print(url); putc_('\n');
    int n = 0, big = big_memory();
    u8 *d = big ? (u8 *)VKL2_BASE : dl;                     /* the plugin area is free now */
    const char *e = vk_fetch(url, d, big ? VKL3_MAX : VKL_MAX, &n);
    putc_('\n');
    if (e) { vk_err(name, e); return; }
    e = vkl_check(d, n);
    if (!e && ((const struct vkl_header *)d)->api > 1 && ((const struct vkl_header *)d)->end - VKL2_BASE != (u32)n) e = "the download is not complete";
    if (e) { vk_err(name, e); return; }
    const struct vkl_header *h = (const struct vkl_header *)d;
    char real[16]; scopy(real, h->name, 16);
    if (name && !seq(real, name)) { vk_err(name, "the file is a different plugin (its name is not the same)"); return; }
    if (en && h->version != en->ver) {
        color = 0x0E; print("Note: file version "); print_ver(h->version); print(" differs from the list ("); print_ver(en->ver); print(")\n"); color = textcolor;
    }
    if (!save_parts(real, d, n)) { vk_err(real, "no free space in the filesystem"); return; }
    db_set(real, kind);
    print("Installed "); print(real); putc_(' '); print_ver(h->version);
    print(seq(kind, "link") ? "  [unverified]\n" : "\n");
    print("Run it with: "); print(real); putc_('\n');
}

static void vk_remove(const char *name) {
    int f = validname(name) ? lib_node(name) : -1;
    if (f < 0) { vk_err(name, "not installed"); return; }
    drop_parts(name, 0); db_set(name, 0);
    print("Removed "); print(name); putc_('\n');
}

static void vk_installed(void) {
    int dir = resolve("/lib"), l[MAXN], n = dir >= 0 ? list(dir, l) : 0, any = 0;
    for (int i = 0; i < n; i++) {
        int sl = slen(fs[l[i]].name);
        if (fs[l[i]].dir || sl < 5 || !seq(fs[l[i]].name + sl - 4, ".vkl")) continue;
        char name[NAMEN]; scopy(name, fs[l[i]].name, sl - 3);
        u32 v = installed_ver(name);
        if (!v) continue;
        any = 1;
        pad(name, 14); pad_ver(v, 10); print(db_kind(name)); putc_('\n');
    }
    if (!any) print("No plugins installed. Try 'vk list'.\n");
}

static void vk_list(void) {
    print("Reading the library list...\n");
    const char *e = vk_load_index();
    if (e) { vk_err(0, e); return; }
    if (!nidx) { print("The list is empty.\n"); return; }
    color = 0x0E; pad("NAME", 14); pad("INSTALLED", 11); pad("LATEST", 10); pad("STATUS", 12); print("NOTE\n"); color = textcolor;
    for (int i = 0; i < nidx; i++) {
        struct entry *en = &idx[i]; u32 have = installed_ver(en->name);
        pad(en->name, 14);
        if (have) pad_ver(have, 11); else pad("-", 11);
        pad_ver(en->ver, 10); pad(en->status, 12);
        if (seq(en->status, "soon")) print("not released yet");
        else if (en->minos > VK_OSVER) { print("needs VotkaOS "); print_ver(en->minos); }
        else if (!have) print("not installed");
        else if (have == en->ver) print("up to date");
        else if (have < en->ver) print("update available");
        else print("newer than the list");
        putc_('\n');
    }
}

static void vk_info(const char *name) {
    print("Reading the library list...\n");
    const char *e = vk_load_index();
    if (e) { vk_err(0, e); return; }
    struct entry *en = find_entry(name ? name : "");
    if (!en) { vk_err(name, "not in the approved list"); return; }
    print("Name:      "); print(en->name);
    print("\nVersion:   "); print_ver(en->ver);
    print("\nStatus:    "); print(en->status);
    print("\nNeeds OS:  VotkaOS "); print_ver(en->minos);
    print(en->minos <= VK_OSVER ? " (ok)" : " (your system is older)");
    print("\nSource:    "); print(seq(en->src, "libs") ? "github.com/VotkaOS/libs" : en->src);
    print("\nAbout:     "); print(en->desc);
    u32 have = installed_ver(en->name);
    print("\nInstalled: "); if (have) print_ver(have); else print("no");
    putc_('\n');
}

static void vk_update(void) {
    print("Reading the library list...\n");
    const char *e = vk_load_index();
    if (e) { vk_err(0, e); return; }
    int did = 0;
    struct entry copy[48]; int nc = nidx; memcpy(copy, idx, sizeof(struct entry) * nidx);
    for (int i = 0; i < nc; i++) {
        u32 have = installed_ver(copy[i].name);
        if (!have || have >= copy[i].ver || seq(copy[i].status, "soon") || copy[i].minos > VK_OSVER) continue;
        if (seq(db_kind(copy[i].name), "link")) continue;      /* user's own link: never replaced by a list entry */
        did = 1;
        vk_install(copy[i].name, 0, 0);
    }
    if (!did) print("Everything is up to date.\n");
}

static void vk_usage(void) {
    print("vk - library (plugin) manager\n"
          "  vk list                    approved libraries, versions and status\n"
          "  vk info NAME               details of one library\n"
          "  vk install NAME [-f]       download and install (or update) an approved library\n"
          "  vk install NAME -l LINK    install from any link (NOT approved, asks YES)\n"
          "  vk install -l LINK         same, the name is read from the file\n"
          "  vk update                  update every installed approved library\n"
          "  vk installed               what is installed here\n"
          "  vk remove NAME             uninstall\n"
          "  vk run NAME [ARGS]         run (or just type NAME)\n"
          "  vk mirror [URL/|-]         show / set / remove another place to read the libs list from\n"
          "Downloads use the built-in network (type 'ifconfig'). http:// and https:// work;\n"
          "HTTPS is encrypted but the server certificate is not checked yet.\n");
}

static void vk_cmd(int argc, char **argv) {
    const char *sub = argc > 1 ? argv[1] : "help";
    const char *link = 0, *name = 0; int force = 0, bad = 0;
    for (int i = 2; i < argc; i++) {
        if (seq(argv[i], "-l")) { if (i + 1 < argc && !link) link = argv[++i]; else bad = 1; }
        else if (seq(argv[i], "-f")) force = 1;
        else if (!name) name = argv[i];
        else if (!link && seq(sub, "install") && !bad && !(argv[i][0] == '-')) bad = 1;
    }
    /* "vk install NAME -l LINK" and "vk install -l LINK" */
    if (capture && (seq(sub, "install") || seq(sub, "update") || seq(sub, "remove"))) { vk_err(0, "cannot be piped"); return; }
    if (seq(sub, "list") || seq(sub, "ls")) vk_list();
    else if (seq(sub, "installed")) vk_installed();
    else if (seq(sub, "info")) { if (!name) vk_err(0, "usage: vk info NAME"); else vk_info(name); }
    else if (seq(sub, "install") || seq(sub, "add")) {
        if (bad) vk_err(0, "usage: vk install NAME [-f]   or   vk install [NAME] -l LINK");
        else if (link) vk_install(name, link, force);
        else if (!name) vk_err(0, "usage: vk install NAME [-f]   or   vk install [NAME] -l LINK");
        else vk_install(name, 0, force);
    }
    else if (seq(sub, "update") || seq(sub, "upgrade")) vk_update();
    else if (seq(sub, "remove") || seq(sub, "rm") || seq(sub, "uninstall")) { if (!name) vk_err(0, "usage: vk remove NAME"); else vk_remove(name); }
    else if (seq(sub, "run")) { if (!name || !validname(name) || !vk_run(name, argc - 2, argv + 2)) vk_err(name, "not installed"); }
    else if (seq(sub, "mirror")) vk_mirror(name);
    else if (seq(sub, "help") || seq(sub, "-h") || seq(sub, "--help")) vk_usage();
    else { vk_err(sub, "unknown command"); vk_usage(); }
}
