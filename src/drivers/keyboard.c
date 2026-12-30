/* ---------- keyboard ---------- */
enum { K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_DEL, K_CTRL = 512 };
static const char map[58] = {0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
    'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/',0,'*',0,' '};
static const char smap[58] = {0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
    'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,'A','S','D','F','G','H','J','K','L',':','"','~',
    0,'|','Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '};

/* returns 0 when no key is waiting */
static int rawkey(void) {
    static int shift, ctrl, caps, ext;
    for (;;) {
        u8 st = inb(0x64);
        if (!(st & 1)) return 0;
        u8 sc = inb(0x60);
        if (st & 0x20) continue;                     /* not from the keyboard */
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
        if (sc == 0x1C) return '\n';
        if (sc >= 58 || !map[sc]) continue;
        char c = shift ? smap[sc] : map[sc];
        if (caps && lower(c) >= 'a' && lower(c) <= 'z') c ^= 32;
        return ctrl ? K_CTRL + lower(c) : c;
    }
}
/* while a script is busy: keep the keys for later, Ctrl+C asks it to stop */
static int stopkey, keyq[16], nkeyq;
static void watchkeys(void) {
    int k;
    while ((k = rawkey())) { if (k == K_CTRL + 'c') stopkey = 1; else if (nkeyq < 16) keyq[nkeyq++] = k; }
}
static int pollkey(void) {
    if (!nkeyq) return rawkey();
    int k = keyq[0]; nkeyq--;
    for (int i = 0; i < nkeyq; i++) keyq[i] = keyq[i + 1];
    return k;
}
static int getkey(void) { int k; while (!(k = pollkey())) ; return k; }
