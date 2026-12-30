/* ---------- .sh scripts: a small POSIX-like shell ----------
 * The text is executed while it is read. With doit = 0 the same code only finds the end of a construct. */
static void sh_list(int doit);
static void sh_pipe(int doit, const char *in);
static void sh_compound(int doit);
static void sh_expand(const char *s, const char *e, struct out *o);

static void shws(void) { while (blank(*sc->p) || (sc->p[0] == '\\' && sc->p[1] == '\n')) sc->p += *sc->p == '\\' ? 2 : 1; }
static void shskip(void) {                      /* spaces, empty lines, comments and single ; */
    for (;;) {
        shws();
        if (*sc->p == '\n' || (*sc->p == ';' && sc->p[1] != ';')) sc->p++;
        else if (*sc->p == '#') while (*sc->p && *sc->p != '\n') sc->p++;
        else return;
    }
}
static int shword(const char *p, const char *w) {
    int n = slen(w); return starts(p, w) && (!p[n] || instr(p[n], " \t\n;()&|<>#"));
}
static int sh_closer(const char *p) {
    static const char *w[] = { "then", "do", "done", "fi", "else", "elif", "esac", "}", 0 };
    if (*p == ')' || starts(p, ";;")) return 1;
    for (int i = 0; w[i]; i++) if (shword(p, w[i])) return 1;
    return 0;
}
static int sh_expect(const char *w) {
    shskip();
    if (shword(sc->p, w)) { sc->p += slen(w); return 1; }
    if (!sc->bad) { char m[40] = "expected '"; scat(m, w, 40); scat(m, "'", 40); sc_fail(0, m); }
    return 0;
}
static const char *sh_paren(const char *s);
static const char *sh_quote(const char *s) {    /* s at a quote or \ : returns the place after it */
    char q = *s++;
    if (q == '\\') return *s ? s + 1 : s;
    while (*s && *s != q) {
        if (q == '"' && *s == '$' && (s[1] == '(' || s[1] == '{')) { s = sh_paren(s + 1); continue; }
        if (q == '"' && *s == '\\' && s[1]) s++;
        s++;
    }
    return *s ? s + 1 : s;
}
static const char *sh_paren(const char *s) {    /* s at ( or { : returns the place after the matching one */
    char a = *s, b = a == '(' ? ')' : '}'; int d = 0;
    while (*s) {
        if (instr(*s, "'\"\\`")) { s = sh_quote(s); continue; }
        if (*s == a) d++;
        else if (*s == b && !--d) return s + 1;
        s++;
    }
    return s;
}
static int sh_isfor(const char *p) {            /* does a compound command start here? */
    static const char *w[] = { "if", "while", "until", "for", "case", "{", "function", 0 };
    if (*p == '(') return 1;
    for (int i = 0; w[i]; i++) if (shword(p, w[i])) return 1;
    if (!isalpha_(*p)) return 0;
    while (isid(*p)) p++;
    while (blank(*p)) p++;
    if (*p++ != '(') return 0;
    while (blank(*p)) p++;
    return *p == ')';
}

/* the text should end here */
static void sh_junk(void) {
    char w[16]; int n = 0;
    if (!*sc->p || sc->flow || sc->bad) return;
    sc->at = sc->p;
    while (n < 15 && sc->p[n] && !instr(sc->p[n], " \t\n")) { w[n] = sc->p[n]; n++; }
    w[n] = 0; sc_fail(w, "unexpected here");
}

