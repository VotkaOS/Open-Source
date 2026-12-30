/* ---------- .bat scripts: Windows batch files ----------
 * Windows command names (dir, copy, del, type...) are turned into the VotkaOS ones.
 * Unlike cmd.exe, %NAME% inside a ( ) block is replaced when the line runs, so counters in loops just work. */
static void bat_line(int doit, int depth);
static void bat_run(void);

static int bat_word(const char *p, const char *w) {     /* keyword at p, any case */
    int n = 0; for (; w[n]; n++) if (lower(p[n]) != w[n]) return 0;
    return !isid(p[n]);
}
static const char *batws(const char *p) { while (blank(*p) || (*p == '^' && p[1] == '\n')) p += *p == '^' ? 2 : 1; return p; }
static void lowcase(char *s) { for (; *s; s++) *s = lower(*s); }

/* ---- %NAME% %1 %%i !NAME! ---- */
static void bat_val(struct out *o, const char *v) {      /* | > & inside a value are ordinary text */
    for (; v && *v; v++) { if (instr(*v, "|<>&^()\001")) oput(o, ESC); oput(o, *v); }
}
/* value of NAME, NAME:~FROM,LEN or NAME:OLD=NEW */
static void bat_named(struct out *o, const char *s, int n) {
    char name[64]; int k = 0, m = pooln;
    while (k < n && k < 63 && s[k] != ':') { name[k] = lower(s[k]); k++; }
    name[k < 23 ? k : 23] = 0;
    const char *v = vget(name); s += k; n -= k;
    if (!v) return;
    char *t = palloc(); if (!t) return;
    scopy(t, v, OUTMAX);
    if (n > 1 && s[1] == '~') {
        int len = slen(t), from = sint(s + 2), cnt = len; const char *c = s + 2;
        while (c < s + n && *c != ',') c++;
        if (from < 0) from += len;
        if (from < 0) from = 0;
        if (from > len) from = len;
        if (c < s + n) cnt = sint(c + 1);
        if (cnt < 0) cnt += len - from;
        if (cnt < 0) cnt = 0;
        if (cnt < len - from) t[from + cnt] = 0;
        bat_val(o, t + from);
    } else if (n > 1) {
        const char *eq = s + 1; while (eq < s + n && *eq != '=') eq++;
        int ol = eq - s - 1;
        for (const char *p = t; *p; ) {
            int i = 0; while (i < ol && p[i] && lower(p[i]) == lower(s[1 + i])) i++;
            if (ol && i == ol) { for (const char *r = eq + 1; r < s + n; r++) { char b[2] = { *r, 0 }; bat_val(o, b); } p += ol; }
            else { char b[2] = { *p++, 0 }; bat_val(o, b); }
        }
    } else bat_val(o, t);
    pooln = m;
}
/* ~ in %~1 : no quotes,  %~dp0 folder,  %~n1 name,  %~x1 ending */
static void bat_tilde(struct out *o, const char *mod, int mlen, const char *v) {
    char p[256], full[256]; int d = 0, n = 0, x = 0;
    for (int i = 0; i < mlen; i++) { char c = lower(mod[i]); if (c == 'd' || c == 'p') d = 1; if (c == 'n') n = 1; if (c == 'x') x = 1; if (c == 'f') d = n = x = 1; }
    int k = 0; for (const char *s = v; *s && k < 255; s++) if (*s != '"') p[k++] = *s;
    p[k] = 0;
    if (!d && !n && !x) { bat_val(o, p); return; }
    char *stem = p; for (char *s = p; *s; s++) if (*s == '/' || *s == '\\') stem = s + 1;
    if (d) {
        char dir[256]; scopy(dir, p, stem - p + 1);
        for (char *s = dir; *s; s++) if (*s == '\\') *s = '/';
        int f = *dir ? resolve(dir) : cwd;
        if (f >= 0) { fullpath(f, full); bat_val(o, full); if (f) oput(o, '/'); } else bat_val(o, dir);
    }
    char *dot = stem + slen(stem); for (char *s = stem; *s; s++) if (*s == '.') dot = s;
    char ext[NAMEN]; scopy(ext, dot, NAMEN); *dot = 0;
    if (n) bat_val(o, stem);
    if (x) bat_val(o, ext);
}
/* an argument; with spaces it gets its quotes back */
static void bat_arg(struct out *o, const char *v) {
    int sp = 0; for (const char *a = v; *a; a++) sp |= blank(*a);
    if (sp) oput(o, '"');
    bat_val(o, v);
    if (sp) oput(o, '"');
}
/* first step for every line: replaces the variables. ESC marks characters that lost their meaning */
static void bat_expand(const char *s, const char *e, struct out *o) {
    int q = 0;
    while (s < e && !sc->bad) {
        char c = *s;
        if (c == '^' && !q && s + 1 < e) { if (s[1] != '\n') { oput(o, ESC); oput(o, s[1]); } s += 2; continue; }
        if (c == '"') q = !q;
        if (c == '%') {
            const char *p = s + 1, *mod = 0; int mlen = 0, dbl = *p == '%';
            if (dbl) p++;
            if (*p == '~') { mod = ++p; while (instr(lower(*p), "dpnxf") && *p && isalpha_(dbl ? p[1] : *p)) p++; mlen = p - mod; }
            if (dbl) {
                char name[4] = { '%', *p, 0, 0 }; const char *v = p < e && isalpha_(*p) ? vget(name) : 0;
                if (!v && mlen) { p = mod; mlen = 0; name[1] = *p; v = vget(name); }
                if (v) { char t[256]; if (mod) { scopy(t, v, 256); bat_tilde(o, mod, mlen, t); } else bat_val(o, v); s = p + 1; }
                else { oput(o, '%'); s += 2; }
                continue;
            }
            if (isnum(*p)) { int i = *p - '0'; if (i < sc->argc) { if (mod) bat_tilde(o, mod, mlen, sc->argv[i]); else bat_arg(o, sc->argv[i]); } s = p + 1; continue; }
            if (*p == '*') { for (int i = 1; i < sc->argc; i++) { if (i > 1) oput(o, ' '); bat_arg(o, sc->argv[i]); } s = p + 1; continue; }
            p = s + 1; while (p < e && *p != '%' && *p != '\n') p++;
            if (p < e && *p == '%') { bat_named(o, s + 1, p - s - 1); s = p + 1; } else s++;
            continue;
        }
        if (c == '!' && sc->delayed) {
            const char *p = s + 1; while (p < e && *p != '!' && *p != '\n' && *p != ' ') p++;
            if (p < e && *p == '!' && p > s + 1) { bat_named(o, s + 1, p - s - 1); s = p + 1; continue; }
        }
        oput(o, c); s++;
    }
    if (o->over) sc_fail(0, "line is too long");
}
static void unesc(char *s) { char *d = s; for (; *s; s++) { if (*s == ESC && s[1]) s++; *d++ = *s; } *d = 0; }
static char *trimq(char *s) {                           /* spaces and quotes around a word */
    while (blank(*s)) s++;
    int n = slen(s); while (n && blank(s[n - 1])) s[--n] = 0;
    if (n > 1 && *s == '"' && s[n - 1] == '"') { s[n - 1] = 0; s++; }
    return s;
}

