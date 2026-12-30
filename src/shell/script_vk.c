/* ---------- .vk scripts: VotkaOS's own language ----------
 *
 *   let n = 3                     say "Hello {user}, {n + 1}"      ask name "Your name? "
 *   if n > 2 and x != "" { ... } else if ... { ... } else { ... }
 *   while COND { }   repeat 5 { }   loop { }   for i in 1..10 by 2 { }   for line in read("f") { }
 *   fn add(a, b) { return a + b }     break   continue   exit 1
 *   color red   at 10, 5   clear   sleep 2   pause
 *   $ ls -l | grep {name}         a shell command; its result is in 'status'
 */
static void vk_block(int top);

static const char *vk_skipstr(const char *s) {          /* s at a quote: the place after the string */
    char q = *s++;
    while (*s && *s != q) {
        if (*s == '\\' && s[1]) s += 2;
        else if (q == '"' && *s == '{') {
            int d = 0;
            do {
                if (*s == '"' || *s == '\'') { s = vk_skipstr(s); continue; }
                if (*s == '{') d++;
                if (*s == '}') d--;
                if (*s) s++;
            } while (*s && d);
        }
        else s++;
    }
    return *s ? s + 1 : s;
}
static int vk_comment(const char *s) { return *s == '#' || (*s == '/' && s[1] == '/'); }
static const char *vk_shellend(const char *s) { while (*s && *s != '\n') s++; return s; }
static const char *vk_skipblock(const char *s) {        /* s after a { : the place after its } */
    int d = 1, first = 1;                               /* first: at the start of a statement */
    while (*s) {
        if (*s == '"' || *s == '\'') { s = vk_skipstr(s); first = 0; continue; }
        if (vk_comment(s) || (first && *s == '$')) { s = vk_shellend(s); continue; }
        if (*s == '{') d++;
        if (*s == '}' && !--d) return s + 1;
        first = instr(*s, "{};\n") || (first && blank(*s));
        s++;
    }
    sc_fail(0, "a { is never closed");
    return s;
}
/* "text {expression}"  or  'text as it is' ; xp is at the quote */
static struct val vk_string(void) {
    char q = *xp; const char *start = xp, *end = vk_skipstr(xp);
    if (end[-1] != q || end == start + 1) { sc_fail(0, "a text is not closed with a quote"); return vnum(0); }
    if (xskip) { xp = end; return vnum(0); }
    const char *acc = vstr("").s; xp++;
    while (*xp != q && !sc->bad) {
        const char *s = xp; char c;
        while (*xp != q && *xp != '\\' && !(q == '"' && *xp == '{')) xp++;
        if (xp > s) acc = vcat(acc, s, xp - s);
        if (*xp == '\\') {
            c = xp[1]; xp += 2;
            c = c == 'n' ? '\n' : c == 't' ? '\t' : c;
            acc = vcat(acc, &c, 1);
        } else if (*xp == '{' && q == '"') {
            int par = xpar; xp++; xpar = 1;
            const char *t = vs(xeval(0)); xspace(); xpar = par;
            if (*xp != '}') { sc_fail(0, "missing } inside a text (write \\{ for a plain one)"); break; }
            xp++; acc = vcat(acc, t, slen(t));
        }
    }
    xp = end;
    struct val v = { 1, 0, acc }; return v;
}