/* ---- $ expansion ---- */
/* runs the commands s..e and adds their output, without the last line ends */
static void sh_sub(const char *s, const char *e, struct out *o, int quoted) {
    int m = pooln; char *text = palloc(), *res = palloc();
    if (!res) { pooln = m; return; }
    scopy(text, s, e - s + 1 < OUTMAX ? e - s + 1 : OUTMAX);
    const char *p = sc->p; int cond = sc->cond;
    struct cap c = cap_begin(res);
    sc->p = text; sh_list(1); sh_junk(); sc->sub = 1;
    cap_end(c);
    sc->p = p; sc->cond = cond;
    if (sc->flow == F_EXIT && !sc->bad && !stopkey) sc->flow = F_NONE;      /* 'exit' only ends the $( ) */
    int n = slen(res); while (n && res[n - 1] == '\n') res[--n] = 0;
    oval(o, res, quoted);
    pooln = m;
}
static const char *sh_var(const char *name) {
    static char b[12];
    if (isnum(name[0])) { int i = sint(name); return i < sc->argc ? sc->argv[i] : 0; }
    if (name[0] == '#' && !name[1]) return itos(sc->argc - 1, b);
    if (name[0] == '?') return itos(status, b);
    if (name[0] == '$') return "1";
    return vget(name);
}
static void sh_args(struct out *o, int quoted, int star) {       /* $@ and $* */
    for (int i = 1; i < sc->argc; i++) {
        if (i > 1) { if (o->plain || (quoted && star)) olit(o, ' '); else ospace(o); }
        if (quoted && !o->plain) ostr(o, "\"\"");
        oval(o, sc->argv[i], quoted);
    }
}
/* ${...} : #x  x:-default  x:=default  x%end  x%%end  x#start  x##start */
static void sh_brace(const char *s, const char *e, struct out *o, int quoted) {
    char name[24], b[12]; int n = 0, len = *s == '#' && s + 1 < e;
    if (len) s++;
    if (isalpha_(*s)) s = ident(s, name);
    else { while (s < e && (isnum(*s) || (!n && instr(*s, "#@*?$"))) && n < 9) name[n++] = *s++; name[n] = 0; }
    const char *v = sh_var(name);
    if (len) { oval(o, itos(name[0] == '@' || name[0] == '*' ? sc->argc - 1 : v ? slen(v) : 0, b), 1); return; }
    if (s == e) { if (name[0] == '@' || name[0] == '*') sh_args(o, quoted, name[0] == '*'); else if (v) oval(o, v, quoted); return; }
    char op = *s; int m = pooln; char *w = palloc(), *t = palloc();
    if (!t) { pooln = m; return; }
    if (op == ':' && (s[1] == '-' || s[1] == '=' || s[1] == '+')) {
        struct out x = out_new(w, 1);
        int have = v && *v;
        if (have) scopy(t, v, OUTMAX);
        if (s[1] == '+' ? have : !have) { sh_expand(s + 2, e, &x); if (s[1] == '=') vset(name, w); oval(o, w, quoted); }
        else if (s[1] != '+') oval(o, t, quoted);
    } else if (op == '%' || op == '#') {
        int longest = s[1] == op; struct out x = out_new(w, 0);
        scopy(t, v ? v : "", OUTMAX);
        x.noglob = 1;                                    /* a pattern, not file names */
        sh_expand(s + 1 + longest, e, &x);
        int n = slen(t), at = -1;
        for (int i = 0; i <= n; i++) {
            int k = op == '%' ? (longest ? i : n - i) : (longest ? n - i : i);
            char keep = t[k]; int hit;
            if (op == '%') hit = gmatch(w, t + k);
            else { t[k] = 0; hit = gmatch(w, t); t[k] = keep; }
            if (hit) { at = k; break; }
        }
        if (at >= 0 && op == '%') t[at] = 0;
        oval(o, at >= 0 && op == '#' ? t + at : t, quoted);
    } else sc_fail(name, "this form of ${...} is not supported");
    pooln = m;
}
static const char *sh_dollar(const char *s, const char *e, struct out *o, int quoted) {
    if (*s == '`') {
        const char *q = s + 1; while (q < e && *q != '`') q++;
        sh_sub(s + 1, q, o, quoted); return q < e ? q + 1 : q;
    }
    s++;
    if (s < e && *s == '(') {
        const char *q = sh_paren(s);
        if (q > e || q[-1] != ')') { sc_fail(0, "missing )"); return e; }
        if (s[1] == '(' && q[-2] == ')') {
            int m = pooln; char *t = palloc(), b[12]; if (!t) return e;
            struct out x = out_new(t, 1);
            sh_expand(s + 2, q - 2, &x); oval(o, itos(arith(t), b), 1); pooln = m;
        } else sh_sub(s + 1, q - 1, o, quoted);
        return q;
    }
    if (s < e && *s == '{') {
        const char *q = sh_paren(s);
        if (q > e || q[-1] != '}') { sc_fail(0, "missing }"); return e; }
        sh_brace(s + 1, q - 1, o, quoted); return q;
    }
    char name[24] = { 0 };
    if (s < e && isalpha_(*s)) s = ident(s, name);
    else if (s < e && (isnum(*s) || instr(*s, "#@*?$"))) name[0] = *s++;
    else { olit(o, '$'); return s; }
    if (name[0] == '@' || name[0] == '*') { sh_args(o, quoted, name[0] == '*'); return s; }
    const char *v = sh_var(name);
    if (v) oval(o, v, quoted);
    return s;
}
/* quotes and $ in s..e; o->plain gives the text itself, otherwise a line for run() */
static void sh_expand(const char *s, const char *e, struct out *o) {
    int q = 0;
    while (s < e && !sc->bad) {
        char c = *s;
        if (c == '\\' && s + 1 < e && (!q || instr(s[1], "$\"\\`\n"))) { if (s[1] != '\n') olit(o, s[1]); s += 2; }
        else if (!q && c == '\'') {
            if (!o->plain) ostr(o, "\"\"");
            for (s++; s < e && *s != '\''; s++) olit(o, *s);
            s++;
        }
        else if (c == '"') { q = !q; if (q && !o->plain) ostr(o, "\"\""); s++; }
        else if (c == '$' || c == '`') s = sh_dollar(s, e, o, q);
        else { if (q || (c == '\t' && o->plain)) olit(o, c); else if (blank(c) || c == '\n') ospace(o); else oput(o, c); s++; }
    }
    if (!o->plain) oword(o);
    if (o->over) sc_fail(0, "line is too long");
}