/* ---- Windows names ---- */
struct batcmd { const char *win, *vk; };
static const struct batcmd batcmds[] = {
    { "dir", "ls -l" }, { "type", "cat" }, { "copy", "cp" }, { "xcopy", "cp -r" }, { "move", "mv" }, { "ren", "mv" }, { "rename", "mv" },
    { "del", "rm -f" }, { "erase", "rm -f" }, { "cls", "clear" }, { "md", "mkdir -p" }, { "mkdir", "mkdir -p" }, { "rd", "rmdir" }, { "rmdir", "rmdir" },
    { "find", "grep" }, { "findstr", "grep" }, { "more", "cat" }, { "ver", "uname -a" }, { "ipconfig", "ifconfig" }, { "chdir", "cd" },
    { "cd", "cd" }, { "sort", "sort" }, { "date", "date" }, { "time", "date" }, { "tree", "tree" }, { 0, 0 } };

/* turns an expanded line into one for run(), command by command */
static void bat_build(const char *s, struct out *o) {
    while (*s && !sc->bad) {
        char w[64]; int n = 0, q = 0, echo, win = -1, sw = 0;
        while (blank(*s) || *s == '@') s++;
        const char *b = s;
        while (*s && !instr(*s, " \t|<>\"\n") && n < 63) { if (*s == ESC && s[1]) s++; w[n++] = *s == '\\' ? '/' : lower(*s); s++; }
        w[n] = 0;
        echo = starts(w, "echo") && !isid(w[4]);
        if (echo) { s = b + 4; if (*s && !instr(*s, "|<>")) s++; ostr(o, "echo \"\""); }
        else {
            for (int k = 0; w[k]; k++) if (w[k] == '/' || w[k] == '.') {     /* dir/b  cd..  : the name ends before it */
                char c = w[k]; w[k] = 0;
                for (int i = 0; batcmds[i].win; i++) if (seq(w, batcmds[i].win)) { win = i; s = b + k; }
                if (win < 0) w[k] = c;
                break;
            }
            for (int i = 0; win < 0 && batcmds[i].win; i++) if (seq(w, batcmds[i].win)) win = i;
            if (win >= 0) {
                sw = 1;
                int rd = seq(w, "rd") || seq(w, "rmdir"), dir = seq(w, "dir");
                const char *name = batcmds[win].vk;
                for (const char *t = s; *t && !instr(*t, "|"); t++) {         /* switches that need another command */
                    if (*t == '/' && (t == s || blank(t[-1]))) {
                        char c = lower(t[1]);
                        if (rd && c == 's') name = "rm -r";
                        if (dir && c == 'b') name = "ls";
                    }
                }
                ostr(o, name);
            } else {                                    /* any other program: keep the name as it is written */
                int known = iscmd(w); char t[64]; int k = 0;
                for (const char *c = b; c < s; c++) { if (*c == ESC) continue; t[k++] = *c == '\\' ? '/' : *c; }
                t[k] = 0;
                for (const char *c = known ? w : t; *c; c++) olit(o, *c);
            }
        }
        /* the rest: quotes, switches, > and < */
        int start = 1;                                  /* at the start of a word */
        o->word = o->n;
        for (; *s && (q || *s != '|'); s++) {
            char c = *s;
            if (c == ESC && s[1]) { olit(o, *++s); start = 0; continue; }
            if (!q && (c == '>' || c == '<')) {
                if (c == '>' && o->n > 1 && instr(o->b[o->n - 1], "12") && s > b + 1 && blank(s[-2])) {
                    int two = o->b[o->n - 1] == '2';    /* 1> 2> */
                    o->n--;
                    o->b[o->n] = 0; ostr(o, two ? " 2" : " ");
                } else oput(o, ' ');
                oput(o, c); if (s[1] == '>') { oput(o, '>'); s++; }
                if (s[1] == '&') { s++; oput(o, '&'); continue; }
                while (blank(s[1])) s++;
                const char *t = s + 1; int k = 0; char f[128];
                int fq = *t == '"'; if (fq) t++;
                while (*t && (fq ? *t != '"' : !instr(*t, " \t|<>"))) { if (*t == ESC && t[1]) t++; if (k < 127) f[k++] = *t == '\\' ? '/' : *t; t++; }
                if (fq && *t) t++;
                f[k] = 0; s = t - 1;
                char low[8]; scopy(low, f, 8); lowcase(low);
                if (seq(low, "nul")) ostr(o, "/dev/null");
                else { ostr(o, "\"\""); for (char *p = f; *p; p++) olit(o, *p); }
                oput(o, ' '); o->word = o->n; start = 1;
                if (echo) { while (blank(s[1])) s++; if (s[1] && !instr(s[1], "|<>") && !(instr(s[1], "12") && s[2] == '>')) ostr(o, "\"\""); }
                continue;
            }
            if (echo) { olit(o, c); if (c == '"') q = !q; continue; }
            if (c == '"') { q = !q; if (q) ostr(o, "\"\""); start = 0; continue; }
            if (q) { olit(o, c); continue; }
            if (blank(c) || c == '\n') { ospace(o); start = 1; continue; }
            if (sw && start && c == '/' && isalpha_(s[1])) {
                char x = lower(s[1]), v[4] = { '-', x, 0, 0 };
                int grep = seq(batcmds[win].vk, "grep");
                while (s[1] && !blank(s[1]) && !instr(s[1], "|<>/")) s++;
                if (grep && (x == 'i' || x == 'n')) { ospace(o); ostr(o, v); }
                else if (grep && x != 'c') { sc_fail(w, "only the switches /i and /n work"); return; }
                else if (seq(w, "dir") && x == 'a') ostr(o, " -a");
                else if (seq(w, "sort") && x == 'r') ostr(o, " -r");
                else if (!instr(x, "bsqyftpirceo")) { sc_fail(w, "unknown switch"); return; }
                o->word = o->n; continue;
            }
            if (start && o->n && o->b[o->n - 1] != ' ') ospace(o);           /* cd.. */
            start = 0;
            if (c == '\\') c = '/';
            if (c == '*' || c == '?') oput(o, c); else olit(o, c);
        }
        if (!echo) oword(o);
        if (*s == '|') { ostr(o, " | "); o->word = o->n; s++; }
    }
    if (o->over) sc_fail(0, "line is too long");
}