/* ---- functions ---- */
static struct val vk_keyname(int k) {
    static const char *n[] = { "up", "down", "left", "right", "home", "end", "del", "pgup", "pgdn" };
    char c = k;
    if (k >= K_UP && k <= K_PGDN) return vstr(n[k - K_UP]);
    if (k == '\n') return vstr("enter");
    if (k == '\b') return vstr("backspace");
    if (k == '\t') return vstr("tab");
    if (k == 27) return vstr("esc");
    if (k == ' ') return vstr("space");
    if (k == K_CTRL + 'c') { stopkey = 1; return vstr(""); }
    if (k > K_CTRL) { char b[8] = "ctrl+"; b[5] = k - K_CTRL; b[6] = 0; return vstr(b); }
    return vtext(&c, k ? 1 : 0);
}
static int vk_find(const char *s, const char *t) {
    for (int i = 0; ; i++) { if (starts(s + i, t)) return i; if (!s[i]) return -1; }
}
static struct val vk_user(struct scfn *f, int n, struct val *a, int mark) {
    char name[24]; const char *p = f->body; int k = 0;     /* body: at the ( of the parameters */
    if (scdepth >= SCDEPTH) { ident(f->name, name); sc_fail(name, "functions call each other too deeply"); return vnum(0); }
    const char *sp = sc->p, *sx = xp, *at = sc->at; int ss = xskip, par = xpar, loops = sc->loops, lvl = sc->lvl;
    sc->lvl++; scdepth++;
    for (p++; ; ) {
        while (blank(*p) || *p == ',') p++;
        if (!isalpha_(*p)) break;
        p = ident(p, name);
        if (k < n) vsetat(name, vs(a[k]), sc->lvl);
        k++;
    }
    ident(f->name, name);
    if (k != n) sc_fail(name, n < k ? "too few arguments" : "too many arguments");
    p++; while (blank(*p) || *p == '\n') p++;
    sc->p = p + 1; sc->loops = 0; sc->ret = vnum(0); xskip = xpar = 0;
    if (!sc->bad) vk_block(0);
    if (sc->flow == F_RET) sc->flow = F_NONE;
    vdrop(sc->lvl - 1);
    scdepth--; sc->lvl = lvl;
    sc->p = sp; xp = sx; xskip = ss; xpar = par; sc->loops = loops;
    if (!sc->bad) sc->at = at;
    struct val v = sc->ret;
    if (v.str) { int len = slen(v.s) + 1; memmove(sm->tmp + mark, v.s, len); v.s = sm->tmp + mark; tmpn = mark + len; } else tmpn = mark;
    sc->ret = vnum(0);
    return v;
}
/* name, smallest and largest number of arguments */
static const struct { const char *name; int min, max; } vkfn[] = {
    { "len", 1, 1 }, { "upper", 1, 1 }, { "lower", 1, 1 }, { "trim", 1, 1 }, { "sub", 2, 3 }, { "find", 2, 2 }, { "word", 2, 2 },
    { "replace", 3, 3 }, { "int", 1, 1 }, { "str", 1, 1 }, { "chr", 1, 1 }, { "ord", 1, 1 }, { "abs", 1, 1 }, { "min", 2, 2 }, { "max", 2, 2 },
    { "rand", 2, 2 }, { "key", 0, 0 }, { "waitkey", 0, 0 }, { "read", 1, 1 }, { "write", 2, 2 }, { "append", 2, 2 }, { "exists", 1, 1 },
    { "isdir", 1, 1 }, { "run", 1, 1 }, { "args", 0, 0 }, { "arg", 1, 1 }, { "time", 0, 0 }, { "ms", 0, 0 }, { 0, 0, 0 } };