/* ---- simple commands ---- */
/* end of the command at s: newline ; & && || ) or a | in front of while, for, if... */
static const char *sh_end(const char *s) {
    for (const char *b = s; *s; ) {
        if (instr(*s, "'\"\\`")) { s = sh_quote(s); continue; }
        if (*s == '$' && (s[1] == '(' || s[1] == '{')) { s = sh_paren(s + 1); continue; }
        if (instr(*s, "\n;)")) break;
        if (*s == '#' && (s == b || blank(s[-1]))) break;
        if (*s == '&' && s[1] != '>' && (s == b || s[-1] != '>')) break;
        if (*s == '|') {
            const char *n = s + 1; if (*n == '|') break;
            while (blank(*n) || *n == '\n') n++;
            if (sh_isfor(n)) break;
            s = n; continue;
        }
        s++;
    }
    return s;
}
static void sh_simple(const char *s, const char *e, const char *in) {
    int m = pooln, cmd = 0; char *b = palloc(); if (!b) return;
    sc->sub = 0;
    for (;;) {                                          /* NAME=value ... */
        char name[24]; const char *q;
        while (s < e && (blank(*s) || (*s == '\\' && s[1] == '\n'))) s += *s == '\\' ? 2 : 1;
        q = ident(s, name);
        int add = name[0] && *q == '+' && q[1] == '=';
        if (!name[0] || (!add && *q != '=')) break;
        s = q + 1 + add; q = s;
        while (q < e && !blank(*q)) q = instr(*q, "'\"\\`") ? sh_quote(q) : *q == '$' && (q[1] == '(' || q[1] == '{') ? sh_paren(q + 1) : q + 1;
        if (q > e) q = e;
        struct out o = out_new(b, 1);
        const char *old = add ? vget(name) : 0;
        if (old) ostr(&o, old);
        sh_expand(s, q, &o);
        if (sc->bad) { pooln = m; return; }
        vset(name, b);
        s = q;
    }
    if (s < e) {
        struct out o = out_new(b, 0);
        sh_expand(s, e, &o);
        if (!sc->bad && *b) { cmd = 1; run_in = in; run(b); }
    }
    if (!cmd && !sc->sub) status = 0;                   /* x=$(cmd) keeps the result of cmd */
    pooln = m;
}

