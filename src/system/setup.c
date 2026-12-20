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
/* hwtz is the zone the hardware clock runs in (0 = UTC) */
static void set_tzmin(void) {
    if (!cfg.utc && !cfg.hwtz) cfg.hwtz = cfg.tz;    /* settings saved by 0.4 and older */
    tzmin = cfg.tz - (cfg.utc ? 0 : cfg.hwtz);
}
static void asktz(int askclock) {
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
    cfg.tz = tz;
    if (askclock) {                 /* let the user pick the right time instead of asking about UTC */
        cfg.utc = 1; cfg.hwtz = 0;
        if (tz) {
            struct tm t;
            print("Which time is correct now?\n");
            tzmin = tz; now(&t); print("  1) "); print2(t.h); putc_(':'); print2(t.m); putc_('\n');
            tzmin = 0;  now(&t); print("  2) "); print2(t.h); putc_(':'); print2(t.m); putc_('\n');
            ask("Choice [1]: ", in, 16, 0);
            if (in[0] == '2') { cfg.utc = 0; cfg.hwtz = tz; }
        }
    }
    set_tzmin();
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
