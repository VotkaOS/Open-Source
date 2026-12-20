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
    color = 0x0F; print("# "); color = textcolor;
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