/* ---- pipelines, && || ---- */
static int sh_file(char *name) {                        /* file name after < > >> */
    const char *s = sc->p; shws(); s = sc->p;
    while (*sc->p && !instr(*sc->p, " \t\n;|&<>)")) sc->p = instr(*sc->p, "'\"\\`") ? sh_quote(sc->p) : sc->p + 1;
    int m = pooln; char *b = palloc(); if (!b) return 0;
    struct out o = out_new(b, 1); sh_expand(s, sc->p, &o); scopy(name, b, 128); pooln = m;
    if (!*name && !sc->bad) sc_fail(0, "missing file name");
    return !sc->bad;
}
/* cat <<END ... END */
static const char *sh_heredoc(const char *s, const char *e) {
    while (s < e) {
        if (instr(*s, "'\"\\`")) { s = sh_quote(s); continue; }
        if (*s == '$' && (s[1] == '(' || s[1] == '{')) { s = sh_paren(s + 1); continue; }
        if (*s == '<' && s[1] == '<') return s;
        s++;
    }
    return 0;
}
/* *e is at the <<. Returns the command without it, sets *in to the text and *e to the end */
static const char *sh_here(const char *s, const char **e, int doit, const char **in) {
    char end[32]; int n = 0, raw = 0, tabs = 0; const char *h = *e, *q = h + 2;
    if (*q == '-') { tabs = 1; q++; }
    while (blank(*q)) q++;
    while (*q && !instr(*q, " \t\n;|&<>)")) { if (instr(*q, "'\"\\")) raw = 1; else if (n < 31) end[n++] = *q; q++; }
    end[n] = 0;
    char *cmd = palloc(), *text = palloc(), *body = palloc();
    if (!body) return 0;
    if (!n) { sc_fail("<<", "missing end word"); return 0; }
    scopy(cmd, s, h - s + 1 < OUTMAX ? h - s + 1 : OUTMAX);
    n = slen(cmd);
    while (*q && *q != '\n') { if (n < OUTMAX - 1) cmd[n++] = *q; q++; }
    cmd[n] = 0; n = 0;
    for (;;) {
        if (!*q) { sc_fail(end, "the end of this << text is missing"); return 0; }
        q++;
        if (tabs) while (*q == '\t') q++;
        int k = 0; while (q[k] && q[k] != '\n') k++;
        if (k == slen(end) && starts(q, end)) { q += k; break; }
        for (int i = 0; i <= k && q[i]; i++) if (n < OUTMAX - 1) text[n++] = q[i];
        q += k;
    }
    text[n] = 0; *in = text; *e = q;
    if (!raw && doit) {                                 /* $ works, quotes are ordinary characters */
        struct out o = out_new(body, 1);
        for (const char *p = text, *z = text + n; p < z && !sc->bad; ) {
            if (*p == '\\' && instr(p[1], "$`\\") && p[1]) { oput(&o, p[1]); p += 2; }
            else if (*p == '$' || *p == '`') p = sh_dollar(p, z, &o, 1);
            else oput(&o, *p++);
        }
        *in = body;
    }
    return cmd;
}
static void sh_pipe(int doit, const char *in) {
    int m = pooln; const char *s = sc->p;
    if (!sh_isfor(s)) {
        const char *e = sh_end(s);
        int more = *e == '|' && e[1] != '|';
        if (e == s) { if (!sc->bad) { sc->at = s; char b[2] = { *s, 0 }; sc_fail(b, "unexpected"); } return; }
        const char *h = sh_heredoc(s, e);
        if (h) {
            e = h;
            if (!(s = sh_here(s, &e, doit, &in))) return;
            if (doit && !sc->bad) sh_simple(s, s + slen(s), in);
            sc->p = e; pooln = m; return;
        }
        char *buf = doit && more ? palloc() : 0;
        if (doit && more && !buf) return;
        if (doit) { struct cap c = { capture, caplen }; if (more) cap_begin(buf); sh_simple(s, e, in); if (more) cap_end(c); }
        sc->p = e;
        if (more) { sc->p++; shskip(); sh_pipe(doit && !sc->flow, buf); }
        pooln = m; return;
    }
    /* if, while, { ... : find the end first, because "done < file" and "done | sort" come after it */
    char inf[128] = "", outf[128] = ""; int app = 0;
    sh_compound(0);
    if (sc->bad) return;
    for (;;) {
        shws();
        if (*sc->p == '<') { sc->p++; if (!sh_file(inf)) return; }
        else if (*sc->p == '>') { sc->p++; app = *sc->p == '>'; sc->p += app; if (!sh_file(outf)) return; }
        else break;
    }
    const char *end = sc->p; int more = *end == '|' && end[1] != '|';
    char *buf = 0;
    if (doit) {
        const char *old = sc->in;
        if (*inf) {
            const char *t = filetext(inf); char *copy = t ? palloc() : 0;
            if (!copy) { if (!t) err("shell", inf, "no such file"); doit = 0; }
            else { scopy(copy, t, OUTMAX); in = copy; }
        }
        if ((more || *outf) && doit && !(buf = palloc())) doit = 0;
        if (doit) {
            struct cap c = { capture, caplen };
            if (in) sc->in = in;
            if (buf) cap_begin(buf);
            sc->p = s; sh_compound(1);
            if (buf) cap_end(c);
            sc->in = old;
            if (*outf && !sc->bad && !seq(outf, "/dev/null")) {
                int f = resolve(outf); if (f < 0) f = create(outf, 0);
                if (f < 0 || fs[f].dir) err("shell", outf, "cannot write"); else fwrite_(f, buf, app);
            }
        }
    }
    sc->p = end;
    if (more) { sc->p++; shskip(); sh_pipe(doit && !sc->flow, *outf ? "" : buf); }
    pooln = m;
}
static void sh_andor(int doit) {
    int skip = 0;
    if (doit) sc->at = sc->p;
    for (;;) {
        int neg = 0; shws();
        if (*sc->p == '!' && blank(sc->p[1])) { neg = 1; sc->p++; shws(); }
        int d = doit && !skip && !sc->flow;
        sh_pipe(d, 0);
        if (d && neg) status = !status;
        if (sc->bad) return;
        shws();
        if (starts(sc->p, "&&")) skip = status != 0;
        else if (starts(sc->p, "||")) skip = status == 0;
        else {
            if (d && status && !neg && sc->errexit && !sc->cond && !sc->flow) sc->flow = F_EXIT;
            if (*sc->p == '&') sc->p++;                 /* no background jobs: it simply runs */
            return;
        }
        sc->p += 2; shskip();
    }
}
static void sh_list(int doit) {
    for (;;) {
        shskip();
        if (!*sc->p || sc->bad || sh_closer(sc->p)) return;
        sh_andor(doit && !stopped());
    }
}