/* ---- commands of the language itself ---- */
static const char *bat_label(const char *want) {
    char name[64]; int n = 0;
    while (blank(*want) || *want == ':') want++;
    while (*want && !instr(*want, " \t\n&") && n < 63) name[n++] = lower(*want++);
    name[n] = 0;
    for (const char *p = sc->text; *p; ) {
        const char *s = p; while (blank(*s)) s++;
        if (*s == ':' && s[1] != ':') {
            int i = 0; s++; while (blank(*s)) s++;
            while (name[i] && lower(s[i]) == name[i]) i++;
            if (n && i == n && (!s[i] || instr(s[i], " \t\n:&"))) { while (*s && *s != '\n') s++; return s; }
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    sc_fail(name, "label not found");
    return 0;
}
static void bat_goto(const char *r) {
    while (blank(*r)) r++;
    if (bat_word(r, ":eof")) { sc->flow = F_RET; return; }
    const char *l = bat_label(r);
    if (l) { sc->jump = l; sc->flow = F_GOTO; }
}
static void bat_call(char *r) {
    int m = pooln; char *b = palloc(), *w = palloc(); if (!w) return;
    struct out o = out_new(b, 0);
    r = (char *)batws(r);
    if (*r != ':') { bat_build(r, &o); if (!sc->bad) run(b); pooln = m; return; }
    const char *l = bat_label(r); if (!l) return;
    if (scdepth >= SCDEPTH) { sc_fail(r, "'call' is nested too deeply"); return; }
    char *argv[16]; int argc = 0, used = 0;
    unesc(r);
    for (const char *line = r; argc < 16 && splitword(&line, w + used, OUTMAX - used); ) { argv[argc++] = w + used; used += slen(w + used) + 1; }
    const char *p = sc->p; char **v = sc->argv; int ac = sc->argc;
    argv[0] = v[0];
    sc->argv = argv; sc->argc = argc; sc->p = l; scdepth++;
    bat_run();
    scdepth--; if (sc->flow == F_RET) sc->flow = F_NONE;
    sc->p = p; sc->argv = v; sc->argc = ac; pooln = m;
}
static void bat_set(char *r) {
    while (blank(*r)) r++;
    int mode = *r == '/' ? lower(r[1]) : 0;
    if (mode) r += 2;
    while (blank(*r)) r++;
    unesc(r);
    if (*r == '"') { r++; int n = slen(r); while (n && r[n - 1] != '"') n--; if (n) r[n - 1] = 0; }
    if (mode == 'a') { arith(r); if (!sc->bad) status = 0; return; }
    if (mode && mode != 'p') { sc_fail("set", "only /a and /p work"); return; }
    char *eq = r; while (*eq && *eq != '=') eq++;
    if (!*eq) {                                         /* set  /  set PREFIX : show */
        int any = 0; lowcase(r); r = trimq(r);
        for (int i = 0; i < SCVARS; i++) {
            struct scvar *v = &sm->var[i];
            if (!v->name[0] || v->name[0] == '%' || v->lvl < sc->base || !starts(v->name, r)) continue;
            print(v->name); putc_('='); print(sm->heap + v->off); putc_('\n'); any = 1;
        }
        status = !any && *r; return;
    }
    *eq++ = 0; lowcase(r);
    if (slen(r) > 23) { sc_fail(r, "name is too long (23 max)"); return; }
    if (!*r) { sc_fail("set", "missing name"); return; }
    status = 0;
    if (mode == 'p') {
        char in[256]; const char *t = in; in[0] = 0;
        if (sc->in) status = !sc_nextline(&sc->in, in, 256); else sc_readkeys(eq, in, 256);
        if (*in) vset(r, t);
        return;
    }
    if (*eq) { vset(r, eq); return; }
    struct scvar *v = vlook(r); if (v && v->lvl >= sc->base) v->name[0] = 0;
}
/* one plain command in s..e */
static void bat_simple(const char *s, const char *e, int quiet) {
    int m = pooln; char *b = palloc(), *l = palloc(), w[32]; int n = 0;
    if (!l) return;
    struct out x = out_new(b, 1); bat_expand(s, e, &x);
    if (sc->bad) return;
    char *r = b;
    while (blank(*r) || *r == '@') { if (*r == '@') quiet = 1; r++; }
    n = slen(r); while (n && (r[n - 1] == '\n')) r[--n] = 0;
    if (!*r) { pooln = m; return; }
    if (sc->echo && !quiet) {
        char p[256]; fullpath(cwd, p); print(p); putc_('>');
        for (char *t = r; *t; t++) if (*t != ESC) putc_(*t);
        putc_('\n');
    }
    for (n = 0; n < 31 && isalpha_(r[n]); n++) w[n] = lower(r[n]);
    w[n] = 0;
    char next = r[n], *a = r + n;
    if (next && !instr(next, " \t/.:;,=(\"|<>&")) w[0] = 0;               /* part of a longer name */
    int spaced = !next || blank(next);
    if (seq(w, "echo") && spaced) {
        char t[8]; char *p = a; while (blank(*p)) p++;
        scopy(t, p, 8); lowcase(t); trimq(t);
        if (!*p) { print(sc->echo ? "ECHO is on.\n" : "ECHO is off.\n"); pooln = m; return; }
        if (seq(t, "on") || seq(t, "off")) { sc->echo = t[1] == 'n'; pooln = m; return; }
    }
    if (seq(w, "set")) bat_set(a);
    else if (seq(w, "goto")) bat_goto(a);
    else if (seq(w, "call") && spaced) bat_call(a);
    else if (seq(w, "exit")) {
        a = (char *)batws(a); int sub = *a == '/' && lower(a[1]) == 'b';
        if (sub) a = (char *)batws(a + 2);
        if (*a) status = sint(a) & 255;
        sc->flow = sub ? F_RET : F_EXIT;
    }
    else if (seq(w, "shift")) { if (sc->argc > 1) { sc->argv[1] = sc->argv[0]; sc->argv++; sc->argc--; } }
    else if (seq(w, "setlocal")) { for (char *p = a; *p; p++) if (bat_word(p, "enabledelayedexpansion")) sc->delayed = 1; }
    else if (seq(w, "endlocal") || seq(w, "title") || seq(w, "chcp") || seq(w, "mode")) ;
    else if (seq(w, "pause")) {
        struct cap c = { capture, caplen }; int nul = 0;
        for (char *p = a; *p; p++) nul |= *p == '>';
        capture = 0; if (!nul) print("Press any key to continue . . . ");
        int k = getkey(); if (k == K_CTRL + 'c') stopkey = 1;
        if (!nul) putc_('\n');
        cap_end(c);
    }
    else if (seq(w, "timeout") || seq(w, "sleep")) { while (*a && !isnum(*a)) a++; sleep_sec(sint(a)); status = 0; }
    else if (seq(w, "color") && spaced && (!*batws(a) || (hexval(lower(*batws(a))) >= 0 && slen(trimq(a)) < 3))) {
        a = trimq(a); int c = 0; for (; *a; a++) c = c << 4 | hexval(lower(*a));
        color = textcolor = c ? c : 0x0A;
        for (int i = 0; i < W * H; i++) vga[i] = (vga[i] & 0xFF) | color << 8;
    }
    else {
        struct out o = out_new(l, 0);
        if (seq(w, "start")) r = a;
        bat_build(r, &o);
        if (!sc->bad) run(l);
    }
    pooln = m;
}

/* ---- if, for, ( ) ---- */
static const char *bat_end(const char *p, int depth) {   /* end of a simple command */
    int q = 0;
    for (; *p && *p != '\n'; p++) {
        if (*p == '"') q = !q;
        if (q) continue;
        if (*p == '^' && p[1]) { p++; continue; }
        if (*p == ')' && depth) break;
        if (*p == '&' && p[-1] != '>') break;
        if (*p == '|' && p[1] == '|') break;
    }
    return p;
}
/* one word of a condition, variables replaced, quotes kept */
static void bat_tok(char *out) {
    const char *s = sc->p = batws(sc->p); int q = 0, m = pooln;
    while (*sc->p && *sc->p != '\n' && (q || (!blank(*sc->p) && !starts(sc->p, "==") && *sc->p != '('))) { if (*sc->p == '"') q = !q; sc->p++; }
    char *b = palloc(); *out = 0; if (!b) return;
    struct out o = out_new(b, 1); bat_expand(s, sc->p, &o); unesc(b); scopy(out, b, 256); pooln = m;
}
static int bat_cmp(const char *a, const char *b, int nocase) {
    while (*a && (nocase ? lower(*a) == lower(*b) : *a == *b)) { a++; b++; }
    return nocase ? lower(*a) - lower(*b) : (u8)*a - (u8)*b;
}
static void bat_if(int doit, int depth) {
    int nocase = 0, not = 0, r = 0; char a[256], b[256];
    sc->p += 2;
    for (;;) {
        sc->p = batws(sc->p);
        if (*sc->p == '/' && lower(sc->p[1]) == 'i') { nocase = 1; sc->p += 2; }
        else if (bat_word(sc->p, "not")) { not = !not; sc->p += 3; }
        else break;
    }
    if (bat_word(sc->p, "exist")) {
        sc->p += 5; bat_tok(a); char *f = trimq(a);
        for (char *t = f; *t; t++) if (*t == '\\') *t = '/';
        int star = 0; for (char *t = f; *t; t++) star |= *t == '*' || *t == '?';
        if (star) { int m = pooln; char *t = palloc(); if (t) { struct out o = out_new(t, 0); ostr(&o, f); oword(&o); r = !seq(t, f); } pooln = m; }
        else r = resolve(f) >= 0;
    } else if (bat_word(sc->p, "defined")) { sc->p += 7; bat_tok(a); lowcase(a); r = vget(a) != 0; }
    else if (bat_word(sc->p, "errorlevel")) { sc->p += 10; bat_tok(a); r = status >= sint(a); }
    else {
        bat_tok(a); sc->p = batws(sc->p);
        char op[4] = "";
        if (starts(sc->p, "==")) { sc->p += 2; scopy(op, "==", 4); }
        else { for (int i = 0; i < 3 && isalpha_(sc->p[i]); i++) { op[i] = lower(sc->p[i]); op[i + 1] = 0; } sc->p += slen(op); }
        bat_tok(b);
        int num = op[0] != '=' && isint(trimq(a)) && isint(trimq(b)), c;
        if (num) { int x = sint(trimq(a)), y = sint(trimq(b)); c = x < y ? -1 : x > y; } else c = bat_cmp(a, b, nocase);
        if (seq(op, "==") || seq(op, "equ")) r = c == 0;
        else if (seq(op, "neq")) r = c != 0;
        else if (seq(op, "lss")) r = c < 0;
        else if (seq(op, "leq")) r = c <= 0;
        else if (seq(op, "gtr")) r = c > 0;
        else if (seq(op, "geq")) r = c >= 0;
        else { sc_fail("if", "expected  a==b , exist, defined, errorlevel or  a equ/neq/lss/leq/gtr/geq b"); return; }
    }
    if (not) r = !r;
    sc->p = batws(sc->p);
    int block = *sc->p == '(';
    if (!block) { bat_line(doit && r, depth); return; }
    sc->p++; bat_line(doit && r, -1);                    /* -1: just the block */
    const char *q = batws(sc->p);
    if (bat_word(q, "else") && !sc->bad) {
        sc->p = batws(q + 4);
        if (*sc->p == '(') { sc->p++; bat_line(doit && !r && !sc->flow, -1); }
        else bat_line(doit && !r && !sc->flow, depth);
    }
}
static void bat_for(int doit, int depth) {
    int mode = 0, whole = 0, m = pooln; char opts[64] = "", name[3] = "%", delim[8] = " \t";
    char *b = palloc(), *w = palloc(), *res = palloc(); if (!res) return;
    sc->p = batws(sc->p + 3);
    if (*sc->p == '/') { mode = lower(sc->p[1]); sc->p = batws(sc->p + 2); }
    if (mode && mode != 'l' && mode != 'f') { sc_fail("for", "only /l and /f work"); return; }
    if (*sc->p == '"') { int n = 0; for (sc->p++; *sc->p && *sc->p != '"' && *sc->p != '\n'; sc->p++) if (n < 63) opts[n++] = *sc->p; opts[n] = 0; if (*sc->p) sc->p++; sc->p = batws(sc->p); }
    for (char *o = opts; *o; ) {
        if (starts(o, "tokens=*")) { whole = 1; o += 8; }
        else if (starts(o, "tokens=1") && !isnum(o[8]) && o[8] != ',') o += 8;
        else if (starts(o, "delims=")) { int n = 0; o += 7; while (*o && (*o != ' ' || !o[1]) && n < 7) delim[n++] = *o++; delim[n] = 0; if (!n) whole = 1; }
        else if (*o == ' ') o++;
        else { sc_fail(o, "this option of for /f does not work"); return; }
    }
    if (starts(sc->p, "%%")) sc->p++;
    if (*sc->p != '%' || !isalpha_(sc->p[1])) { sc_fail("for", "expected %%i"); return; }
    name[1] = sc->p[1]; name[2] = 0; sc->p = batws(sc->p + 2);
    if (!bat_word(sc->p, "in")) { sc_fail("for", "expected 'in'"); return; }
    sc->p = batws(sc->p + 2);
    if (*sc->p != '(') { sc_fail("for", "expected ( after 'in'"); return; }
    const char *s = ++sc->p; int q = 0;
    while (*sc->p && (q || *sc->p != ')')) { if (*sc->p == '"') q = !q; sc->p++; }
    const char *e = sc->p; if (*e) sc->p++;
    sc->p = batws(sc->p);
    if (!bat_word(sc->p, "do")) { sc_fail("for", "expected 'do'"); return; }
    const char *body = sc->p = batws(sc->p + 2);
    const char *line = b; int from = 0, step = 0, to = 0;
    if (doit) {
        struct out o = out_new(b, 1); bat_expand(s, e, &o);
        if (mode == 'l') {
            from = sint(b); const char *c = b; while (*c && *c != ',') c++;
            if (*c) step = sint(++c);
            while (*c && *c != ',') c++;
            if (*c) to = sint(c + 1);
        } else if (mode == 'f') {
            char *t = b; while (blank(*t)) t++;
            int n = slen(t); while (n && blank(t[n - 1])) t[--n] = 0;
            if (*t == '\'' && n > 1) {                  /* 'command' */
                struct cap c = cap_begin(res); struct out x = out_new(w, 0);
                t[n - 1] = 0; bat_build(t + 1, &x); if (!sc->bad) run(w);
                cap_end(c);
            } else if (*t == '"') { unesc(t); scopy(res, trimq(t), OUTMAX); }
            else {
                unesc(t); const char *f = filetext(t);
                if (!f) { err("for", t, "no such file"); doit = 0; } else scopy(res, f, OUTMAX);
            }
            line = res;
        } else {                                        /* words, file patterns */
            struct out x = out_new(res, 0);
            for (char *t = b; *t; t++) {
                if (*t == ESC && t[1]) olit(&x, *++t);
                else if (*t == '"') { ostr(&x, "\"\""); for (t++; *t && *t != '"'; t++) olit(&x, *t); if (!*t) break; }
                else if (blank(*t) || instr(*t, ",;\n")) ospace(&x);
                else if (*t == '\\') oput(&x, '/');
                else if (*t == '*' || *t == '?') oput(&x, *t);
                else olit(&x, *t);
            }
            oword(&x); line = res;
        }
    }
    int ran = 0;
    for (int i = from; doit && !sc->flow; i += step) {
        if (mode == 'l') { if (step < 0 ? i < to : i > to) break; char t[12]; vset(name, itos(i, t)); }
        else if (mode == 'f') {
            if (!sc_nextline(&line, w, OUTMAX)) break;
            char *t = w;
            if (!whole || opts[0] != 'd') while (*t && instr(*t, delim)) t++;
            if (!whole) { char *z = t; while (*z && !instr(*z, delim)) z++; *z = 0; }
            if (!*t) continue;
            vset(name, t);
        } else { if (!splitword(&line, w, OUTMAX)) break; vset(name, w); }
        sc->p = body; ran = 1;
        if (*body == '(') { sc->p++; bat_line(1, -1); } else bat_line(1, depth);
        if (stopped()) break;
    }
    if (!ran) { sc->p = body; if (*body == '(') { sc->p++; bat_line(0, -1); } else bat_line(0, depth); }
    struct scvar *v = vlook(name); if (v) v->name[0] = 0;
    pooln = m;
}
/* commands up to the end of the line; depth -1: up to the ) of a block */
static void bat_line(int doit, int depth) {
    if (scdepth > SCDEPTH) { sc_fail(0, "nested too deeply"); return; }
    scdepth++;
    if (depth == -1) {
        for (;;) {
            while (blank(*sc->p) || *sc->p == '\n') sc->p++;
            if (!*sc->p) { sc_fail(0, "missing )"); break; }
            if (*sc->p == ')') { sc->p++; break; }
            bat_line(doit && !sc->flow, 1);
            if (sc->bad) break;
        }
        const char *q = batws(sc->p);
        if (!sc->bad && instr(*q, "<>|") && q[1] != '|') sc_fail(0, "a ( ) block cannot be redirected");
        scdepth--; return;
    }
    int skip = 0;
    for (;;) {
        sc->p = batws(sc->p);
        if (!sc->p[0] || *sc->p == '\n' || (*sc->p == ')' && depth)) break;
        const char *p = sc->p; int quiet = 0, d = doit && !skip && !sc->flow;
        while (*p == '@' || blank(*p)) { quiet |= *p == '@'; p++; }
        if (d) { sc->at = p; if (stopped()) d = 0; }
        sc->p = p;
        if (*p == ':' || bat_word(p, "rem")) { while (*sc->p && *sc->p != '\n') sc->p++; break; }
        if (*p == '(') { sc->p++; bat_line(d, -1); }
        else if (bat_word(p, "if")) bat_if(d, depth);
        else if (bat_word(p, "for")) bat_for(d, depth);
        else { const char *e = bat_end(p, depth); if (e == p && *e && *e != '&' && *e != '|') e++; if (d) bat_simple(p, e, quiet); sc->p = e; }
        if (sc->bad) break;
        sc->p = batws(sc->p);
        if (starts(sc->p, "&&")) { skip = status != 0; sc->p += 2; }
        else if (starts(sc->p, "||")) { skip = status == 0; sc->p += 2; }
        else if (*sc->p == '&') { skip = 0; sc->p++; }
        else break;
    }
    scdepth--;
}
static void bat_run(void) {
    for (;;) {
        while (blank(*sc->p) || *sc->p == '\n' || *sc->p == ')') sc->p++;
        if (!*sc->p) return;
        bat_line(1, 0);
        if (sc->flow == F_GOTO) { sc->flow = F_NONE; sc->p = sc->jump; }
        if (stopped()) return;
    }
}
