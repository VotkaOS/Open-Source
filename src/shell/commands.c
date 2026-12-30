/* ---------- commands ---------- */
static const char *cmds[] = { "cal","cat","cd","chmod","clear","cp","date","df","du","echo","find","free","grep","halt",
    "head","help","hexdump","history","hostname","ls","man","mkdir","mv","nano","nl","poweroff","pwd","reboot","rev",
    "rm","rmdir","seq","shutdown","sleep","sort","stat","tac","tail","touch","tree","type","uname","uniq","uptime",
    "wc","which","whoami","write","sync","install","passwd","timezone","snake","chess","calc","color","neofetch","vk","ifconfig","ping","nslookup","wget","curl",
    "run","sh","bat","test","printf","true","false", 0 };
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
    "passwd", "change password", "timezone", "change time zone  (timezone clock = fix a wrong time)",
    "snake", "endless snake game, eat the VKs", "chess", "graphical chess (keyboard)", "calc", "calc (2+3)*4   integers only",
    "color", "color green|cyan|yellow|white|red|pink", "neofetch", "system information",
    "vk", "vk help  (install libraries: vk list, vk install NAME, vk install NAME -l LINK)",
    "ifconfig", "ifconfig [dhcp]  network card, IP address (connects on first use)", "ping", "ping [-c N] HOST",
    "nslookup", "nslookup HOST  find the IP address of a name", "wget", "wget http://URL [FILE]  save a file (4 KB max)",
    "curl", "curl http://URL  print the answer",
    "run", "run FILE [ARGS]  run a script: .vk .sh .bat  (Ctrl+C stops it)", "sh", "sh FILE [ARGS]  or  sh -c \"COMMANDS\"",
    "bat", "bat FILE [ARGS]  run a Windows batch file", "test", "test 5 -gt 3 && echo yes   also [ -f FILE ]",
    "printf", "printf \"%s has %d\\n\" NAME 5", "true", "does nothing, succeeds", "false", "does nothing, fails", 0 };

static int iscmd(const char *s) { for (int i = 0; cmds[i]; i++) if (seq(cmds[i], s)) return 1; return 0; }

#define HISTN 50
static char hist[HISTN][256];
static int nhist;

