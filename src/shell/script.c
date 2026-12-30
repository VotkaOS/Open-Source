/* ---------- script runner: shared part ----------
 *
 *   run FILE [ARGS]    sh FILE    bat FILE    ./FILE    FILE.vk
 *
 * Three languages share the variables, the output buffers and the expression evaluator below:
 *   .sh  script_sh.c     .bat .cmd  script_bat.c     .vk  script_vk.c
 * The .sh and .bat parts turn each command into a line for run() (shell.c). In such a line the byte ESC
 * makes the next character ordinary text, so a value like "a;b" can never become a second command.
 */
#define SCMEM   0x500000u           /* fixed area like NETMEM: after the kernel copy that 'install' uses */
#define POOLN   128                 /* text buffers of OUTMAX bytes, used like a stack */
#define SCVARS  128
#define SCHEAP  65536               /* values of variables */
#define SCTMP   65536               /* strings of the expression being computed */
#define SCSRC   6                   /* files read with 'source' */
#define SCDEPTH 40                  /* nested scripts and function calls */
#define SCFN    32
#define ESC     1

struct scvar { char name[24]; int lvl, exp, off, cap; };
struct scmem {
    char pool[POOLN][OUTMAX];
    struct scvar var[SCVARS];
    char heap[SCHEAP], tmp[SCTMP + OUTMAX], src[SCSRC][DATAN];
};
#define sm ((struct scmem *)SCMEM)

struct val { int str, n; const char *s; };       /* a number, or a text when str is set */
enum { L_SH, L_BAT, L_VK };
enum { F_NONE, F_BREAK, F_CONT, F_RET, F_GOTO, F_EXIT };
struct scfn { const char *name; int len; const char *body; };
struct script {
    struct script *up;
    int lang; const char *name, *text, *p, *at;  /* p: reading position, at: start of the statement (for messages) */
    int argc; char **argv;
    int base, lvl;                               /* variable levels: the script itself, the running function */
    int flow, levels, bad;                       /* break, exit... on their way out */
    const char *in;                              /* what 'read' reads, 0 = keyboard */
    int cond, errexit, echo, delayed, loops, sub;
    const char *jump; struct val ret;
    struct scfn fn[SCFN]; int nfn;
};
static struct script *sc;                        /* the running script, 0 at the prompt */
static int pooln, heapn, tmpn, nsrc, scdepth, scready;
static const char *run_in;                       /* input for the next run() */

static void run(const char *line);
static void sleep_sec(int n);
static int iscmd(const char *s);

/* ---- buffers and output capture ---- */
static void sc_fail(const char *what, const char *msg);
static char *palloc(void) {
    if (pooln >= POOLN) {
        if (sc) sc_fail(0, "nested too deeply"); else err("shell", 0, "nested too deeply");
        return 0;
    }
    sm->pool[pooln][0] = 0;
    return sm->pool[pooln++];
}
struct cap { char *b; int n; };
static struct cap cap_begin(char *buf) { struct cap o = { capture, caplen }; capture = buf; caplen = 0; if (buf) buf[0] = 0; return o; }
static void cap_end(struct cap o) { capture = o.b; caplen = o.n; }

/* message with file name and line; ends the script */
static void sc_fail(const char *what, const char *msg) {
    status = 2;
    if (sc->bad) return;
    sc->bad = 1; sc->flow = F_EXIT;
    if (errto == 1) return;
    char *c = capture; if (!errto) capture = 0;
    print(sc->name);
    if (sc->at >= sc->text && sc->at < sc->text + OUTMAX) {
        int n = 1; for (const char *p = sc->text; p < sc->at; p++) n += *p == '\n';
        putc_(':'); printn(n);
    }
    print(": "); if (what) { print(what); print(": "); } print(msg); putc_('\n');
    if (!errto) capture = c;
}
/* true when the script must not go on (exit, break, error, Ctrl+C) */
static int stopped(void) {
    watchkeys();
    if (stopkey) { sc->flow = F_EXIT; status = 130; }
    return sc->flow != F_NONE;
}