static struct val vk_call(const char *name, int n, struct val *a) {
    int mark = tmpn, k = 0;
    for (int i = 0; i < sc->nfn; i++)
        if (sc->fn[i].len == slen(name) && starts(sc->fn[i].name, name)) return vk_user(&sc->fn[i], n, a, mark);
    while (vkfn[k].name && !seq(vkfn[k].name, name)) k++;
    if (!vkfn[k].name) { sc_fail(name, "unknown function"); return vnum(0); }
    if (n < vkfn[k].min || n > vkfn[k].max) { sc_fail(name, n < vkfn[k].min ? "too few arguments" : "too many arguments"); return vnum(0); }
    const char *s = n ? vs(a[0]) : ""; int x = n ? (a[0].str ? sint(a[0].s) : a[0].n) : 0, y = n > 1 ? (a[1].str ? sint(a[1].s) : a[1].n) : 0;
    int len = slen(s);
    if (seq(name, "len")) return vnum(len);
    if (seq(name, "upper") || seq(name, "lower")) {
        struct val v = vtext(s, len); char *d = (char *)v.s;
        for (; *d; d++) { *d = lower(*d); if (*name == 'u' && *d >= 'a' && *d <= 'z') *d -= 32; }
        return v;
    }
    if (seq(name, "trim")) {
        while (len && (blank(s[len - 1]) || s[len - 1] == '\n')) len--;
        while (len && (blank(*s) || *s == '\n')) { s++; len--; }
        return vtext(s, len);
    }
    if (seq(name, "sub")) {                             /* sub(text, from, length) : from 0, negative = from the end */
        int l = n > 2 ? (a[2].str ? sint(a[2].s) : a[2].n) : len;
        if (y < 0) y += len;
        if (y < 0) y = 0;
        if (y > len) y = len;
        if (l < 0) l = 0;
        if (l > len - y) l = len - y;
        return vtext(s + y, l);
    }
    if (seq(name, "find")) return vnum(vk_find(s, vs(a[1])));
    if (seq(name, "word")) {                            /* word(text, 1) : first word */
        for (int i = 1; ; i++) {
            while (blank(*s) || *s == '\n') s++;
            int l = 0; while (s[l] && !blank(s[l]) && s[l] != '\n') l++;
            if (!l) return vstr("");
            if (i == y) return vtext(s, l);
            s += l;
        }
    }
    if (seq(name, "replace")) {
        const char *t = vs(a[1]), *r = vs(a[2]), *acc = vstr("").s; int ol = slen(t), rl = slen(r);
        if (!ol) return a[0];
        for (int i; (i = vk_find(s, t)) >= 0 && !sc->bad; s += i + ol) { acc = vcat(acc, s, i); acc = vcat(acc, r, rl); }
        struct val v = { 1, 0, vcat(acc, s, slen(s)) }; return v;
    }
    if (seq(name, "int")) return vnum(x);
    if (seq(name, "str")) return vstr(s);
    if (seq(name, "chr")) { char c = x; return vtext(&c, 1); }
    if (seq(name, "ord")) return vnum((u8)*s);
    if (seq(name, "abs")) return vnum(x < 0 ? -x : x);
    if (seq(name, "min")) return vnum(x < y ? x : y);
    if (seq(name, "max")) return vnum(x > y ? x : y);
    if (seq(name, "rand")) return vnum(y > x ? x + (int)(sc_random() % ((u32)y - (u32)x + 1u ? (u32)y - (u32)x + 1u : 1u)) : x);
    if (seq(name, "key")) return vk_keyname(pollkey());
    if (seq(name, "waitkey")) return vk_keyname(getkey());
    if (seq(name, "read")) {
        const char *t = filetext(s);
        if (!t) { sc_fail(s, "no such file (check it with exists)"); return vnum(0); }
        return vstr(t);
    }
    if (seq(name, "write") || seq(name, "append")) {
        const char *t = vs(a[1]); int ok = a_fwrite(s, t, slen(t), *name == 'a') == 0;
        if (!ok) err(name, s, "cannot write (4 KB max per file)");
        return vnum(ok);
    }
    if (seq(name, "exists")) return vnum(resolve(s) >= 0);
    if (seq(name, "isdir")) return vnum(a_fexists(s) == 2);
    if (seq(name, "run")) {                             /* output of a shell command */
        int m = pooln; char *b = palloc(), *line = palloc(); if (!line) return vnum(0);
        scopy(line, s, OUTMAX);
        const char *sx = xp; struct cap c = cap_begin(b);
        run(line); cap_end(c); xp = sx;
        int l = slen(b); while (l && b[l - 1] == '\n') l--;
        struct val v = vtext(b, l); pooln = m; return v;
    }
    if (seq(name, "args")) return vnum(sc->argc - 1);
    if (seq(name, "arg")) return x >= 0 && x < sc->argc ? vauto(sc->argv[x]) : vstr("");
    if (seq(name, "time")) return vnum(daysec());
    if (seq(name, "ms")) return vnum(ms() & 0x7FFFFFFF);
    return vnum(0);
}