static void delay_sec(int n) {
    int last = daysec();
    while (n > 0) { int s = daysec(); if (s != last) { last = s; n--; } }
}
/* the same, but Ctrl+C ends it */
static void sleep_sec(int n) {
    int last = daysec();
    while (n > 0 && !stopkey) { watchkeys(); int s = daysec(); if (s != last) { last = s; n--; } }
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
    laststatus = status; status = 0;
    if (sc && sc->lang == L_SH && sh_builtin(argc, argv, in)) return;
    /* collect options and plain arguments */
    char opt[128] = {0}; char *a[32]; int na = 0, num = 10; const char *pat = 0;
    int raw = seq(cmd, "echo") || seq(cmd, "write") || seq(cmd, "calc");
    for (int i = 1; i < argc; i++) {
        if (seq(cmd, "find") && seq(argv[i], "-name") && i + 1 < argc) pat = argv[++i];
        else if ((seq(cmd, "head") || seq(cmd, "tail")) && seq(argv[i], "-n") && i + 1 < argc) num = atoi_(argv[++i]);
        else if (!raw && argv[i][0] == '-' && argv[i][1]) for (char *o = argv[i] + 1; *o; o++) opt[*o & 127] = 1;
        else a[na++] = argv[i];
    }
    char *x = na ? a[0] : 0;

    if (seq(cmd, "help")) {
        color = 0x0E; print("GAMES:    snake     chess\n\n"); color = textcolor;
        for (int i = 0; cmds[i]; i++) { if (seq(cmds[i], "snake") || seq(cmds[i], "chess")) continue; print(cmds[i]); for (int k = slen(cmds[i]); k < 10; k++) putc_(' '); }
        print("\nman NAME for details. Tab completes, Up/Down history. Pipes |, > and >> work.\n");
    }
    else if (seq(cmd, "man")) {
        for (int i = 0; x && help[i]; i += 2) if (seq(help[i], x)) { print(x); print(" - "); print(help[i + 1]); putc_('\n'); return; }
        err("man", x, "no manual entry");
    }
    else if (seq(cmd, "ls")) {
        int d = x ? resolve(x) : cwd;
        int l[MAXN], n = 1; l[0] = d;
        if (na > 1) {                                   /* ls a.txt b.txt */
            n = 0; d = 0;
            for (int i = 0; i < na; i++) { int f = resolve(a[i]); if (f < 0) err("ls", a[i], "no such file or directory"); else l[n++] = f; }
        } else if (d < 0) { err("ls", x, "no such file or directory"); return; }
        else if (fs[d].dir) n = list(d, l);
        if (opt['a'] && na < 2 && fs[d].dir) print(opt['l'] ? ".\n..\n" : ".  ..  ");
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
    else if (seq(cmd, "echo")) {
        int i = 0, nl = 1, esc = 0;
        if (!sc || sc->lang != L_BAT) for (; i < na && (seq(a[i], "-n") || seq(a[i], "-e") || seq(a[i], "-ne") || seq(a[i], "-en")); i++) { if (!seq(a[i], "-e")) nl = 0; if (!seq(a[i], "-n")) esc = 1; }
        for (int k = i; k < na; k++) { if (k > i) putc_(' '); if (esc) for (const char *s = a[k]; *s; ) s = put_escape(s); else print(a[k]); }
        if (nl) putc_('\n');
    }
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
        else { status = 1; for (int i = 0; i < n; i++) {
            int m = slen(a[0]), hit = m == 0;
            for (int k = 0; k + m <= ll[i] && !hit; k++) {
                int j = 0;
                while (j < m && (opt['i'] ? lower(ln[i][k+j]) == lower(a[0][j]) : ln[i][k+j] == a[0][j])) j++;
                hit = j == m;
            }
            if (hit) { status = 0; if (opt['n']) { printn(i + 1); putc_(':'); } putline(ln[i], ll[i]); }
        } }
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
        if (seq(cmd, "passwd")) askpass(); else asktz(x && seq(x, "clock"));
    }
    else if (seq(cmd, "history")) {
        if (opt['c']) nhist = 0;
        for (int i = 0; i < nhist; i++) { printn(i + 1); print("  "); print(hist[i]); putc_('\n'); }
    }
    else if (seq(cmd, "snake")) { if (capture) err(cmd, 0, "cannot be piped"); else snake(); }
    else if (seq(cmd, "chess")) { if (capture) err(cmd, 0, "cannot be piped"); else chess(); }
    else if (seq(cmd, "calc")) {
        char e[256]; int n = 0;
        for (int i = 0; i < na; i++) for (char *p = a[i]; *p && n < 255; p++) if (*p != ' ') e[n++] = *p;
        e[n] = 0; ep = e; bad = 0;
        int v = expr();
        if (bad || *ep) err(cmd, 0, "usage: calc (2+3)*4"); else { printn(v); putc_('\n'); }
    }
    else if (seq(cmd, "color")) {
        static const char *cn[] = { "green", "cyan", "yellow", "white", "red", "pink" };
        static const u8 cv[] = { 0x0A, 0x0B, 0x0E, 0x0F, 0x0C, 0x0D };
        for (int i = 0; x && i < 6; i++) if (seq(x, cn[i])) { color = textcolor = cv[i]; return; }
        err(cmd, 0, "usage: color green|cyan|yellow|white|red|pink");
    }
    else if (seq(cmd, "neofetch")) {
        int u = (daysec() - boot_sec + 86400) % 86400;
        print("\\ \\    / / | |/ /    "); print(cfg.user); putc_('@'); print(cfg.host);
        print("\n \\ \\  / /  | ' /     OS: VotkaOS 0.8.0 i386");
        print("\n  \\ \\/ /   | . \\     Uptime: "); printn(u / 60); print(" min");
        print("\n   \\__/    |_|\\_\\    Disk: "); print(installed ? "installed" : "live (RAM)"); putc_('\n');
    }
    else if (seq(cmd, "vk") && argc > 1 && endswith(argv[1], ".vk")) cmd_run(argc, argv, in);
    else if (seq(cmd, "vk") && argc > 2 && seq(argv[1], "run") && endswith(argv[2], ".vk")) cmd_run(argc - 1, argv + 1, in);
    else if (seq(cmd, "vk")) vk_cmd(argc, argv);
    else if (seq(cmd, "run") || seq(cmd, "sh") || seq(cmd, "bat")) cmd_run(argc, argv, in);
    else if (seq(cmd, "test") || seq(cmd, "[") || seq(cmd, "[[")) cmd_test(argc, argv);
    else if (seq(cmd, "printf")) cmd_printf(argc, argv);
    else if (seq(cmd, "true")) ;
    else if (seq(cmd, "false")) status = 1;
    else if (seq(cmd, "ifconfig")) cmd_ifconfig(x);
    else if (seq(cmd, "ping")) cmd_ping(na, a, opt['c']);
    else if (seq(cmd, "nslookup")) cmd_nslookup(x);
    else if (seq(cmd, "wget") || seq(cmd, "curl")) cmd_get(cmd, na, a);
    else if (seq(cmd, "whoami")) { print(cfg.user); putc_('\n'); }
    else if (seq(cmd, "hostname")) { print(cfg.host); putc_('\n'); }
    else if (seq(cmd, "uname")) print(opt['a'] ? "VotkaOS 0.8.0 i386\n" : "VotkaOS\n");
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
    else if (seq(cmd, "sleep")) sleep_sec(x ? atoi_(x) : 0);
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
    else if (validname(cmd) && vk_run(cmd, argc, argv)) ;
    else if (!script_try(argc, argv, in)) { err(cmd, 0, "command not found"); status = 127; }
}
