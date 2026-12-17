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

/* ---------- strings ---------- */
void *memset(void *d, int c, __SIZE_TYPE__ n) { u8 *p = d; while (n--) *p++ = c; return d; }
void *memmove(void *d, const void *s, __SIZE_TYPE__ n) {
    u8 *a = d; const u8 *b = s;
    if (a < b) while (n--) *a++ = *b++;
    else while (n--) a[n] = b[n];
    return d;
}
void *memcpy(void *d, const void *s, __SIZE_TYPE__ n) { return memmove(d, s, n); }
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int scmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (u8)*a - (u8)*b; }
static int seq(const char *a, const char *b) { return scmp(a, b) == 0; }
static int starts(const char *s, const char *pre) { while (*pre) if (*s++ != *pre++) return 0; return 1; }
static void scopy(char *d, const char *s, int max) { int i = 0; while (s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0; }
static int atoi_(const char *s) { int n = 0; while (*s >= '0' && *s <= '9') n = n * 10 + *s++ - '0'; return n; }
static char lower(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

/* ---------- screen ---------- */
#define W 80
#define H 25
static volatile u16 *vga = (volatile u16 *)0xB8000;
static int cx, cy, scrolled;
static u8 color = 0x0A;

static void cursor(void) {
    u16 pos = cy * W + cx;
    outb(0x3D4, 14); outb(0x3D5, pos >> 8);
    outb(0x3D4, 15); outb(0x3D5, pos & 0xFF);
}
static void cell(int x, int y, char c, u8 col) { vga[y * W + x] = (col << 8) | (u8)c; }
static void clear(void) {
    for (int i = 0; i < W * H; i++) vga[i] = (color << 8) | ' ';
    cx = cy = 0; cursor();
}
static void scroll(void) {
    for (int i = 0; i < (H - 1) * W; i++) vga[i] = vga[i + W];
    for (int x = 0; x < W; x++) cell(x, H - 1, ' ', color);
    cy = H - 1; scrolled++;
}
static void vputc(char c) {
    if (c == '\n') { cx = 0; cy++; }
    else if (c == '\t') { do vputc(' '); while (cx % 8); return; }
    else { cell(cx, cy, c, color); if (++cx == W) { cx = 0; cy++; } }
    if (cy >= H) scroll();
    cursor();
}

/* output goes to the screen, or into a buffer for pipes and redirection */
#define OUTMAX 8192
static char *capture;
static int caplen;
static void putc_(char c) {
    if (!capture) vputc(c);
    else if (caplen < OUTMAX - 1) { capture[caplen++] = c; capture[caplen] = 0; }
}
static void print(const char *s) { while (*s) putc_(*s++); }
static void printn(int v) {
    char b[12]; int n = 0; u32 u = v;
    if (v < 0) { putc_('-'); u = -v; }
    do { b[n++] = '0' + u % 10; u /= 10; } while (u);
    while (n) putc_(b[--n]);
}
static void print2(int v) { putc_('0' + v / 10 % 10); putc_('0' + v % 10); }
static void err(const char *cmd, const char *what, const char *msg) {
    char *c = capture; capture = 0;          /* errors always go to the screen */
    print(cmd); print(": "); if (what) { print(what); print(": "); } print(msg); putc_('\n');
    capture = c;
}

/* ---------- clock (CMOS) ---------- */
static u8 cmos(u8 r) { outb(0x70, r); return inb(0x71); }
static int bcd(u8 v) { return (v & 15) + (v >> 4) * 10; }
struct tm { int s, m, h, day, mon, year; };
static void rawnow(struct tm *t) {
    while (cmos(0x0A) & 0x80) ;
    t->s = bcd(cmos(0)); t->m = bcd(cmos(2)); t->h = bcd(cmos(4) & 0x7F);
    t->day = bcd(cmos(7)); t->mon = bcd(cmos(8)); t->year = 2000 + bcd(cmos(9));
}
static int tzmin;                       /* offset added to the hardware clock, in minutes */
static int mdays(int y, int m) {
    static const int d[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return d[(m + 11) % 12] + (m == 2 && y % 4 == 0);
}
static void now(struct tm *t) {
    rawnow(t);
    int m = t->h * 60 + t->m + tzmin;
    if (m < 0) {
        m += 1440;
        if (--t->day < 1) { if (--t->mon < 1) { t->mon = 12; t->year--; } t->day = mdays(t->year, t->mon); }
    } else if (m >= 1440) {
        m -= 1440;
        if (++t->day > mdays(t->year, t->mon)) { t->day = 1; if (++t->mon > 12) { t->mon = 1; t->year++; } }
    }
    t->h = m / 60; t->m = m % 60;
}
static int daysec(void) { struct tm t; rawnow(&t); return t.h * 3600 + t.m * 60 + t.s; }
static int boot_sec;

/* ---------- keyboard ---------- */
enum { K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_DEL, K_CTRL = 512 };
static const char map[58] = {0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
    'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' '};
static const char smap[58] = {0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
    'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,'A','S','D','F','G','H','J','K','L',':','"','~',
    0,'|','Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '};

static int getkey(void) {
    static int shift, ctrl, caps, ext;
    for (;;) {
        while (!(inb(0x64) & 1)) ;
        u8 sc = inb(0x60);
        if (sc == 0xE0) { ext = 1; continue; }
        int e = ext; ext = 0;
        int up = sc & 0x80; sc &= 0x7F;
        if (sc == 0x2A || sc == 0x36) { if (!e) shift = !up; continue; }
        if (sc == 0x1D) { ctrl = !up; continue; }
        if (up) continue;
        if (sc == 0x3A) { caps = !caps; continue; }
        if (sc == 0x48) return K_UP;
        if (sc == 0x50) return K_DOWN;
        if (sc == 0x4B) return K_LEFT;
        if (sc == 0x4D) return K_RIGHT;
        if (sc == 0x47) return K_HOME;
        if (sc == 0x4F) return K_END;
        if (sc == 0x53) return K_DEL;
        if (sc == 0x1C) return '\n';
        if (sc >= 58 || !map[sc]) continue;
        char c = shift ? smap[sc] : map[sc];
        if (caps && lower(c) >= 'a' && lower(c) <= 'z') c ^= 32;
        return ctrl ? K_CTRL + lower(c) : c;
    }
}

/* ---------- filesystem ---------- */
#define MAXN 128
#define NAMEN 32
#define DATAN 4096
struct node { char name[NAMEN]; int parent, dir, used, mode, size; struct tm mtime; char data[DATAN]; };
#define FSSEC ((sizeof(struct node) * MAXN + 511) / 512)
static u8 fsmem[FSSEC * 512] __attribute__((aligned(4)));
static struct node *const fs = (struct node *)fsmem;

#define MAGIC 0x314B5456u   /* "VTK1" */
static union {
    struct { u32 magic; char user[16], host[16]; int tz, utc; u32 pass; } c;
    u8 raw[512];
} conf;
#define cfg conf.c
static int cwd, oldcwd;

static int mknode(const char *name, int parent, int dir) {
    if (!*name || slen(name) >= NAMEN || seq(name, ".") || seq(name, "..")) return -1;
    for (int i = 1; i < MAXN; i++) if (!fs[i].used) {
        memset(&fs[i], 0, sizeof fs[i]);
        scopy(fs[i].name, name, NAMEN);
        fs[i].parent = parent; fs[i].dir = dir; fs[i].used = 1;
        fs[i].mode = dir ? 0755 : 0644; now(&fs[i].mtime);
        return i;
    }
    return -1;
}
static int child(int dir, const char *name) {
    for (int i = 1; i < MAXN; i++)
        if (fs[i].used && fs[i].parent == dir && seq(fs[i].name, name)) return i;
    return -1;
}
static int resolve(const char *path) {
    if (!*path) return -1;
    int cur = (*path == '/') ? 0 : cwd;
    if (*path == '~') { cur = child(0, "home"); if (cur >= 0) cur = child(cur, cfg.user); path++; if (cur < 0) return -1; }
    while (*path) {
        while (*path == '/') path++;
        if (!*path) break;
        char part[NAMEN]; int n = 0;
        while (*path && *path != '/') { if (n >= NAMEN - 1) return -1; part[n++] = *path++; }
        part[n] = 0;
        if (!fs[cur].dir) return -1;
        if (seq(part, "..")) cur = fs[cur].parent;
        else if (!seq(part, ".")) { cur = child(cur, part); if (cur < 0) return -1; }
    }
    return cur;
}
/* split "a/b/c" into parent dir of c and the name "c" */
static int parent_of(const char *path, char *name) {
    char buf[256]; scopy(buf, path, sizeof buf);
    int n = slen(buf);
    while (n > 1 && buf[n - 1] == '/') buf[--n] = 0;
    int k = n - 1;
    while (k >= 0 && buf[k] != '/') k--;
    if (slen(buf + k + 1) >= NAMEN) return -1;
    scopy(name, buf + k + 1, NAMEN);
    if (k < 0) return cwd;
    if (k == 0) return 0;
    buf[k] = 0;
    int d = resolve(buf);
    return (d >= 0 && fs[d].dir) ? d : -1;
}
static int create(const char *path, int dir) {
    char name[NAMEN]; int p = parent_of(path, name);
    return p < 0 ? -1 : mknode(name, p, dir);
}
static void fwrite_(int f, const char *s, int append) {
    int n = append ? fs[f].size : 0;
    while (*s && n < DATAN - 1) fs[f].data[n++] = *s++;
    fs[f].data[n] = 0; fs[f].size = n; now(&fs[f].mtime);
    if (*s) err("write", fs[f].name, "file full (4 KB max)");
}
static void fullpath(int n, char *out) {
    if (n == 0) { out[0] = '/'; out[1] = 0; return; }
    int stack[MAXN], d = 0, len = 0;
    for (int i = n; i; i = fs[i].parent) stack[d++] = i;
    while (d) {
        const char *s = fs[stack[--d]].name;
        if (len < 250) out[len++] = '/';
        while (*s && len < 254) out[len++] = *s++;
    }
    out[len] = 0;
}
static int inside(int n, int dir) { for (;;) { if (n == dir) return 1; if (!n) return 0; n = fs[n].parent; } }
static void rm_tree(int n) {
    for (int i = 1; i < MAXN; i++) if (fs[i].used && fs[i].parent == n) rm_tree(i);
    fs[n].used = 0;
}
static int has_children(int n) { for (int i = 1; i < MAXN; i++) if (fs[i].used && fs[i].parent == n) return 1; return 0; }
static int copy_tree(int src, int parent, const char *name) {
    int d = child(parent, name);
    if (d < 0) d = mknode(name, parent, fs[src].dir);
    if (d < 0 || d == src || fs[d].dir != fs[src].dir) return -1;
    if (!fs[src].dir) { memcpy(fs[d].data, fs[src].data, DATAN); fs[d].size = fs[src].size; fs[d].mode = fs[src].mode; return 0; }
    for (int i = 1; i < MAXN; i++)
        if (fs[i].used && fs[i].parent == src && copy_tree(i, d, fs[i].name) < 0) return -1;
    return 0;
}
/* children of a dir, sorted by name */
static int list(int dir, int *out) {
    int n = 0;
    for (int i = 1; i < MAXN; i++) if (fs[i].used && fs[i].parent == dir) {
        int j = n++;
        while (j > 0 && scmp(fs[out[j - 1]].name, fs[i].name) > 0) { out[j] = out[j - 1]; j--; }
        out[j] = i;
    }
    return n;
}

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

/* ---------- setup ---------- */
static int getkey(void);
static void ask(const char *q, char *out, int max, int hide) {
    int n = 0;
    print(q);
    for (;;) {
        int k = getkey();
        if (k == '\n') break;
        if (k == '\b') {
            if (n) { n--; if (cx) cx--; else { cx = W - 1; cy--; } cell(cx, cy, ' ', color); cursor(); }
        } else if (k >= ' ' && k < 127 && n < max - 1) { out[n++] = k; putc_(hide ? '*' : k); }
    }
    out[n] = 0; putc_('\n');
}
static u32 hash(const char *s) { u32 h = 2166136261u; while (*s) h = (h ^ (u8)*s++) * 16777619u; return h ? h : 1; }
static void askname(const char *q, char *out, const char *def) {
    for (;;) {
        ask(q, out, 16, 0);
        if (!*out) { scopy(out, def, 16); return; }
        int ok = 1;
        for (char *p = out; *p; p++) {
            *p = lower(*p);
            if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_')) ok = 0;
        }
        if (ok) return;
        print("Use only a-z, 0-9, - and _\n");
    }
}
static void askpass(void) {
    char a[32], b[32];
    for (;;) {
        ask("Password (empty = none): ", a, 32, 1);
        if (!*a) { cfg.pass = 0; return; }
        ask("Repeat password: ", b, 32, 1);
        if (seq(a, b)) { cfg.pass = hash(a); return; }
        print("Passwords do not match.\n");
    }
}
static int parse_tz(const char *s, int *out) {
    int sign = 1, h = 0, m = 0, n = 0;
    if (*s == '+' || *s == '-') sign = *s++ == '-' ? -1 : 1;
    while (*s >= '0' && *s <= '9' && n < 3) { h = h * 10 + *s++ - '0'; n++; }
    if (*s == ':') { s++; while (*s >= '0' && *s <= '9' && m < 100) m = m * 10 + *s++ - '0'; }
    if (!n || *s || h > 14 || m > 59) return 0;
    *out = sign * (h * 60 + m); return 1;
}
static void asktz(void) {
    static const char *names[] = { "Tehran +3:30", "UTC / London", "Berlin / Geneva +1", "Istanbul +3", "Dubai +4", "New York -5" };
    static const int off[] = { 210, 0, 60, 180, 240, -300 };
    char in[16];
    print("Time zone (no automatic summer time):\n");
    for (int i = 0; i < 6; i++) { print("  "); printn(i + 1); print(") "); print(names[i]); putc_('\n'); }
    print("  or type an offset like +5:30\n");
    int tz = 210;
    for (;;) {
        ask("Choice [1]: ", in, 16, 0);
        if (!*in) break;
        if ((in[0] == '+' || in[0] == '-') && parse_tz(in, &tz)) break;
        if (in[0] >= '1' && in[0] <= '6' && !in[1]) { tz = off[in[0] - '1']; break; }
        print("Invalid choice.\n");
    }
    ask("Is the hardware clock UTC? (y = VM default, n = Windows PC) [y]: ", in, 16, 0);
    cfg.utc = lower(in[0]) != 'n';
    cfg.tz = tz;
    /* a local-time clock already shows the right time */
    tzmin = cfg.utc ? tz : 0;
    struct tm t; now(&t);
    print("Local time: "); print2(t.h); putc_(':'); print2(t.m); putc_('\n');
}
static void install(void) {
    static u8 sec[512];
    extern u8 bootsec[];
    u32 ksect = *(u16 *)0x7DFC;
    if (disk_sectors < 8192) { err("install", 0, "no usable IDE/ATA hard disk (4 MB or more) found"); return; }
    if (!installed) {
        int used = 0;
        if (!ata_rw(0, sec, 0)) { err("install", 0, "cannot read disk"); return; }
        for (int i = 0; i < 512; i++) used |= sec[i];
        print("Disk size: "); printn(disk_sectors / 2048); print(" MB\n");
        if (used) {                       /* never wipe a disk with data without asking */
            color = 0x0C;
            print("WARNING: this disk is NOT empty. Its data and operating system will be lost!\n");
            print("Type ERASE to install VotkaOS on this disk: ");
            color = 0x0A;
            char in[16]; ask("", in, 16, 0);
            if (!seq(in, "ERASE")) { print("Install cancelled.\n"); return; }
        }
    }
    print("Installing...\n");
    memcpy(sec, bootsec, 512);
    u8 *e = sec + 446;                          /* one active partition entry, for picky BIOSes */
    e[0] = 0x80; e[4] = 0x7F; e[8] = 1; e[13] = 0x20;
    int ok = ata_rw(0, sec, 1);
    for (u32 i = 0; ok && i < ksect; i++) ok = ata_rw(1 + i, (u8 *)0x400000 + i * 512, 1);
    cfg.magic = MAGIC;
    if (ok) ok = save(1);
    installed = ok;
    if (ok) print("Done. Remove the floppy/CD and reboot. Your files are saved automatically.\n");
    else err("install", 0, "disk write failed");
}

/* ---------- commands ---------- */
static const char *cmds[] = { "cal","cat","cd","chmod","clear","cp","date","df","du","echo","find","free","grep","halt",
    "head","help","hexdump","history","hostname","ls","man","mkdir","mv","nano","nl","poweroff","pwd","reboot","rev",
    "rm","rmdir","seq","shutdown","sleep","sort","stat","tac","tail","touch","tree","type","uname","uniq","uptime",
    "wc","which","whoami","write","sync","install","passwd","timezone", 0 };
static const char *help[] = {
    "cal", "show this month", "cat", "cat FILE...  print files", "cd", "cd [DIR|-|~|..]", "chmod", "chmod 755 FILE",
    "clear", "clear the screen", "cp", "cp [-r] SRC DST", "date", "date and time", "df", "filesystem usage",
    "du", "du [DIR]  size in bytes", "echo", "echo TEXT [> FILE | >> FILE]", "find", "find [DIR] [-name PART]",
    "free", "file memory usage", "grep", "grep [-i] [-n] TEXT [FILE]", "halt", "stop the machine",
    "head", "head [-n N] [FILE]", "help", "list commands", "hexdump", "hexdump [FILE]", "history", "history [-c]",
    "hostname", "machine name", "ls", "ls [-a] [-l] [DIR]", "man", "man COMMAND", "mkdir", "mkdir [-p] DIR...",
    "mv", "mv SRC DST", "nano", "nano FILE  (Ctrl+S save, Ctrl+X exit)", "nl", "number lines",
    "poweroff", "turn off (QEMU/VirtualBox; VMware halts)", "pwd", "current directory", "reboot", "restart",
    "rev", "reverse each line", "rm", "rm [-r] [-f] PATH...", "rmdir", "remove empty directory",
    "seq", "seq [FIRST] LAST", "shutdown", "same as poweroff", "sleep", "sleep SECONDS", "sort", "sort [-r] [FILE]",
    "stat", "file details", "tac", "lines in reverse order", "tail", "tail [-n N] [FILE]", "touch", "touch FILE...",
    "tree", "tree [DIR]", "type", "type COMMAND", "uname", "uname [-a]", "uniq", "drop repeated lines",
    "uptime", "time since boot", "wc", "wc [-l|-w|-c] [FILE]", "which", "which COMMAND", "whoami", "current user",
    "write", "write FILE TEXT...", "sync", "save to disk now", "install", "install to hard disk (or update the system)",
    "passwd", "change password", "timezone", "change time zone", 0 };

static int iscmd(const char *s) { for (int i = 0; cmds[i]; i++) if (seq(cmds[i], s)) return 1; return 0; }

#define HISTN 50
static char hist[HISTN][256];
static int nhist;

static void delay_sec(int n) {
    int last = daysec();
    while (n > 0) { int s = daysec(); if (s != last) { last = s; n--; } }
}
static void halt(void) { print("System halted. You can turn off the machine now.\n"); for (;;) __asm__ volatile("cli; hlt"); }

static void nano(const char *path) {
    static char b[DATAN];
    int f = resolve(path), len = 0, pos = 0, top = 0, dirty = 0;
    if (f >= 0 && fs[f].dir) { err("nano", path, "is a directory"); return; }
    if (f >= 0) { len = fs[f].size; memcpy(b, fs[f].data, len); }
    for (;;) {
        int x = 0, y = 0, px = 0, py = 0;
        for (int i = 0; i < pos; i++) { if (b[i] == '\n' || px == W - 1) { px = 0; py++; } else px++; }
        if (py < top) top = py;
        if (py >= top + H - 2) top = py - (H - 3);
        clear();
        for (int i = 0; path[i] && i < W; i++) cell(i, 0, path[i], 0x70);
        for (int i = 0; i < len; i++) {
            if (y >= top && y < top + H - 2 && b[i] != '\n') cell(x, y - top + 1, b[i], color);
            if (b[i] == '\n' || x == W - 1) { x = 0; y++; } else x++;
        }
        const char *bar = dirty ? "Ctrl+S Save   Ctrl+X Exit   (modified)" : "Ctrl+S Save   Ctrl+X Exit";
        for (int i = 0; bar[i]; i++) cell(i, H - 1, bar[i], 0x70);
        cx = px; cy = py - top + 1; cursor();
        int k = getkey();
        if (k == K_CTRL + 'x') break;
        if (k == K_CTRL + 's') {
            if (f < 0) f = create(path, 0);
            if (f < 0) continue;
            memcpy(fs[f].data, b, len); fs[f].data[len] = 0; fs[f].size = len; now(&fs[f].mtime); dirty = 0; sync_();
        }
        else if (k == K_LEFT && pos > 0) pos--;
        else if (k == K_RIGHT && pos < len) pos++;
        else if (k == K_HOME) while (pos > 0 && b[pos - 1] != '\n') pos--;
        else if (k == K_END) while (pos < len && b[pos] != '\n') pos++;
        else if (k == K_UP || k == K_DOWN) {
            int s = pos; while (s > 0 && b[s - 1] != '\n') s--;
            int col = pos - s, t;
            if (k == K_UP) { if (!s) continue; t = s - 1; while (t > 0 && b[t - 1] != '\n') t--; }
            else { t = pos; while (t < len && b[t] != '\n') t++; if (t == len) continue; t++; }
            while (col-- && t < len && b[t] != '\n') t++;
            pos = t;
        }
        else if ((k == '\b' && pos > 0) || (k == K_DEL && pos < len)) {
            if (k == '\b') pos--;
            memmove(b + pos, b + pos + 1, len - pos - 1); len--; dirty = 1;
        }
        else if ((k == '\n' || (k >= ' ' && k < 127)) && len < DATAN - 1) {
            memmove(b + pos + 1, b + pos, len - pos); b[pos++] = k; len++; dirty = 1;
        }
    }
    clear();
}

/* text input of a filter: the named file, or what came through a pipe */
static const char *source(const char *cmd, const char *file, const char *in) {
    if (!file) { if (!in) err(cmd, 0, "missing file"); return in; }
    int f = resolve(file);
    if (f < 0 || fs[f].dir) { err(cmd, file, "no such file"); return 0; }
    return fs[f].data;
}
static int split_lines(const char *s, const char **line, int *len, int max) {
    int n = 0;
    while (*s && n < max) {
        line[n] = s; while (*s && *s != '\n') s++;
        len[n] = s - line[n]; n++; if (*s) s++;
    }
    return n;
}
static void putline(const char *s, int n) { while (n--) putc_(*s++); putc_('\n'); }
static int linecmp(const char *a, int al, const char *b, int bl) {
    for (int i = 0; i < al && i < bl; i++) if (a[i] != b[i]) return (u8)a[i] - (u8)b[i];
    return al - bl;
}

static void tree(int d, int depth) {
    int l[MAXN], n = list(d, l);
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < depth; k++) print("|   ");
        print("|-- "); print(fs[l[i]].name); print(fs[l[i]].dir ? "/\n" : "\n");
        if (fs[l[i]].dir) tree(l[i], depth + 1);
    }
}
static void find(int d, const char *prefix, const char *pat) {
    int hit = !pat;
    for (const char *s = fs[d].name; pat && *s; s++) if (starts(s, pat)) hit = 1;
    if (hit) { print(prefix); putc_('\n'); }
    int l[MAXN], n = list(d, l);
    for (int i = 0; i < n; i++) {
        char p[256]; scopy(p, prefix, 220);
        int k = slen(p); if (k && p[k - 1] != '/') p[k++] = '/';
        scopy(p + k, fs[l[i]].name, NAMEN);
        find(l[i], p, pat);
    }
}
static int du(int n) {
    int s = fs[n].size;
    for (int i = 1; i < MAXN; i++) if (fs[i].used && fs[i].parent == n) s += du(i);
    return s;
}
static void perms(int f) {
    putc_(fs[f].dir ? 'd' : '-');
    for (int b = 8; b >= 0; b--) putc_((fs[f].mode >> b & 1) ? "xwr"[b % 3] : '-');
}
static void when(struct tm *t) {
    printn(t->year); putc_('-'); print2(t->mon); putc_('-'); print2(t->day); putc_(' ');
    print2(t->h); putc_(':'); print2(t->m);
}

static void exec(int argc, char **argv, const char *in) {
    char *cmd = argv[0];
    /* collect options and plain arguments */
    char opt[128] = {0}; char *a[32]; int na = 0, num = 10; const char *pat = 0;
    int raw = seq(cmd, "echo") || seq(cmd, "write");
    for (int i = 1; i < argc; i++) {
        if (seq(cmd, "find") && seq(argv[i], "-name") && i + 1 < argc) pat = argv[++i];
        else if ((seq(cmd, "head") || seq(cmd, "tail")) && seq(argv[i], "-n") && i + 1 < argc) num = atoi_(argv[++i]);
        else if (!raw && argv[i][0] == '-' && argv[i][1]) for (char *o = argv[i] + 1; *o; o++) opt[*o & 127] = 1;
        else a[na++] = argv[i];
    }
    char *x = na ? a[0] : 0;

    if (seq(cmd, "help")) {
        for (int i = 0; cmds[i]; i++) { print(cmds[i]); for (int k = slen(cmds[i]); k < 10; k++) putc_(' '); }
        print("\nman NAME for details. Tab completes, Up/Down history. Pipes |, > and >> work.\n");
    }
    else if (seq(cmd, "man")) {
        for (int i = 0; x && help[i]; i += 2) if (seq(help[i], x)) { print(x); print(" - "); print(help[i + 1]); putc_('\n'); return; }
        err("man", x, "no manual entry");
    }
    else if (seq(cmd, "ls")) {
        int d = x ? resolve(x) : cwd;
        if (d < 0) { err("ls", x, "no such file or directory"); return; }
        int l[MAXN], n = 1; l[0] = d;
        if (fs[d].dir) n = list(d, l);
        if (opt['a'] && fs[d].dir) print(opt['l'] ? ".\n..\n" : ".  ..  ");
        for (int i = 0; i < n; i++) {
            int f = l[i];
            if (!opt['a'] && fs[f].name[0] == '.') continue;
            if (opt['l']) {
                perms(f); putc_(' '); print(cfg.user); putc_(' ');
                for (int v = fs[f].size; v < 1000; v = v ? v * 10 : 10) putc_(' ');
                printn(fs[f].size); putc_(' '); when(&fs[f].mtime); putc_(' ');
            }
            print(fs[f].name); if (fs[f].dir) putc_('/');
            print(opt['l'] || capture ? "\n" : "  ");
        }
        if (!opt['l'] && !capture) putc_('\n');
    }
    else if (seq(cmd, "cd")) {
        int back = x && seq(x, "-");
        int d = back ? oldcwd : resolve(x ? x : "~");
        if (d < 0 || !fs[d].used || !fs[d].dir) err("cd", x, "no such directory");
        else { oldcwd = cwd; cwd = d; if (back) { char p[256]; fullpath(d, p); print(p); putc_('\n'); } }
    }
    else if (seq(cmd, "pwd")) { char p[256]; fullpath(cwd, p); print(p); putc_('\n'); }
    else if (seq(cmd, "mkdir")) {
        if (!na) err(cmd, 0, "missing operand");
        for (int i = 0; i < na; i++) {
            if (opt['p']) {
                char part[256]; int n = slen(a[i]);
                for (int k = 1; k <= n && k < 255; k++) if (a[i][k] == '/' || !a[i][k]) {
                    scopy(part, a[i], k + 1);
                    if (resolve(part) < 0 && create(part, 1) < 0) { err(cmd, part, "cannot create"); break; }
                }
            } else if (resolve(a[i]) >= 0) err(cmd, a[i], "already exists");
            else if (create(a[i], 1) < 0) err(cmd, a[i], "cannot create");
        }
    }
    else if (seq(cmd, "touch")) {
        if (!na) err(cmd, 0, "missing operand");
        for (int i = 0; i < na; i++) {
            int f = resolve(a[i]);
            if (f >= 0) now(&fs[f].mtime);
            else if (create(a[i], 0) < 0) err(cmd, a[i], "cannot create");
        }
    }
    else if (seq(cmd, "rm") || seq(cmd, "rmdir")) {
        int dironly = seq(cmd, "rmdir");
        if (!na) err(cmd, 0, "missing operand");
        for (int i = 0; i < na; i++) {
            int f = resolve(a[i]);
            if (f < 0) { if (!opt['f']) err(cmd, a[i], "no such file or directory"); }
            else if (inside(cwd, f)) err(cmd, a[i], "directory is in use");
            else if (dironly && !fs[f].dir) err(cmd, a[i], "not a directory");
            else if (dironly && has_children(f)) err(cmd, a[i], "directory not empty");
            else if (!dironly && fs[f].dir && !opt['r']) err(cmd, a[i], "is a directory (use -r)");
            else rm_tree(f);
        }
    }
    else if (seq(cmd, "cp") || seq(cmd, "mv")) {
        if (na != 2) { err(cmd, 0, "usage: SRC DST"); return; }
        int s = resolve(a[0]), d = resolve(a[1]), p; char name[NAMEN];
        if (s <= 0) { err(cmd, a[0], "no such file or directory"); return; }
        if (d >= 0 && fs[d].dir) { p = d; scopy(name, fs[s].name, NAMEN); }
        else p = parent_of(a[1], name);
        if (p < 0 || !*name) { err(cmd, a[1], "bad destination"); return; }
        if (fs[s].dir && inside(p, s)) { err(cmd, a[1], "cannot copy a directory into itself"); return; }
        int t = child(p, name);
        if (t == s) { err(cmd, a[1], "same file"); return; }
        if (seq(cmd, "cp")) {
            if (fs[s].dir && !opt['r']) err(cmd, a[0], "is a directory (use -r)");
            else if (copy_tree(s, p, name) < 0) err(cmd, a[1], "copy failed");
        } else {
            if (t >= 0) {
                if (fs[t].dir != fs[s].dir || has_children(t) || inside(cwd, t)) { err(cmd, a[1], "cannot overwrite"); return; }
                fs[t].used = 0;
            }
            fs[s].parent = p; scopy(fs[s].name, name, NAMEN);
        }
    }
    else if (seq(cmd, "cat")) {
        if (!na) { if (in) print(in); else err(cmd, 0, "missing file"); }
        for (int i = 0; i < na; i++) {
            const char *s = source(cmd, a[i], in);
            if (s) { print(s); if (*s && s[slen(s) - 1] != '\n') putc_('\n'); }
        }
    }
    else if (seq(cmd, "echo")) { for (int i = 0; i < na; i++) { if (i) putc_(' '); print(a[i]); } putc_('\n'); }
    else if (seq(cmd, "write")) {
        if (!na) { err(cmd, 0, "usage: write FILE TEXT"); return; }
        int f = resolve(a[0]); if (f < 0) f = create(a[0], 0);
        if (f < 0 || fs[f].dir) { err(cmd, a[0], "cannot write"); return; }
        fwrite_(f, "", 0);
        for (int i = 1; i < na; i++) { if (i > 1) fwrite_(f, " ", 1); fwrite_(f, a[i], 1); }
        fwrite_(f, "\n", 1);
    }
    else if (seq(cmd, "head") || seq(cmd, "tail") || seq(cmd, "sort") || seq(cmd, "uniq") || seq(cmd, "tac") ||
             seq(cmd, "rev") || seq(cmd, "nl") || seq(cmd, "grep")) {
        int grep = seq(cmd, "grep");
        if (grep && !na) { err(cmd, 0, "usage: grep [-i] [-n] TEXT [FILE]"); return; }
        const char *s = source(cmd, na > grep ? a[grep] : 0, in);
        if (!s) return;
        static const char *ln[1024]; static int ll[1024];
        int n = split_lines(s, ln, ll, 1024);
        if (seq(cmd, "head")) for (int i = 0; i < n && i < num; i++) putline(ln[i], ll[i]);
        else if (seq(cmd, "tail")) for (int i = n > num ? n - num : 0; i < n; i++) putline(ln[i], ll[i]);
        else if (seq(cmd, "tac")) for (int i = n - 1; i >= 0; i--) putline(ln[i], ll[i]);
        else if (seq(cmd, "rev")) for (int i = 0; i < n; i++) { for (int k = ll[i] - 1; k >= 0; k--) putc_(ln[i][k]); putc_('\n'); }
        else if (seq(cmd, "nl")) for (int i = 0; i < n; i++) { printn(i + 1); putc_('\t'); putline(ln[i], ll[i]); }
        else if (seq(cmd, "uniq")) { for (int i = 0; i < n; i++) if (!i || linecmp(ln[i], ll[i], ln[i-1], ll[i-1])) putline(ln[i], ll[i]); }
        else if (seq(cmd, "sort")) {
            for (int i = 1; i < n; i++) {
                const char *l = ln[i]; int z = ll[i], j = i;
                while (j > 0 && linecmp(ln[j-1], ll[j-1], l, z) > 0) { ln[j] = ln[j-1]; ll[j] = ll[j-1]; j--; }
                ln[j] = l; ll[j] = z;
            }
            for (int i = 0; i < n; i++) { int k = opt['r'] ? n - 1 - i : i; putline(ln[k], ll[k]); }
        }
        else for (int i = 0; i < n; i++) {
            int m = slen(a[0]), hit = m == 0;
            for (int k = 0; k + m <= ll[i] && !hit; k++) {
                int j = 0;
                while (j < m && (opt['i'] ? lower(ln[i][k+j]) == lower(a[0][j]) : ln[i][k+j] == a[0][j])) j++;
                hit = j == m;
            }
            if (hit) { if (opt['n']) { printn(i + 1); putc_(':'); } putline(ln[i], ll[i]); }
        }
    }
    else if (seq(cmd, "wc")) {
        const char *s = source(cmd, x, in);
        if (!s) return;
        int l = 0, w = 0, c = 0, inw = 0, any = opt['l'] || opt['w'] || opt['c'];
        for (; s[c]; c++) {
            if (s[c] == '\n') l++;
            int sp = s[c] == ' ' || s[c] == '\n' || s[c] == '\t';
            if (!sp && !inw) w++;
            inw = !sp;
        }
        if (!any || opt['l']) { printn(l); putc_(' '); }
        if (!any || opt['w']) { printn(w); putc_(' '); }
        if (!any || opt['c']) { printn(c); putc_(' '); }
        if (x) print(x);
        putc_('\n');
    }
    else if (seq(cmd, "hexdump")) {
        const char *s = source(cmd, x, in);
        if (!s) return;
        int n = slen(s);
        for (int i = 0; i < n; i += 16) {
            print2(i / 100); print2(i % 100); print("  ");
            for (int k = i; k < i + 16 && k < n; k++) { putc_("0123456789abcdef"[(u8)s[k] >> 4]); putc_("0123456789abcdef"[s[k] & 15]); putc_(' '); }
            putc_('\n');
        }
    }
    else if (seq(cmd, "find")) {
        int d = x ? resolve(x) : cwd;
        if (d < 0) err(cmd, x, "no such file or directory"); else find(d, x ? x : ".", pat);
    }
    else if (seq(cmd, "tree")) {
        int d = x ? resolve(x) : cwd;
        if (d < 0 || !fs[d].dir) err(cmd, x, "no such directory"); else { print(x ? x : "."); putc_('\n'); tree(d, 0); }
    }
    else if (seq(cmd, "du")) {
        int d = x ? resolve(x) : cwd;
        if (d < 0) err(cmd, x, "no such file or directory"); else { printn(du(d)); putc_('\t'); print(x ? x : "."); putc_('\n'); }
    }
    else if (seq(cmd, "df") || seq(cmd, "free")) {
        int used = 1; for (int i = 1; i < MAXN; i++) used += fs[i].used;
        print(installed ? "Disk: " : "RAM disk: "); printn(used); putc_('/'); printn(MAXN); print(" files, ");
        printn(du(0)); print(" bytes used, "); printn((MAXN - used) * (DATAN / 1024)); print(" KB free\n");
    }
    else if (seq(cmd, "stat")) {
        int f = x ? resolve(x) : -1;
        if (f < 0) { err(cmd, x, "no such file or directory"); return; }
        print("  File: "); print(x); print("\n  Type: "); print(fs[f].dir ? "directory" : "file");
        print("\n  Size: "); printn(fs[f].size); print(" bytes\n  Mode: "); perms(f);
        print("\nModify: "); when(&fs[f].mtime); putc_('\n');
    }
    else if (seq(cmd, "chmod")) {
        int f = na == 2 ? resolve(a[1]) : -1, m = 0;
        for (char *s = x; s && *s; s++) { if (*s < '0' || *s > '7') { f = -1; break; } m = m * 8 + *s - '0'; }
        if (f < 0) err(cmd, 0, "usage: chmod 755 FILE"); else fs[f].mode = m & 0777;
    }
    else if (seq(cmd, "clear")) clear();
    else if (seq(cmd, "sync")) { if (installed) sync_(); else err(cmd, 0, "not installed, run 'install'"); }
    else if (seq(cmd, "install")) { if (capture) err(cmd, 0, "cannot be piped"); else install(); }
    else if (seq(cmd, "passwd") || seq(cmd, "timezone")) {
        if (capture) { err(cmd, 0, "cannot be piped"); return; }
        if (seq(cmd, "passwd")) askpass(); else asktz();
    }
    else if (seq(cmd, "history")) {
        if (opt['c']) nhist = 0;
        for (int i = 0; i < nhist; i++) { printn(i + 1); print("  "); print(hist[i]); putc_('\n'); }
    }
    else if (seq(cmd, "whoami")) { print(cfg.user); putc_('\n'); }
    else if (seq(cmd, "hostname")) { print(cfg.host); putc_('\n'); }
    else if (seq(cmd, "uname")) print(opt['a'] ? "VotkaOS 0.3 i386\n" : "VotkaOS\n");
    else if (seq(cmd, "date")) { struct tm t; now(&t); when(&t); putc_(':'); print2(t.s); putc_('\n'); }
    else if (seq(cmd, "uptime")) {
        int u = (daysec() - boot_sec + 86400) % 86400;
        print("up "); printn(u / 3600); print("h "); printn(u / 60 % 60); print("m "); printn(u % 60); print("s\n");
    }
    else if (seq(cmd, "cal")) {
        struct tm t; now(&t);
        static const int off[] = {0,3,2,5,0,3,5,1,4,6,2,4};
        static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        int y = t.year - (t.mon < 3), first = (y + y/4 - y/100 + y/400 + off[t.mon-1] + 1) % 7;
        int nd = days[t.mon-1] + (t.mon == 2 && t.year % 4 == 0);
        print("     "); printn(t.year); putc_('-'); print2(t.mon); print("\nSu Mo Tu We Th Fr Sa\n");
        for (int i = 0; i < first; i++) print("   ");
        for (int d = 1; d <= nd; d++) { if (d < 10) putc_(' '); printn(d); putc_((first + d) % 7 ? ' ' : '\n'); }
        putc_('\n');
    }
    else if (seq(cmd, "seq")) {
        if (!na) { err(cmd, 0, "usage: seq [FIRST] LAST"); return; }
        int from = na > 1 ? atoi_(a[0]) : 1, to = atoi_(a[na > 1]);
        for (int i = from; i <= to && i < from + 1000; i++) { printn(i); putc_('\n'); }
    }
    else if (seq(cmd, "sleep")) delay_sec(x ? atoi_(x) : 0);
    else if (seq(cmd, "which") || seq(cmd, "type")) {
        if (x && iscmd(x)) { print(x); print(": shell builtin\n"); } else err(cmd, x, "not found");
    }
    else if (seq(cmd, "nano")) {
        if (capture || !x) err(cmd, 0, "usage: nano FILE"); else nano(x);
    }
    else if (seq(cmd, "reboot")) {
        sync_();
        while (inb(0x64) & 2) ;
        outb(0x64, 0xFE); halt();
    }
    else if (seq(cmd, "poweroff") || seq(cmd, "shutdown")) {
        sync_(); outw(0x604, 0x2000); outw(0xB004, 0x2000); outw(0x4004, 0x3400); halt();
    }
    else if (seq(cmd, "halt")) { sync_(); halt(); }
    else err(cmd, 0, "command not found");
}

/* ---------- shell: quotes, |, >, >>, ; ---------- */
static void run(const char *line) {
    static char words[1024], buf[2][OUTMAX];
    char *argv[32]; int argc = 0, w = 0, cur = 0, redir = 0; const char *in = 0;
    char *target = 0;
    for (;;) {
        while (*line == ' ') line++;
        char c = *line;
        if (c == 0 || c == ';' || c == '|') {
            if (redir && !target) { err("shell", 0, "missing file after >"); return; }
            capture = (c == '|' || redir) ? buf[cur] : 0;
            if (capture) { caplen = 0; capture[0] = 0; }
            if (argc) exec(argc, argv, in);
            capture = 0;
            if (redir) {
                int f = resolve(target); if (f < 0) f = create(target, 0);
                if (f < 0 || fs[f].dir) err("shell", target, "cannot write");
                else fwrite_(f, buf[cur], redir == 2);
            }
            in = 0;
            if (c == '|') { in = buf[cur]; if (redir) in = ""; cur ^= 1; }
            argc = 0; redir = 0; target = 0; w = 0;
            if (!c) return;
            line++; continue;
        }
        if (c == '>') { redir = 1; line++; if (*line == '>') { redir = 2; line++; } continue; }
        char *start = words + w; char q = 0;
        while (*line && (q || (*line != ' ' && *line != ';' && *line != '|' && *line != '>'))) {
            if (q && *line == q) q = 0;
            else if (!q && (*line == '"' || *line == '\'')) q = *line;
            else if (w < 1022) words[w++] = *line;
            line++;
        }
        words[w++] = 0;
        if (w > 1022) w = 1022;
        if (redir && !target) target = start;
        else if (argc < 31) argv[argc++] = start;
    }
}

/* ---------- line editor: history, Tab completion, grey prediction ---------- */
static int row0;       /* screen row where the prompt starts */
static int plen;

static void prompt(void) {
    char p[256]; fullpath(cwd, p);
    color = 0x0B; print(cfg.user); putc_('@'); print(cfg.host); color = 0x0F; putc_(':'); color = 0x09; print(p);
    color = 0x0F; print("# "); color = 0x0A;
    plen = slen(cfg.user) + slen(cfg.host) + slen(p) + 4;
    row0 = cy - plen / W;
}
static const char *predict(const char *line) {
    int n = slen(line);
    if (!n) return "";
    for (int i = nhist - 1; i >= 0; i--) if (starts(hist[i], line) && hist[i][n]) return hist[i] + n;
    return "";
}
static void draw(const char *line, int pos, int ghost) {
    static int drawn;
    const char *g = ghost ? predict(line) : "";
    int n = slen(line), total = plen + n + slen(g);
    while (row0 + total / W >= H) { scroll(); row0--; }
    int end = plen + (drawn > total - plen ? drawn : total - plen);
    for (int i = plen; i <= end && row0 * W + i < W * H; i++) {
        int k = i - plen; char c = ' '; u8 col = color;
        if (k < n) c = line[k];
        else if (k < total - plen) { c = g[k - n]; col = 0x08; }
        cell(i % W, row0 + i / W, c, col);
    }
    drawn = total - plen;
    cx = (plen + pos) % W; cy = row0 + (plen + pos) / W; cursor();
}
static void insert(char *line, int *pos, const char *s) {
    int n = slen(line), m = slen(s);
    if (n + m > 254) return;
    memmove(line + *pos + m, line + *pos, n - *pos + 1);
    memcpy(line + *pos, s, m); *pos += m;
}
static void complete(char *line, int *pos, int listing) {
    int s = *pos;
    while (s > 0 && !(line[s-1] == ' ' || line[s-1] == '|' || line[s-1] == ';' || line[s-1] == '>')) s--;
    int b = s; while (b > 0 && line[b-1] == ' ') b--;
    int command = b == 0 || line[b-1] == '|' || line[b-1] == ';';
    if (!command) {       /* "man ca<Tab>" also completes command names */
        int k = b; while (k > 0 && line[k-1] != ' ' && line[k-1] != '|' && line[k-1] != ';') k--;
        char prev[8]; scopy(prev, line + k, b - k + 1 < 8 ? b - k + 1 : 8);
        command = seq(prev, "man") || seq(prev, "which") || seq(prev, "type");
    }
    char word[256]; scopy(word, line + s, *pos - s + 1);
    const char *match[MAXN + 64]; int isdir[MAXN + 64], n = 0;
    const char *stem = word;
    int hasslash = 0;
    for (char *p = word; *p; p++) if (*p == '/') { stem = p + 1; hasslash = 1; }
    if (command && !hasslash) {
        for (int i = 0; cmds[i]; i++) if (starts(cmds[i], word)) { match[n] = cmds[i]; isdir[n++] = 0; }
    } else {
        char dir[256]; scopy(dir, word, stem - word + 1);
        int d = *dir ? resolve(dir) : cwd;
        if (d < 0 || !fs[d].dir) return;
        int l[MAXN], c = list(d, l);
        for (int i = 0; i < c; i++)
            if (starts(fs[l[i]].name, stem) && (fs[l[i]].name[0] != '.' || *stem == '.')) { match[n] = fs[l[i]].name; isdir[n++] = fs[l[i]].dir; }
    }
    if (!n) return;
    int common = slen(match[0]);
    for (int i = 1; i < n; i++) { int k = 0; while (k < common && match[i][k] == match[0][k]) k++; common = k; }
    int have = slen(stem);
    if (common > have) {
        char add[NAMEN]; scopy(add, match[0] + have, common - have + 1);
        insert(line, pos, add);
    }
    if (n == 1) insert(line, pos, isdir[0] ? "/" : " ");
    else if (common <= have && listing) {
        draw(line, slen(line), 0); putc_('\n');
        for (int i = 0; i < n; i++) { print(match[i]); print(isdir[i] ? "/  " : "  "); }
        putc_('\n'); prompt();
    }
}
static void readline(char *line) {
    char saved[256];
    int pos = 0, h = nhist, tabs = 0;
    line[0] = 0; prompt(); draw(line, 0, 1);
    for (;;) {
        int k = getkey(), n = slen(line);
        tabs = k == '\t' ? tabs + 1 : 0;
        if (k == '\n') { draw(line, n, 0); putc_('\n'); break; }
        if (k == K_CTRL + 'c') { draw(line, n, 0); print("^C\n"); line[0] = 0; break; }
        if (k == K_CTRL + 'l') { clear(); prompt(); }
        else if (k == K_CTRL + 'u') { memmove(line, line + pos, n - pos + 1); pos = 0; }
        else if (k == '\t') complete(line, &pos, tabs > 1);
        else if (k == '\b') { if (pos) { memmove(line + pos - 1, line + pos, n - pos + 1); pos--; } }
        else if (k == K_DEL) { if (pos < n) memmove(line + pos, line + pos + 1, n - pos); }
        else if (k == K_LEFT) { if (pos) pos--; }
        else if (k == K_RIGHT) { if (pos < n) pos++; else { insert(line, &pos, predict(line)); } }
        else if (k == K_HOME || k == K_CTRL + 'a') pos = 0;
        else if (k == K_END || k == K_CTRL + 'e') { if (pos == n) insert(line, &pos, predict(line)); else pos = n; }
        else if (k == K_UP && h > 0) { if (h == nhist) scopy(saved, line, 256); scopy(line, hist[--h], 256); pos = slen(line); }
        else if (k == K_DOWN && h < nhist) { scopy(line, ++h == nhist ? saved : hist[h], 256); pos = slen(line); }
        else if (k >= ' ' && k < 127) { char s[2] = {k, 0}; insert(line, &pos, s); }
        draw(line, pos, pos == slen(line));
    }
    if (*line && (!nhist || !seq(hist[nhist-1], line))) {
        if (nhist == HISTN) { memmove(hist, hist + 1, sizeof hist[0] * (HISTN - 1)); nhist--; }
        scopy(hist[nhist++], line, 256);
    }
}

static void first_boot(void) {
    color = 0x0B; print("=== VotkaOS setup ===\n\n"); color = 0x0A;
    askname("Your user name [user]: ", cfg.user, "user");
    askname("Computer name [votka]: ", cfg.host, "votka");
    askpass();
    asktz();
    memset(fsmem, 0, sizeof fsmem);
    fs[0].used = 1; fs[0].dir = 1; fs[0].mode = 0755; now(&fs[0].mtime);
    int home = mknode("home", 0, 1);
    mknode("bin", 0, 1); mknode("etc", 0, 1); mknode("tmp", 0, 1);
    int me = mknode(cfg.user, home, 1);
    fwrite_(mknode("readme.txt", me, 0), "Salam! Welcome to VotkaOS.\n", 0);
    if (disk_sectors >= 8192) {       /* empty drive: installs by itself; used drive: asks for ERASE */
        print("Drive found, installing VotkaOS on it...\n");
        install();
    } else print("No IDE hard disk found: running live, files are lost at power off.\n");
}

void kmain(void) {
    color = 0x0A; clear();
    ata_detect();
    installed = load();
    if (installed) {
        tzmin = cfg.utc ? cfg.tz : 0;
        while (cfg.pass) {
            char in[32];
            print(cfg.host); print(" login: "); print(cfg.user); putc_('\n');
            ask("Password: ", in, 32, 1);
            if (hash(in) == cfg.pass) break;
            print("Wrong password.\n"); delay_sec(2);
        }
    } else first_boot();
    cwd = oldcwd = resolve("~");
    if (cwd < 0) cwd = oldcwd = 0;
    boot_sec = daysec();
    print("\nVotkaOS 0.3. Welcome "); print(cfg.user); print("! Type 'help'.\n\n");
    char line[256];
    for (;;) { readline(line); run(line); sync_(); }
}