/* ---- if while until for case { ( function ---- */
/* after a loop body: 1 = leave the loop */
static int sh_leave(void) {
    if (sc->flow == F_BREAK) { if (--sc->levels <= 0) sc->flow = F_NONE; return 1; }
    if (sc->flow == F_CONT) { if (--sc->levels <= 0) { sc->flow = F_NONE; return 0; } return 1; }
    return sc->flow != F_NONE;
}
static int sh_cond(int doit) {
    sc->cond++; sh_list(doit); sc->cond--;
    return doit && !sc->flow && status == 0;
}
static void sh_for(int doit) {
    char name[24]; int m = pooln;
    sc->p += 3; shws();
    if (starts(sc->p, "((")) {                          /* for ((i=0; i<5; i++)) */
        const char *q = sc->p + 2, *e = sh_paren(sc->p) - 2; char part[3][128]; int k = 0, n = 0;
        for (; q < e; q++) { if (*q == ';' && k < 2) { part[k++][n] = 0; n = 0; } else if (n < 127) part[k][n++] = *q; }
        part[k][n] = 0;
        if (k != 2) { sc_fail(0, "expected for ((start; test; step))"); return; }
        sc->p = e + 2;
        char *b = palloc(); if (!b) return;
        if (!sh_expect("do")) return;
        const char *body = sc->p;
        for (int i = 0; ; i++) {
            int go = doit && !sc->flow;
            if (go) {
                struct out o = out_new(b, 1);
                if (i) sh_expand(part[2], part[2] + slen(part[2]), &o); else sh_expand(part[0], part[0] + slen(part[0]), &o);
                arith(b); o = out_new(b, 1); sh_expand(part[1], part[1] + slen(part[1]), &o);
                go = !sc->bad && (!*b || arith(b));
            }
            sc->p = body; sh_list(go);
            if (!sh_expect("done") || !go || sh_leave()) break;
        }
        pooln = m; return;
    }
    sc->p = ident(sc->p, name);
    if (!name[0]) { sc_fail(0, "expected a name after 'for'"); return; }
    char *words = palloc(), *w = palloc(); if (!w) return;
    struct out o = out_new(words, 0);
    shskip();
    if (shword(sc->p, "in")) {
        const char *s = sc->p += 2, *e = sh_end(s);
        if (doit) sh_expand(s, e, &o);
        sc->p = e;
    } else if (doit) sh_args(&o, 1, 0);
    if (!sh_expect("do")) return;
    const char *body = sc->p, *line = words;
    for (;;) {
        int go = doit && !sc->flow && splitword(&line, w, OUTMAX);
        if (go) go = vset(name, w) != 0;
        sc->p = body; sh_list(go);
        if (!sh_expect("done") || !go || sh_leave()) break;
    }
    pooln = m;
}
static void sh_case(int doit) {
    int m = pooln, done = 0; char *v = palloc(), *b = palloc(); if (!b) return;
    sc->p += 4; shws();
    const char *s = sc->p;
    while (*sc->p && !blank(*sc->p) && *sc->p != '\n')
        sc->p = instr(*sc->p, "'\"\\`") ? sh_quote(sc->p) : *sc->p == '$' && (sc->p[1] == '(' || sc->p[1] == '{') ? sh_paren(sc->p + 1) : sc->p + 1;
    struct out o = out_new(v, 1);
    if (doit) { sh_expand(s, sc->p, &o); status = 0; }
    if (!sh_expect("in")) return;
    for (;;) {
        shskip();
        if (shword(sc->p, "esac")) { sc->p += 4; break; }
        if (*sc->p == '(') sc->p++;
        int hit = 0;
        for (;;) {                                      /* a|b*) */
            shws(); s = sc->p;
            while (*sc->p && !instr(*sc->p, "|)\n")) sc->p = instr(*sc->p, "'\"\\`") ? sh_quote(sc->p) : sc->p + 1;
            const char *e = sc->p; while (e > s && blank(e[-1])) e--;
            if (doit && !done && !hit) { o = out_new(b, 0); o.noglob = 1; sh_expand(s, e, &o); hit = gmatch(b, v); }
            if (*sc->p != '|') break;
            sc->p++;
        }
        if (*sc->p != ')') { sc_fail(0, "expected ) after the pattern in 'case'"); return; }
        sc->p++;
        sh_list(hit && doit && !sc->flow); done |= hit;
        if (sc->bad) return;
        shskip();
        if (starts(sc->p, ";;")) sc->p += 2;
        else if (!shword(sc->p, "esac")) { sh_expect("esac"); return; }
    }
    pooln = m;
}
static void sh_compound(int doit) {
    const char *p = sc->p;
    if (sc->bad) return;
    if (scdepth > SCDEPTH) { sc_fail(0, "nested too deeply"); return; }
    scdepth++;
    if (shword(p, "if")) {
        int done = 0;
        sc->p += 2;
        for (;;) {
            int take = sh_cond(doit && !done);
            if (!sh_expect("then")) break;
            if (doit && !done && !take && !sc->flow) status = 0;
            sh_list(take); done |= take; shskip();
            if (shword(sc->p, "elif")) { sc->p += 4; continue; }
            if (shword(sc->p, "else")) { sc->p += 4; sh_list(doit && !done && !sc->flow); }
            sh_expect("fi"); break;
        }
    } else if (shword(p, "while") || shword(p, "until")) {
        int until = *p == 'u'; const char *top = p + 5;
        for (;;) {
            sc->p = top;
            int go = doit && !sc->flow, t = sh_cond(go);
            go = go && !sc->flow && t != until;
            if (!sh_expect("do")) break;
            sh_list(go);
            if (!sh_expect("done")) break;
            if (!go) { if (doit && !sc->flow) status = 0; break; }
            if (sh_leave()) break;
        }
    } else if (shword(p, "for") || starts(p, "for((")) sh_for(doit);
    else if (shword(p, "case")) sh_case(doit);
    else if (shword(p, "{")) { sc->p++; sh_list(doit); sh_expect("}"); }
    else if (starts(p, "((")) {
        const char *e = sh_paren(p); int m = pooln; char *b = palloc();
        if (b && doit) { struct out o = out_new(b, 1); sh_expand(p + 2, e - 2, &o); if (!sc->bad) status = !arith(b); }
        sc->p = e; pooln = m;
    } else if (*p == '(') {                             /* ( ... ) : 'cd' and 'exit' stay inside */
        int dir = cwd;
        sc->p++; sh_list(doit);
        if (*sc->p == ')') sc->p++; else if (!sc->bad) sc_fail(0, "missing )");
        if (doit) { if (fs[dir].used) cwd = dir; if (sc->flow == F_EXIT && !sc->bad && !stopkey) sc->flow = F_NONE; }
    } else {                                            /* name() { ... }   function name { ... } */
        char name[24];
        if (shword(p, "function")) { sc->p += 8; shws(); }
        const char *n = sc->p; sc->p = ident(n, name); shws();
        int len = slen(name);
        if (*sc->p == '(') { sc->p++; shws(); if (*sc->p == ')') sc->p++; }
        shskip();
        const char *body = sc->p;
        if (*body != '{' && *body != '(') sc_fail(name, "expected { after the function name");
        else {
            sh_compound(0);
            int stay = (n >= sc->text && n < sc->text + OUTMAX) || (n >= sm->src[0] && n < sm->src[SCSRC]);
            if (doit && !sc->bad) {
                int i = 0; while (i < sc->nfn && !(sc->fn[i].len == len && starts(sc->fn[i].name, name))) i++;
                if (!stay) sc_fail(name, "functions cannot be defined here");
                else if (i == SCFN) sc_fail(name, "too many functions");
                else { sc->fn[i].name = n; sc->fn[i].len = len; sc->fn[i].body = body; if (i == sc->nfn) sc->nfn++; status = 0; }
            }
        }
    }
    scdepth--;
}

