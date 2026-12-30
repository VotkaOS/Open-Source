/* ---------- starting a script: run, sh, bat, ./FILE ---------- */
static int endswith(const char *s, const char *end) {
    int n = slen(s), m = slen(end);
    if (n < m) return 0;
    for (int i = 0; i < m; i++) if (lower(s[n - m + i]) != end[i]) return 0;
    return 1;
}
static int script_lang(const char *name, const char *text) {
    if (starts(text, "#!"))                             /* #!/bin/sh or #!/bin/vk wins over the file name */
        for (const char *p = text; *p && *p != '\n'; p++) { if (starts(p, "vk")) return L_VK; if (starts(p, "sh")) return L_SH; }
    if (endswith(name, ".sh")) return L_SH;
    if (endswith(name, ".vk")) return L_VK;
    if (endswith(name, ".bat") || endswith(name, ".cmd")) return L_BAT;
    return -1;
}
static void script_run(const char *text, int lang, int argc, char **argv, const char *in) {
    if (!scready) { memset(sm->var, 0, sizeof sm->var); scready = 1; }
    if (scdepth >= SCDEPTH) { err(argv[0], 0, "scripts start each other too deeply"); return; }
    struct script s; memset(&s, 0, sizeof s);
    int m = pooln, tm = tmpn, src = nsrc, n = 0, dir = cwd, old = oldcwd, ss = xskip, par = xpar;
    const char *sx = xp; u8 col = color;
    char *t = palloc(); if (!t) return;
    for (; *text; text++) if (*text != '\r') t[n++] = *text;      /* files made on Windows */
    t[n] = 0;
    s.up = sc; s.lang = lang; s.name = argv[0]; s.text = s.p = s.at = t; s.argc = argc; s.argv = argv; s.in = in; s.echo = 1;
    s.base = s.lvl = sc ? sc->lvl + 1 : 1;
    if (!sc) npit_init();
    status = 0; sc = &s; scdepth++;
    if (lang == L_VK) vk_main(); else if (lang == L_BAT) bat_run(); else sh_main();
    vdrop(s.base - 1);
    sc = s.up; scdepth--;
    pooln = m; tmpn = tm; nsrc = src; xp = sx; xskip = ss; xpar = par;
    if (lang != L_BAT) { cwd = fs[dir].used ? dir : 0; oldcwd = old; color = col; }   /* like cmd.exe, a .bat may change the folder */
    if (stopkey && !sc) { print("^C\n"); color = textcolor; }
}
static void script_file(int f, int lang, int argc, char **argv, const char *in) {
    if (lang < 0) lang = script_lang(fs[f].name, fs[f].data);
    if (lang < 0) { err(argv[0], 0, "not a script (.vk .sh .bat, or a first line like #!/bin/sh)"); status = 126; return; }
    script_run(fs[f].data, lang, argc, argv, in);
}
/* run FILE [ARGS] | sh FILE | sh -c "COMMANDS" | bat FILE */
static void cmd_run(int argc, char **argv, const char *in) {
    int lang = seq(argv[0], "sh") ? L_SH : seq(argv[0], "bat") ? L_BAT : seq(argv[0], "vk") ? L_VK : -1;
    if (lang == L_SH && argc > 2 && seq(argv[1], "-c")) { script_run(argv[2], L_SH, 1, argv, in); return; }
    if (argc < 2) { err(argv[0], 0, seq(argv[0], "run") ? "usage: run FILE [ARGS]   (.vk .sh .bat)" : "usage: sh FILE [ARGS]"); return; }
    int f = resolve(argv[1]);
    if (f < 0 || fs[f].dir) { err(argv[0], argv[1], "no such file"); status = 127; return; }
    script_file(f, lang, argc - 1, argv + 1, in);
}
/* a command that is not built in: ./a.sh  a.vk  or NAME for /bin/NAME.vk .sh .bat */
static int script_try(int argc, char **argv, const char *in) {
    static const char *ext[] = { "", ".vk", ".sh", ".bat" };
    const char *c = argv[0]; int path = 0, f = -1;
    for (const char *p = c; *p; p++) if (*p == '/' || *p == '.') path = 1;
    if (path) f = resolve(c);
    else for (int i = 0; i < 4 && f < 0; i++) {
        char p[64] = "/bin/";
        if (slen(c) > 40) return 0;
        scat(p, c, 64); scat(p, ext[i], 64); f = resolve(p);
    }
    if (f < 0 || fs[f].dir) return 0;
    script_file(f, -1, argc, argv, in);
    return 1;
}
