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
    struct { u32 magic; char user[16], host[16]; int tz, utc; u32 pass; int hwtz; } c;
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