/* ---- commands that only exist inside a .sh script ---- */
static void sh_read(int argc, char **argv, const char *in) {
    const char *prompt = "", *names[8]; int n = 0, m = pooln;
    for (int i = 1; i < argc; i++) {
        if (seq(argv[i], "-p") && i + 1 < argc) prompt = argv[++i];
        else if (seq(argv[i], "-r")) ;
        else if (n < 8) names[n++] = argv[i];
    }
    if (!n) names[n++] = "REPLY";
    char *line = palloc(); if (!line) return;
    if (in) status = !sc_nextline(&in, line, OUTMAX);
    else if (sc->in) status = !sc_nextline(&sc->in, line, OUTMAX);
    else status = !sc_readkeys(prompt, line, 256);
    char *s = line;
    for (int i = 0; i < n; i++) {                       /* the last name gets the rest of the line */
        while (blank(*s)) s++;
        char *e = s;
        if (i == n - 1) { e = s + slen(s); while (e > s && blank(e[-1])) e--; }
        else while (*e && !blank(*e)) e++;
        char *next = *e ? e + 1 : e; *e = 0;
        char name[24]; if (*ident(names[i], name) || !name[0]) { err("read", names[i], "bad name"); break; }
        vset(name, s); s = next;
    }
    pooln = m;
}
static void sh_source(int argc, char **argv) {
    const char *t = argc > 1 ? filetext(argv[1]) : 0;
    if (!t) { err("source", argc > 1 ? argv[1] : 0, "no such file"); return; }
    if (nsrc == SCSRC) { sc_fail(argv[1], "too many files read with 'source'"); return; }
    char *d = sm->src[nsrc++]; int n = 0;
    for (; *t; t++) if (*t != '\r') d[n++] = *t;
    d[n] = 0;
    const char *p = sc->p; sc->p = d; sh_list(1);
    sh_junk();
    sc->p = p;
}
static int sh_builtin(int argc, char **argv, const char *in) {
    char *c = argv[0]; int n = argc > 1 ? sint(argv[1]) : -1;
    for (int i = 0; i < sc->nfn; i++) {                 /* the script's own functions come first */
        struct scfn *f = &sc->fn[i];
        if (!starts(f->name, c) || slen(c) != f->len) continue;
        if (scdepth >= SCDEPTH) { sc_fail(c, "functions call each other too deeply"); return 1; }
        const char *p = sc->p, *old = sc->in; char **v = sc->argv; int ac = sc->argc; char *self = argv[0];
        argv[0] = v[0]; sc->argv = argv; sc->argc = argc; sc->lvl++; sc->p = f->body; if (in) sc->in = in;
        status = laststatus;
        sh_compound(1);
        if (sc->flow == F_RET) sc->flow = F_NONE;
        vdrop(--sc->lvl); argv[0] = self;
        sc->p = p; sc->in = old; sc->argv = v; sc->argc = ac;
        return 1;
    }
    if (seq(c, ":")) return 1;
    if (seq(c, "exit") || seq(c, "return")) { status = argc < 2 ? laststatus : n & 255; sc->flow = *c == 'e' ? F_EXIT : F_RET; }
    else if (seq(c, "break") || seq(c, "continue")) { sc->levels = n < 1 ? 1 : n; sc->flow = *c == 'b' ? F_BREAK : F_CONT; }
    else if (seq(c, "shift")) { if (n < 1) n = 1; if (n < sc->argc) { sc->argv[n] = sc->argv[0]; sc->argv += n; sc->argc -= n; } else status = 1; }
    else if (seq(c, "read")) sh_read(argc, argv, in);
    else if (seq(c, "source") || seq(c, ".")) sh_source(argc, argv);
    else if (seq(c, "unset")) { for (int i = 1; i < argc; i++) { struct scvar *v = vlook(argv[i]); if (v && v->lvl >= sc->base) v->name[0] = 0; } }
    else if (seq(c, "export") || seq(c, "local") || seq(c, "readonly")) {
        for (int i = 1; i < argc; i++) {
            char name[24]; const char *q = ident(argv[i], name);
            if (!name[0] || (*q && *q != '=')) { err(c, argv[i], "bad name"); return 1; }
            struct scvar *v = *c == 'l' ? 0 : vlook(name);
            if (*c == 'l') vsetat(name, *q ? q + 1 : "", sc->lvl);
            else { if (*q || !v) v = vset(name, *q ? q + 1 : ""); if (v && *c == 'e') v->exp = 1; }
        }
    }
    else if (seq(c, "set")) {
        for (int i = 1; i < argc; i++) {
            if (seq(argv[i], "-e")) sc->errexit = 1;
            else if (seq(argv[i], "+e")) sc->errexit = 0;
            else { err("set", argv[i], "only set -e and set +e work"); return 1; }
        }
        if (argc == 1) for (int i = 0; i < SCVARS; i++) {
            struct scvar *v = &sm->var[i];
            if (v->name[0] && v->lvl >= sc->base) { print(v->name); putc_('='); print(sm->heap + v->off); putc_('\n'); }
        }
    }
    else if (seq(c, "eval")) {
        int m = pooln; char *b = palloc(); if (!b) return 1;
        for (int i = 1; i < argc; i++) { if (i > 1) scat(b, " ", OUTMAX); scat(b, argv[i], OUTMAX); }
        const char *p = sc->p; sc->p = b; sh_list(1); sc->p = p; pooln = m;
    }
    else return 0;
    return 1;
}
static void sh_main(void) { sh_list(1); sh_junk(); }