/* ---- small text helpers ---- */
static int isalpha_(char c) { c = lower(c); return (c >= 'a' && c <= 'z') || c == '_'; }
static int isnum(char c) { return c >= '0' && c <= '9'; }
static int hexval(char c) { return isnum(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
static int isid(char c) { return isalpha_(c) || isnum(c); }
static int blank(char c) { return c == ' ' || c == '\t'; }
static int instr(char c, const char *set) { while (*set) if (*set++ == c) return 1; return 0; }
static const char *ident(const char *s, char *out) {        /* name at s, max 23 characters */
    int n = 0;
    if (isalpha_(*s)) while (isid(*s)) { if (n < 23) out[n++] = *s; s++; }
    out[n] = 0; return s;
}
static int sint(const char *s) {                            /* any text to a number, 0 when it is none */
    while (blank(*s)) s++;
    int neg = *s == '-'; if (*s == '-' || *s == '+') s++;
    u32 v = 0; while (isnum(*s)) v = v * 10 + (*s++ - '0');
    return neg ? -(int)v : (int)v;
}
static char *itos(int v, char *b) {
    char t[12]; int n = 0, k = 0; u32 u = v < 0 ? 0u - (u32)v : (u32)v;
    do { t[n++] = '0' + u % 10; u /= 10; } while (u);
    if (v < 0) b[k++] = '-';
    while (n) b[k++] = t[--n];
    b[k] = 0; return b;
}
static int isint(const char *s) { char b[12]; int n = slen(s); return n && n < 12 && seq(itos(sint(s), b), s); }  /* "42" yes, "042" no */
static u32 sc_random(void) {
    static u32 x;
    if (!x) x = (u32)daysec() * 2654435761u + 1;
    x ^= ms() * 40503u + npit_read();
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    if (!x) x = 2463534242u;
    return x >> 1;
}
static const char *filetext(const char *path) {
    int f = resolve(path);
    return f < 0 || fs[f].dir ? 0 : fs[f].data;
}
/* a line typed by the user; 0 on Ctrl+C */
static int sc_readkeys(const char *q, char *out, int max) {
    int n = 0; struct cap o = cap_begin(0);
    print(q);
    while (!stopkey) {
        int k = getkey();
        if (k == '\n') break;
        if (k == K_CTRL + 'c') { stopkey = 1; break; }
        if (k == '\b') {
            if (n) { n--; if (cx) cx--; else { cx = W - 1; cy--; } cell(cx, cy, ' ', color); cursor(); }
        } else if (k >= ' ' && k < 127 && n < max - 1) { out[n++] = k; putc_(k); }
    }
    out[n] = 0; putc_('\n'); cap_end(o);
    return !stopkey;
}
/* next line of a text; 0 at the end */
static int sc_nextline(const char **in, char *out, int max) {
    const char *s = *in; int n = 0;
    if (!*s) return 0;
    while (*s && *s != '\n') { if (n < max - 1) out[n++] = *s; s++; }
    out[n] = 0; *in = *s ? s + 1 : s;
    return 1;
}

/* ---- variables ---- */
static struct scvar *vlook(const char *name) {              /* the one the running code sees */
    struct scvar *best = 0;
    for (int i = 0; i < SCVARS; i++) {
        struct scvar *v = &sm->var[i];
        if (!v->name[0] || v->lvl > sc->lvl || !seq(v->name, name)) continue;
        if (v->lvl < sc->base && !v->exp) continue;                                  /* another script's */
        if (sc->lang == L_VK && v->lvl > sc->base && v->lvl < sc->lvl) continue;     /* another function's */
        if (!best || v->lvl > best->lvl) best = v;
    }
    return best;
}
static void heap_pack(void) {
    int from = 0, to = 0;
    for (;;) {
        struct scvar *b = 0;
        for (int i = 0; i < SCVARS; i++) {
            struct scvar *v = &sm->var[i];
            if (v->name[0] && v->off >= from && (!b || v->off < b->off)) b = v;
        }
        if (!b) break;
        from = b->off + b->cap;
        memmove(sm->heap + to, sm->heap + b->off, b->cap);
        b->off = to; to += b->cap;
    }
    heapn = to;
}
/* s must not point into the heap */
static struct scvar *vsetat(const char *name, const char *s, int lvl) {
    struct scvar *v = 0; int len = slen(s) + 1;
    for (int i = 0; i < SCVARS && !v; i++) if (sm->var[i].lvl == lvl && seq(sm->var[i].name, name)) v = &sm->var[i];
    if (!v) {
        for (int i = 0; i < SCVARS && !v; i++) if (!sm->var[i].name[0]) v = &sm->var[i];
        if (!v) { sc_fail(name, "too many variables"); return 0; }
        scopy(v->name, name, sizeof v->name); v->lvl = lvl; v->exp = 0; v->off = -1; v->cap = 0;
    }
    if (len > v->cap) {
        int cap = (len + 15) & ~15;
        v->off = -1; v->cap = 0;
        if (heapn + cap > SCHEAP) heap_pack();
        if (heapn + cap > SCHEAP) { v->name[0] = 0; sc_fail(name, "out of memory for variables"); return 0; }
        v->off = heapn; v->cap = cap; heapn += cap;
    }
    memcpy(sm->heap + v->off, s, len);
    return v;
}
static struct scvar *vset(const char *name, const char *s) {
    struct scvar *v = vlook(name);
    return vsetat(name, s, v && v->lvl >= sc->base ? v->lvl : sc->base);
}
static void vsetn(const char *name, int n) { char b[12]; vset(name, itos(n, b)); }
static void vdrop(int lvl) { for (int i = 0; i < SCVARS; i++) if (sm->var[i].lvl > lvl) sm->var[i].name[0] = 0; }

/* value of a variable or of a built-in name, 0 when it does not exist */
static const char *vget(const char *name) {
    static char b[256];
    struct scvar *v = vlook(name);
    if (v) return sm->heap + v->off;
    char n[24]; int k = 0; for (; name[k] && k < 23; k++) n[k] = lower(name[k]);
    n[k] = 0;
    int bat = sc->lang == L_BAT;
    if (!bat && sc->lang == L_SH && !seq(name, "USER") && !seq(name, "HOME") && !seq(name, "HOSTNAME") && !seq(name, "PWD") && !seq(name, "RANDOM")) return 0;
    if (seq(n, "user") || (bat && seq(n, "username"))) return cfg.user;
    if (seq(n, "hostname") || (bat && seq(n, "computername"))) return cfg.host;
    if (seq(n, "home") || (bat && seq(n, "userprofile"))) { scopy(b, "/home/", 256); scat(b, cfg.user, 256); return b; }
    if (seq(n, "pwd") || (bat && seq(n, "cd"))) { fullpath(cwd, b); return b; }
    if (sc->lang != L_VK && seq(n, "random")) return itos(sc_random() & 32767, b);
    if (seq(n, "status") || (bat && seq(n, "errorlevel"))) return itos(status, b);
    if (bat && (seq(n, "date") || seq(n, "time"))) {
        struct tm t; now(&t); struct cap o = cap_begin(b);
        if (n[0] == 'd') { printn(t.year); putc_('-'); print2(t.mon); putc_('-'); print2(t.day); }
        else { print2(t.h); putc_(':'); print2(t.m); putc_(':'); print2(t.s); }
        cap_end(o); return b;
    }
    return 0;
}

/* ---- building text ---- */
struct out { char *b; int n, max, plain, word, over, noglob; };     /* plain: just text; otherwise a line for run() */
static struct out out_new(char *b, int plain) { struct out o = { b, 0, OUTMAX, plain, 0, 0, 0 }; b[0] = 0; return o; }
static void oput(struct out *o, char c) { if (o->n < o->max - 1) o->b[o->n++] = c; else o->over = 1; o->b[o->n] = 0; }
static void ostr(struct out *o, const char *s) { while (*s) oput(o, *s++); }
static void olit(struct out *o, char c) { if (!o->plain && instr(c, " \t\n|><;&\"'*?[\001")) oput(o, ESC); oput(o, c); }

/* * ? [abc] against a name; ESC c is an ordinary c, a bare " only marks quoted text */
static int gmatch(const char *p, const char *s) {
    for (;;) {
        while (*p == '"') p++;
        if (!*p) return !*s;
        if (*p == '*') {
            while (*p == '*') p++;
            for (;; s++) { if (gmatch(p, s)) return 1; if (!*s) return 0; }
        }
        if (!*s) return 0;
        if (*p == '[') {
            const char *q = p + 1; int no = *q == '!' || *q == '^', hit = 0; if (no) q++;
            for (int first = 1; *q && (*q != ']' || first); first = 0) {
                if (q[1] == '-' && q[2] && q[2] != ']') { if (*s >= q[0] && *s <= q[2]) hit = 1; q += 3; }
                else { if (*q == *s) hit = 1; q++; }
            }
            if (*q) { if (hit == no) return 0; p = q + 1; s++; continue; }
        }
        if (*p != '?') { if (*p == ESC && p[1]) p++; if (*p != *s) return 0; }
        p++; s++;
    }
}
/* the word that ends here: replace a file pattern by the matching names */
static void oword(struct out *o) {
    char pat[256], dir[256]; const char *w = o->b + o->word, *stem = pat; int g = 0, l[MAXN], any = 0, dn = 0;
    if (!o->plain && !o->noglob) for (const char *p = w; *p; p++) { if (*p == ESC && p[1]) p++; else if (*p == '*' || *p == '?') g = 1; }
    if (g && slen(w) < 255) {
        scopy(pat, w, 256);
        for (char *p = pat; *p; p++) if (*p == '/') stem = p + 1;
        for (const char *p = pat; p < stem; p++) if (*p != ESC && *p != '"') dir[dn++] = *p;
        dir[dn] = 0;
        int d = dn ? resolve(dir) : cwd, n = d >= 0 && fs[d].dir ? list(d, l) : 0;
        for (int i = 0; i < n; i++) {
            const char *name = fs[l[i]].name;
            if ((name[0] == '.' && *stem != '.') || !gmatch(stem, name)) continue;
            if (!any) { o->n = o->word; o->b[o->n] = 0; } else oput(o, ' ');
            any = 1;
            for (int k = 0; k < dn; k++) olit(o, dir[k]);
            while (*name) olit(o, *name++);
        }
    }
    o->word = o->n;
}
static void ospace(struct out *o) { if (!o->plain) oword(o); oput(o, ' '); o->word = o->n; }
/* a value: quoted ones stay together, others are split at spaces */
static void oval(struct out *o, const char *s, int quoted) {
    for (; *s; s++) {
        if (o->plain || quoted) olit(o, *s);
        else if (blank(*s) || *s == '\n') ospace(o);
        else if (*s == '*' || *s == '?') oput(o, *s);
        else olit(o, *s);
    }
}
/* takes one word out of a line made for run() */
static int splitword(const char **line, char *out, int max) {
    const char *s = *line; char q = 0; int n = 0;
    while (*s == ' ') s++;
    if (!*s) return 0;
    for (; *s && (q || *s != ' '); s++) {
        if (*s == ESC && s[1]) s++;
        else if (q && *s == q) { q = 0; continue; }
        else if (!q && (*s == '"' || *s == '\'')) { q = *s; continue; }
        if (n < max - 1) out[n++] = *s;
    }
    out[n] = 0; *line = s; return 1;
}

/* ---- expressions: .vk uses all of it, $((...)) and set /a only the numbers ---- */
static const char *xp;                       /* reading position */
static int xskip, xpar;                      /* skipping the unused side of and/or; inside ( ) */

static struct val vnum(int n) { struct val v = { 0, n, "" }; return v; }
static char *tnew(int n) {                   /* n <= OUTMAX; when full, a spare buffer at the end */
    if (tmpn + n > SCTMP) { sc_fail(0, "texts are too long"); return sm->tmp + SCTMP; }
    char *s = sm->tmp + tmpn; tmpn += n; return s;
}
static struct val vtext(const char *s, int n) {
    if (n > OUTMAX - 1) { n = OUTMAX - 1; sc_fail(0, "text is too long (8 KB max)"); }
    char *d = tnew(n + 1); memcpy(d, s, n); d[n] = 0;
    struct val v = { 1, 0, d }; return v;
}
static struct val vstr(const char *s) { return vtext(s, slen(s)); }
static struct val vauto(const char *s) { return isint(s) ? vnum(sint(s)) : vstr(s); }   /* "42" becomes a number */
static const char *vs(struct val v) { if (v.str) return v.s; char b[12]; return vstr(itos(v.n, b)).s; }
static int truth(struct val v) { return v.str ? v.s[0] != 0 : v.n != 0; }
static const char *vcat(const char *a, const char *b, int bn) {
    int an = slen(a);
    if (an + bn > OUTMAX - 1) { sc_fail(0, "text is too long (8 KB max)"); return a; }
    if (a + an + 1 == sm->tmp + tmpn && tmpn + bn <= SCTMP) {       /* a is the newest text: make it longer */
        char *d = sm->tmp + tmpn - 1; memmove(d, b, bn); d[bn] = 0; tmpn += bn; return a;
    }
    char *d = tnew(an + bn + 1); memcpy(d, a, an); memcpy(d + an, b, bn); d[an + bn] = 0;
    return d;
}
static struct val vk_call(const char *name, int n, struct val *a);
static struct val vk_string(void);
static struct val xeval(int min);

static void xspace(void) { while (blank(*xp) || (xpar && *xp == '\n')) xp++; }
static int kw(const char *p, const char *w) { int n = slen(w); return starts(p, w) && !isid(p[n]); }
static int xop(int *prec, int *len) {
    char a = *xp, b = a ? xp[1] : 0;
    if (sc->lang == L_VK && a == '/' && b == '/') return 0;         /* a comment */
    *len = 2;
    if (a == '|' && b == '|') { *prec = 1; return 'o'; }
    if (a == '&' && b == '&') { *prec = 2; return 'a'; }
    if (a == '=' && b == '=') { *prec = 6; return '='; }
    if (a == '!' && b == '=') { *prec = 6; return 'n'; }
    if (a == '<' && b == '=') { *prec = 7; return 'l'; }
    if (a == '>' && b == '=') { *prec = 7; return 'g'; }
    if (a == '<' && b == '<') { *prec = 8; return 'L'; }
    if (a == '>' && b == '>') { *prec = 8; return 'R'; }
    if (sc->lang == L_VK && kw(xp, "or")) { *prec = 1; return 'o'; }
    if (sc->lang == L_VK && kw(xp, "and")) { *len = 3; *prec = 2; return 'a'; }
    *len = 1;
    *prec = a == '|' ? 3 : a == '^' ? 4 : a == '&' ? 5 : a == '<' || a == '>' ? 7 : a == '+' || a == '-' ? 9 : a == '*' || a == '/' || a == '%' ? 10 : 0;
    return *prec ? a : 0;
}
static struct val xapply(int op, struct val a, struct val b) {
    if (a.str != b.str && op != '+' && op != '*') {                 /* 5 == "5": compare as numbers when possible */
        if (a.str && isint(a.s)) a = vnum(sint(a.s));
        else if (b.str && isint(b.s)) b = vnum(sint(b.s));
    }
    if (a.str || b.str) {
        if (op == '+') { const char *t = vs(b); struct val v = { 1, 0, vcat(vs(a), t, slen(t)) }; return v; }
        if (op == '*' && a.str && !b.str) {
            struct val v = vstr(""); int n = slen(a.s);
            for (int i = 0; i < b.n && !sc->flow; i++) v.s = vcat(v.s, a.s, n);
            return v;
        }
        int c = instr(op, "=n<l>g") ? scmp(vs(a), vs(b)) : 0;
        switch (op) {
            case '=': return vnum(c == 0); case 'n': return vnum(c != 0);
            case '<': return vnum(c < 0);  case 'l': return vnum(c <= 0);
            case '>': return vnum(c > 0);  case 'g': return vnum(c >= 0);
        }
        sc_fail(a.str ? a.s : b.s, "this needs numbers"); return vnum(0);
    }
    int x = a.n, y = b.n;
    switch (op) {
        case '+': return vnum((u32)x + (u32)y); case '-': return vnum((u32)x - (u32)y); case '*': return vnum((u32)x * (u32)y);
        case '/': case '%':
            if (!y) { sc_fail(0, "division by zero"); return vnum(0); }
            if (y == -1) return vnum(op == '/' ? 0u - (u32)x : 0);
            return vnum(op == '/' ? x / y : x % y);
        case '=': return vnum(x == y); case 'n': return vnum(x != y);
        case '<': return vnum(x < y);  case 'l': return vnum(x <= y);
        case '>': return vnum(x > y);  case 'g': return vnum(x >= y);
        case '&': return vnum(x & y);  case '|': return vnum(x | y); case '^': return vnum(x ^ y);
        case 'L': return vnum((u32)x << (y & 31)); case 'R': return vnum(x >> (y & 31));
    }
    return vnum(0);
}
static struct val xprimary(void);
static struct val xvalue(void) {
    xspace();
    char c = *xp; int vk = sc->lang == L_VK;
    if (sc->bad) return vnum(0);
    if (c == '-' || c == '+' || c == '!' || c == '~') {
        xp++; struct val v = xprimary();
        if (c == '!') return vnum(!truth(v));
        if (xskip) return vnum(0);
        if (v.str && !isint(v.s)) { sc_fail(v.s, "this needs a number"); return vnum(0); }
        int n = v.str ? sint(v.s) : v.n;
        return vnum(c == '-' ? (int)(0u - (u32)n) : c == '~' ? ~n : n);
    }
    if (vk && kw(xp, "not")) { xp += 3; return vnum(!truth(xeval(3))); }
    if (c == '(') {
        xp++; xpar++; struct val v = xeval(0); xspace(); xpar--;
        if (*xp == ')') xp++; else sc_fail(0, "missing )");
        return v;
    }
    if (isnum(c)) {
        u32 v = 0;
        if (c == '0' && lower(xp[1]) == 'x') {
            for (xp += 2; hexval(lower(*xp)) >= 0; xp++) v = v << 4 | hexval(lower(*xp));
        } else while (isnum(*xp)) v = v * 10 + (*xp++ - '0');
        return vnum(v);
    }
    if (vk && (c == '"' || c == '\'')) return vk_string();
    if (isalpha_(c)) {
        char name[24]; xp = ident(xp, name);
        if (vk && seq(name, "true")) return vnum(1);
        if (vk && seq(name, "false")) return vnum(0);
        if (vk && *xp == '(') {
            struct val a[6]; int n = 0;
            xp++; xpar++; xspace();
            while (*xp != ')' && !sc->bad) {
                if (n == 6) { sc_fail(name, "too many arguments (6 max)"); break; }
                a[n++] = xeval(0); xspace();
                if (*xp == ',') { xp++; xspace(); } else if (*xp != ')') sc_fail(name, "missing )");
            }
            xpar--;
            if (sc->bad) return vnum(0);
            xp++;
            return xskip ? vnum(0) : vk_call(name, n, a);
        }
        if (xskip) return vnum(0);
        if (sc->lang == L_BAT) for (char *p = name; *p; p++) *p = lower(*p);
        const char *s = vget(name);
        if (!vk) return vnum(s ? sint(s) : 0);
        if (!s) { sc_fail(name, "unknown variable"); return vnum(0); }
        return vauto(s);
    }
    if (c && c != '\n') { char b[2] = { c, 0 }; sc_fail(b, "a value was expected here"); }
    else sc_fail(0, "a value is missing");
    return vnum(0);
}
static struct val xprimary(void) {
    static int depth;                        /* thousands of ( would run over the kernel's stack */
    struct val v = vnum(0);
    if (++depth > 200) sc_fail(0, "the expression is nested too deeply"); else v = xvalue();
    depth--; return v;
}
static struct val xeval(int min) {
    struct val v = xprimary();
    for (;;) {
        int prec, len; xspace();
        int op = sc->bad ? 0 : xop(&prec, &len);
        if (!op || prec <= min) return v;
        xp += len;
        if (op == 'a' || op == 'o') {
            int t = truth(v), skip = op == 'a' ? !t : t;
            xskip += skip; struct val r = xeval(prec); xskip -= skip;
            v = vnum(skip ? t : truth(r));
        } else {
            struct val r = xeval(prec);
            v = xskip || sc->bad ? vnum(0) : xapply(op, v, r);
        }
    }
}
/* numbers for .sh and .bat:  a+b*2   x=5   x+=1   x++ ,  separated by commas */
static int arith(const char *s) {
    int v = 0, mark = tmpn;
    const char *sxp = xp; int ss = xskip, sp = xpar;
    xp = s; xskip = 0; xpar = 1;
    for (;;) {
        char name[24]; xspace();
        int pre = starts(xp, "++") ? 1 : starts(xp, "--") ? -1 : 0;
        const char *q = ident(pre ? xp + 2 : xp, name); while (blank(*q)) q++;
        if (sc->lang == L_BAT) for (char *p = name; *p; p++) *p = lower(*p);
        int op = 0, l = 0;
        if (name[0] && *q == '=' && q[1] != '=') l = 1;
        else if (name[0] && instr(*q, "+-*/%&|^") && q[1] == '=') { op = *q; l = 2; }
        if (name[0] && (pre || starts(q, "++") || starts(q, "--"))) {
            const char *o = vget(name); int old = o ? sint(o) : 0, d = pre ? pre : *q == '+' ? 1 : -1;
            vsetn(name, old + d); v = pre ? old + d : old; xp = pre ? q : q + 2;
        } else if (*q && l) {
            xp = q + l; v = xeval(0).n;
            if (op && !sc->bad) { const char *o = vget(name); v = xapply(op, vnum(o ? sint(o) : 0), vnum(v)).n; }
            if (!sc->bad) vsetn(name, v);
        } else if (*xp) v = xeval(0).n;
        xspace();
        if (*xp == ',' && !sc->bad) { xp++; continue; }
        if (*xp && !sc->bad) sc_fail(xp, "cannot compute this");
        break;
    }
    xp = sxp; xskip = ss; xpar = sp; tmpn = mark;
    return v;
}

/* ---- commands that make sense at the prompt too: true false test [ printf ---- */
static int test_one(int n, char **a) {
    if (n && seq(a[0], "!")) return !test_one(n - 1, a + 1);
    if (n == 0) return 0;
    if (n == 1) return a[0][0] != 0;
    if (n == 2 && a[0][0] == '-' && a[0][1] && !a[0][2]) {
        char o = a[0][1];
        if (o == 'z') return !a[1][0];
        if (o == 'n') return a[1][0] != 0;
        int f = resolve(a[1]);
        if (f < 0) return 0;
        if (o == 'e' || o == 'r' || o == 'w') return 1;
        if (o == 'f') return !fs[f].dir;
        if (o == 'd') return fs[f].dir;
        if (o == 's') return fs[f].size > 0;
        if (o == 'x') return (fs[f].mode & 0111) != 0;
    }
    if (n == 3) {
        const char *o = a[1]; int x = sint(a[0]), y = sint(a[2]);
        if (seq(o, "=") || seq(o, "==")) return seq(a[0], a[2]);
        if (seq(o, "!=")) return !seq(a[0], a[2]);
        if (seq(o, "-eq")) return x == y;
        if (seq(o, "-ne")) return x != y;
        if (seq(o, "-lt")) return x < y;
        if (seq(o, "-le")) return x <= y;
        if (seq(o, "-gt")) return x > y;
        if (seq(o, "-ge")) return x >= y;
    }
    err("test", n > 1 ? a[n > 2] : a[0], "cannot understand this test");
    return -1;
}
static void cmd_test(int argc, char **argv) {
    int n = argc - 1, s = 1, r = 0, all = 1;                /* a -a b -o c :  -a binds stronger */
    if (argv[0][0] == '[') {
        if (!n || argv[n][0] != ']') { err(argv[0], 0, "missing ]"); status = 2; return; }
        n--;
    }
    for (int i = 1; i <= n + 1; i++) {
        int o = i <= n && seq(argv[i], "-o"), a = i <= n && seq(argv[i], "-a");
        if (i <= n && !o && !a) continue;
        int t = test_one(i - s, argv + s);
        if (t < 0) { status = 2; return; }
        all = all && t; s = i + 1;
        if (!a) { r = r || all; all = 1; }
    }
    status = !r;
}
/* \n \t \\ inside echo -e and printf */
static const char *put_escape(const char *s) {
    if (*s != '\\' || !s[1]) { putc_(*s); return s + 1; }
    char c = s[1];
    if (c == 'n') putc_('\n'); else if (c == 't') putc_('\t'); else if (c == '\\') putc_('\\');
    else { putc_('\\'); putc_(c); }
    return s + 2;
}
static void cmd_printf(int argc, char **argv) {
    int a = 2;
    if (argc < 2) { err("printf", 0, "usage: printf FORMAT [ARGS]"); return; }
    do {
        int first = a;
        for (const char *s = argv[1]; *s; ) {
            if (*s != '%') { s = put_escape(s); continue; }
            s++;
            int left = *s == '-', w = 0; if (left) s++;
            char pad = *s == '0' ? '0' : ' ';
            while (isnum(*s)) w = w * 10 + *s++ - '0';
            if (*s == '%') { putc_('%'); s++; continue; }
            char b[12]; const char *v = a < argc ? argv[a] : "";
            if (*s == 'd' || *s == 'i') v = itos(sint(v), b);
            else if (*s == 'c') { b[0] = *v; b[1] = 0; v = b; }
            else if (*s != 's') { err("printf", 0, "only %s %d %c and %% work"); return; }
            a++; s++;
            int n = w > 200 ? 0 : w - slen(v);
            if (!left) while (n-- > 0) putc_(pad);
            print(v);
            if (left) while (n-- > 0) putc_(' ');
        }
        if (a == first) break;
    } while (a < argc);
}
