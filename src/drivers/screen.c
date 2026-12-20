/* ---------- screen ---------- */
#define W 80
#define H 25
static volatile u16 *vga = (volatile u16 *)0xB8000;
static int cx, cy, scrolled;
static u8 color = 0x0A;

static void cursor(void) {
    u16 pos = cy * W + cx;
    outb(0x3D4, 14); outb(0x3D5, pos >> 8);
    outb(0x3D4, 15); outb(0x3D5, pos & 0xFF);
}
static void cell(int x, int y, char c, u8 col) { vga[y * W + x] = (col << 8) | (u8)c; }
static void clear(void) {
    for (int i = 0; i < W * H; i++) vga[i] = (color << 8) | ' ';
    cx = cy = 0; cursor();
}
static void scroll(void) {
    for (int i = 0; i < (H - 1) * W; i++) vga[i] = vga[i + W];
    for (int x = 0; x < W; x++) cell(x, H - 1, ' ', color);
    cy = H - 1; scrolled++;
}
static void vputc(char c) {
    if (c == '\n') { cx = 0; cy++; }
    else if (c == '\t') { do vputc(' '); while (cx % 8); return; }
    else { cell(cx, cy, c, color); if (++cx == W) { cx = 0; cy++; } }
    if (cy >= H) scroll();
    cursor();
}

/* output goes to the screen, or into a buffer for pipes and redirection */
#define OUTMAX 8192
static char *capture;
static int caplen;
static void putc_(char c) {
    if (!capture) vputc(c);
    else if (caplen < OUTMAX - 1) { capture[caplen++] = c; capture[caplen] = 0; }
}
static void print(const char *s) { while (*s) putc_(*s++); }
static void printn(int v) {
    char b[12]; int n = 0; u32 u = v;
    if (v < 0) { putc_('-'); u = -v; }
    do { b[n++] = '0' + u % 10; u /= 10; } while (u);
    while (n) putc_(b[--n]);
}
static void print2(int v) { putc_('0' + v / 10 % 10); putc_('0' + v % 10); }
static void err(const char *cmd, const char *what, const char *msg) {
    char *c = capture; capture = 0;          /* errors always go to the screen */
    print(cmd); print(": "); if (what) { print(what); print(": "); } print(msg); putc_('\n');
    capture = c;
}