/* ---- statements ---- */
static struct val vk_expr(void) {                       /* at sc->p */
    xp = sc->p; xskip = xpar = 0;
    struct val v = xeval(0);
    while (blank(*xp)) xp++;
    sc->p = xp; return v;
}
static void vkws(void) { while (blank(*sc->p)) sc->p++; }
static void vkskip(void) {                              /* also empty lines, ; and comments */
    for (;;) {
        if (blank(*sc->p) || *sc->p == '\n' || *sc->p == ';') sc->p++;
        else if (vk_comment(sc->p)) sc->p = vk_shellend(sc->p);
        else return;
    }
}
static int vk_open(void) {                              /* the { of a block, also on the next line */
    vkskip();
    if (sc->bad) return 0;
    if (*sc->p != '{') { sc_fail(0, "expected {"); return 0; }
    sc->p++; return 1;
}
/* runs a loop body; 1 = leave the loop */
static int vk_body(const char *body) {
    sc->p = body; sc->loops++; vk_block(0); sc->loops--;
    if (sc->flow == F_BREAK) { sc->flow = F_NONE; return 1; }
    if (sc->flow == F_CONT) sc->flow = F_NONE;
    return stopped();
}
static int vk_num(struct val v) {
    if (v.str && !isint(v.s)) { sc_fail(v.s, "this needs a number"); return 0; }
    return v.str ? sint(v.s) : v.n;
}
static int vk_colorname(void) {                         /* color name at sc->p, -1 = none */
    static const char *cn[] = { "black", "navy", "darkgreen", "teal", "maroon", "purple", "brown", "gray", "darkgray", "blue", "green", "cyan", "red", "pink", "yellow", "white", 0 };
    for (int i = 0; cn[i]; i++) if (kw(sc->p, cn[i])) { sc->p += slen(cn[i]); vkws(); return i; }
    return -1;
}
/* $ command {expression} ... : what comes out of { } is always plain text */
static void vk_shell(void) {
    int m = pooln; char *b = palloc(); if (!b) return;
    struct out o = out_new(b, 0);
    const char *s = sc->p + 1, *e = vk_shellend(s); char q = 0;
    while (s < e && !sc->bad) {
        if (*s == '\\' && (s[1] == '{' || s[1] == '}')) { olit(&o, s[1]); s += 2; }
        else if (*s == '{') {
            if (!q) ostr(&o, "\"\"");
            xp = s + 1; xskip = 0; xpar = 1;
            for (const char *t = vs(xeval(0)); *t; t++) olit(&o, *t);
            xspace();
            if (*xp != '}') sc_fail(0, "missing } (write \\{ for a plain one)");
            s = xp + 1;
        }
        else {
            if (q && *s == q) q = 0; else if (!q && (*s == '"' || *s == '\'')) q = *s;
            if (!q && blank(*s)) ospace(&o); else oput(&o, *s);
            s++;
        }
    }
    oword(&o); sc->p = e;
    if (o.over) sc_fail(0, "line is too long");
    if (!sc->bad) run(b);
    pooln = m;
}
static void vk_say(int nl) {
    vkws();
    if (*sc->p && !instr(*sc->p, "\n;}") && !vk_comment(sc->p)) for (;;) {
        const char *s = vs(vk_expr());
        if (sc->bad) return;
        print(s);
        if (*sc->p != ',') break;
        sc->p++; putc_(' ');
    }
    if (nl) putc_('\n');
}
static void vk_for(void) {
    char name[24]; int isrange = 0, from = 0, to = 0, by = 1;
    vkws(); sc->p = ident(sc->p, name); vkws();
    if (!name[0] || !kw(sc->p, "in")) { sc_fail(0, "expected: for NAME in ..."); return; }
    sc->p += 2;
    struct val v = vk_expr();
    if (!sc->bad && starts(sc->p, "..")) {
        isrange = 1; from = vk_num(v); sc->p += 2; to = vk_num(vk_expr());
        if (kw(sc->p, "by")) { sc->p += 2; by = vk_num(vk_expr()); if (!by && !sc->bad) sc_fail("by", "cannot be 0"); }
    }
    if (!vk_open()) return;
    const char *body = sc->p, *end = vk_skipblock(body), *line = isrange ? "" : vs(v);
    int mark = tmpn, m = pooln;
    char *b = palloc(); if (!b) return;
    for (int i = from; !sc->flow; i += by) {
        if (isrange) { if (by < 0 ? i < to : i > to) break; itos(i, b); }
        else if (!sc_nextline(&line, b, OUTMAX)) break;
        struct scvar *old = vlook(name);
        vsetat(name, b, old && old->lvl >= sc->base ? old->lvl : sc->lvl);
        tmpn = mark;
        if (vk_body(body) || (isrange && i == to)) break;
    }
    pooln = m;
    if (!sc->flow) sc->p = end;
}
static void vk_if(void) {
    int done = 0;
    for (;;) {
        struct val v;
        if (done) { xp = sc->p; xskip = 1; xpar = 0; v = xeval(0); xskip = 0; sc->p = xp; } else v = vk_expr();
        int t = !done && truth(v);
        for (int last = 0; ; last = 1) {                /* the block of 'if', then the one of 'else' */
            if (!vk_open()) return;
            const char *body = sc->p, *end = vk_skipblock(body);
            if (last) t = !done;
            if (t && !sc->bad) { vk_block(0); done = 1; if (sc->flow) return; }
            sc->p = end;
            if (last) return;
            const char *p = sc->p; vkskip();
            if (!kw(sc->p, "else")) { sc->p = p; return; }
            sc->p += 4; vkws();
            if (kw(sc->p, "if")) { sc->p += 2; break; }
        }
    }
}
static void vk_stmt(void) {
    char w[24]; const char *s = sc->p, *q; int mark = tmpn;
    sc->at = s;
    if (*s == '$') { vk_shell(); tmpn = mark; return; }
    q = ident(s, w);
    while (blank(*q)) q++;
    int assign = w[0] && ((*q == '=' && q[1] != '=') || (instr(*q, "+-*/%") && *q && q[1] == '='));
    if (w[0] && !assign) sc->p = s + slen(w);
    if (assign || seq(w, "let")) {
        int let = !assign, op = 0;
        if (let) { vkws(); q = ident(sc->p, w); while (blank(*q)) q++; if (!w[0] || *q != '=' || q[1] == '=') { sc_fail(0, "expected: let NAME = VALUE"); return; } }
        if (*q != '=') op = *q++;
        sc->p = q + 1;
        struct scvar *old = vlook(w);
        if (!let && (!old || old->lvl < sc->base)) { sc_fail(w, "unknown variable, make it with: let"); return; }
        struct val v = vk_expr();
        if (op && !sc->bad) v = xapply(op, vauto(sm->heap + vlook(w)->off), v);
        if (!sc->bad) vsetat(w, vs(v), let ? sc->lvl : vlook(w)->lvl);
    }
    else if (seq(w, "say")) vk_say(1);
    else if (seq(w, "print")) vk_say(0);
    else if (seq(w, "ask")) {
        char name[24]; vkws(); sc->p = ident(sc->p, name); vkws();
        if (!name[0]) { sc_fail(0, "expected: ask NAME \"question\""); return; }
        const char *t = *sc->p == '"' || *sc->p == '\'' ? vs(vk_expr()) : "? ";
        char in[256]; in[0] = 0;
        if (sc->in) status = !sc_nextline(&sc->in, in, 256); else sc_readkeys(t, in, 256);
        struct scvar *old = vlook(name);
        if (!sc->bad) vsetat(name, in, old && old->lvl >= sc->base ? old->lvl : sc->lvl);
    }
    else if (seq(w, "if")) { vk_if(); tmpn = mark; return; }
    else if (seq(w, "for")) { vk_for(); tmpn = mark; return; }
    else if (seq(w, "while") || seq(w, "loop") || seq(w, "repeat")) {
        const char *cond = sc->p, *end = 0; int n = *w == 'r' ? vk_num(vk_expr()) : 0;
        for (int i = 0; !sc->flow; i++) {
            if (*w == 'w') { sc->p = cond; sc->at = s; }
            int go = *w == 'l' || (*w == 'r' ? i < n : truth(vk_expr()));
            if (!end) { if (!vk_open()) return; cond = *w == 'w' ? cond : sc->p; } else if (*w == 'w') vk_open(); else sc->p = cond;
            const char *body = sc->p;
            if (!end) end = vk_skipblock(body);
            tmpn = mark;
            if (!go || sc->bad || vk_body(body)) break;
        }
        if (!sc->flow) sc->p = end;
        tmpn = mark; return;
    }
    else if (seq(w, "fn")) {                            /* already known, see vk_main */
        while (*sc->p && *sc->p != '{' && *sc->p != '\n') sc->p++;
        if (vk_open()) sc->p = vk_skipblock(sc->p);
        return;
    }
    else if (seq(w, "break") || seq(w, "continue")) {
        if (!sc->loops) sc_fail(w, "not inside a loop"); else sc->flow = *w == 'b' ? F_BREAK : F_CONT;
        return;
    }
    else if (seq(w, "return") || seq(w, "exit")) {
        vkws(); struct val v = vnum(0);
        if (*sc->p && !instr(*sc->p, "\n;}") && !vk_comment(sc->p)) v = vk_expr();
        if (sc->bad) return;
        if (*w == 'r') { sc->ret = v; sc->flow = F_RET; } else { status = vk_num(v) & 255; if (!sc->bad) sc->flow = F_EXIT; }
        return;
    }
    else if (seq(w, "color")) {                         /* color red   color white on blue   color */
        vkws(); int f = vk_colorname(), b = 0;
        if (f < 0 && *sc->p && !instr(*sc->p, "\n;}") && !vk_comment(sc->p)) { sc_fail(0, "unknown color. Try red green blue yellow cyan pink white gray black"); return; }
        if (f >= 0 && kw(sc->p, "on")) { sc->p += 2; vkws(); b = vk_colorname() & 7; }
        color = f < 0 ? textcolor : b << 4 | f;
    }
    else if (seq(w, "at")) {
        int x = vk_num(vk_expr()), y = 0;
        if (*sc->p == ',') { sc->p++; y = vk_num(vk_expr()); } else if (!sc->bad) sc_fail(0, "expected: at COLUMN, ROW");
        if (!sc->bad && !capture) { cx = x < 0 ? 0 : x >= W ? W - 1 : x; cy = y < 0 ? 0 : y >= H ? H - 1 : y; cursor(); }
    }
    else if (seq(w, "clear")) { if (!capture) clear(); }
    else if (seq(w, "sleep")) sleep_sec(vk_num(vk_expr()));
    else if (seq(w, "wait")) { int n = vk_num(vk_expr()); u32 t; npit_init(); t = ms(); while (!stopkey && n > 0 && ms() - t < (u32)n) watchkeys(); }
    else if (seq(w, "pause")) { struct cap c = { capture, caplen }; capture = 0; print("Press any key..."); vk_keyname(getkey()); putc_('\n'); cap_end(c); }
    else if (w[0] && *q == '(') { sc->p = s; vk_expr(); }
    else { if (!w[0]) { w[0] = *s; w[1] = 0; } sc_fail(w, *q == '(' ? "unknown function" : "unknown statement (shell commands start with $)"); return; }
    tmpn = mark;
    vkws();
    if (!sc->bad && !sc->flow && *sc->p && !instr(*sc->p, "\n;}") && !vk_comment(sc->p)) {
        char r[16]; int n = 0; while (n < 15 && sc->p[n] && sc->p[n] != '\n') { r[n] = sc->p[n]; n++; }
        r[n] = 0; sc_fail(r, "unexpected here");
    }
}
static void vk_block(int top) {                         /* statements up to the } */
    for (;;) {
        vkskip();
        if (!*sc->p) { if (!top) sc_fail(0, "a { is never closed"); return; }
        if (*sc->p == '}') {
            if (top) { sc->at = sc->p; sc_fail("}", "there is no { for it"); return; }
            sc->p++; return;
        }
        vk_stmt();
        if (stopped()) return;
    }
}
static void vk_main(void) {
    u8 saved = textcolor;
    int first = 1;                                      /* find all functions, so they can be used before their place */
    for (const char *s = sc->text; *s; ) {
        if (*s == '"' || *s == '\'') { s = vk_skipstr(s); first = 0; continue; }
        if (vk_comment(s) || (first && *s == '$')) { s = vk_shellend(s); continue; }
        if (first && kw(s, "fn")) {
            char name[24]; const char *at = s; s += 2; while (blank(*s)) s++;
            const char *n = s; s = ident(s, name); sc->at = at;
            while (blank(*s)) s++;
            if (!name[0] || *s != '(') { sc_fail(0, "expected: fn NAME(a, b) { ... }"); return; }
            if (sc->nfn == SCFN) { sc_fail(name, "too many functions"); return; }
            sc->fn[sc->nfn].name = n; sc->fn[sc->nfn].len = slen(name); sc->fn[sc->nfn++].body = s;
            while (*s && *s != ')' && *s != '\n') s++;
            const char *b = s + (*s == ')'); while (blank(*b) || *b == '\n') b++;
            if (*s != ')' || *b != '{') { sc_fail(name, "expected (a, b) { after the name"); return; }
            continue;
        }
        first = instr(*s, "{};\n") || (first && blank(*s));
        s++;
    }
    vk_block(1);
    color = saved;
}
