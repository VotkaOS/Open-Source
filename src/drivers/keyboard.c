/* ---------- keyboard ---------- */
enum { K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_DEL, K_PGUP, K_PGDN, K_CTRL = 512 };
static const char map[58] = {0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
    'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' '};
static const char smap[58] = {0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
    'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,'A','S','D','F','G','H','J','K','L',':','"','~',
    0,'|','Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '};

/* PS/2 mouse: only on while a plugin wants it. Position in 320x200, text cell = x / 4, y / 8 */
static int mouse_on, mouse_x = 160, mouse_y = 100, mouse_btn, mouse_n, mouse_len = 3;
static int mouse_dx, mouse_dy, mouse_wheel;                /* movement since somebody asked */
static void mouse_byte(u8 b) {
    static u8 p[4];
    if (!mouse_on || (!mouse_n && !(b & 8))) return;        /* bit 3 is always set in the first byte */
    p[mouse_n++] = b;
    if (mouse_n < mouse_len) return;
    mouse_n = 0; mouse_btn = p[0] & 7;
    if (mouse_len == 4) mouse_wheel += (signed char)(p[3] << 4) >> 4;
    if (p[0] & 0xC0) return;
    int dx = p[1] - (p[0] & 0x10 ? 256 : 0), dy = p[2] - (p[0] & 0x20 ? 256 : 0);
    mouse_dx += dx; mouse_dy -= dy; mouse_x += dx; mouse_y -= dy;
    mouse_x = mouse_x < 0 ? 0 : mouse_x > 319 ? 319 : mouse_x;
    mouse_y = mouse_y < 0 ? 0 : mouse_y > 199 ? 199 : mouse_y;
}
static void ps2_out(u16 port, u8 v) { for (int i = 0; i < 100000 && (inb(0x64) & 2); i++) ; outb(port, v); }
static int ps2_in(void) { for (int i = 0; i < 100000; i++) if (inb(0x64) & 1) return inb(0x60); return -1; }
static int mouse_cmd(u8 c) { ps2_out(0x64, 0xD4); ps2_out(0x60, c); for (int i = 0; i < 4; i++) if (ps2_in() == 0xFA) return 1; return 0; }
static int mouse_start(void) {
    if (mouse_on) return 1;
    while (inb(0x64) & 1) inb(0x60);
    ps2_out(0x64, 0xA8); ps2_out(0x64, 0x20);
    int c = ps2_in(); if (c < 0) return 0;
    ps2_out(0x64, 0x60); ps2_out(0x60, c & ~0x22);          /* mouse clock on, no interrupts: we poll */
    if (!mouse_cmd(0xF6)) return 0;
    static const u8 knock[] = { 0xF3, 200, 0xF3, 100, 0xF3, 80 };           /* this sequence switches the wheel on */
    for (int i = 0; i < 6; i++) mouse_cmd(knock[i]);
    mouse_len = mouse_cmd(0xF2) && ps2_in() == 3 ? 4 : 3;
    if (!mouse_cmd(0xF4)) return 0;
    mouse_n = mouse_btn = 0; mouse_on = 1; return 1;
}
static void mouse_stop(void) { if (mouse_on) { mouse_on = 0; mouse_cmd(0xF5); } }

/* returns 0 when no key is waiting */
static int rawkey(void) {
    static int shift, ctrl, caps, ext;
    for (;;) {
        u8 st = inb(0x64);
        if (!(st & 1)) return 0;
        u8 sc = inb(0x60);
        if (st & 0x20) { mouse_byte(sc); continue; } /* not from the keyboard */
        if (sc == 0xE0) { ext = 1; continue; }
        int e = ext; ext = 0;
        int up = sc & 0x80; sc &= 0x7F;
        if (sc == 0x2A || sc == 0x36) { if (!e) shift = !up; continue; }
        if (sc == 0x1D) { ctrl = !up; continue; }
        if (up) continue;
        if (sc == 0x3A) { caps = !caps; continue; }
        if (sc == 0x48) return K_UP;
        if (sc == 0x50) return K_DOWN;
        if (sc == 0x4B) return K_LEFT;
        if (sc == 0x4D) return K_RIGHT;
        if (sc == 0x47) return K_HOME;
        if (sc == 0x4F) return K_END;
        if (sc == 0x53) return K_DEL;
        if (sc == 0x49) return K_PGUP;
        if (sc == 0x51) return K_PGDN;
        if (sc == 0x1C) return '\n';
        if (sc >= 58 || !map[sc]) continue;
        char c = shift ? smap[sc] : map[sc];
        if (caps && lower(c) >= 'a' && lower(c) <= 'z') c ^= 32;
        return ctrl ? K_CTRL + lower(c) : c;
    }
}
/* while a script is busy: keep the keys for later, Ctrl+C asks it to stop */
#define KEYQ 512
static int stopkey, keyq[KEYQ], nkeyq;
static void addkey(int k) { if (nkeyq < KEYQ) keyq[nkeyq++] = k; }
static void watchkeys(void) {
    int k;
    while ((k = rawkey())) { if (k == K_CTRL + 'c') stopkey = 1; else addkey(k); }
}
static int pollkey(void) {
    if (!nkeyq) return rawkey();
    int k = keyq[0]; nkeyq--;
    for (int i = 0; i < nkeyq; i++) keyq[i] = keyq[i + 1];
    return k;
}
static void pointer_tick(void);             /* drivers/pointer.c */
static void pointer_hide(void);
static int getkey(void) { int k; while (!(k = pollkey())) pointer_tick(); pointer_hide(); return k; }
