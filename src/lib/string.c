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
static void scat(char *d, const char *s, int max) { int n = slen(d); scopy(d + n, s, max - n); }
static int atoi_(const char *s) { int n = 0; while (*s >= '0' && *s <= '9') n = n * 10 + *s++ - '0'; return n; }
static char lower(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
