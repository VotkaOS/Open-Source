/* ---------- VGA mode 13h (320x200, 256 colours) without the BIOS ---------- */
static const u8 mode13[] = { 0x63, 3,1,15,0,14,
    0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,0,0x41,0,0,0,0,0,0,0x9C,0x0E,0x8F,0x28,0x40,0x96,0xB9,0xA3,0xFF,
    0,0,0,0,0,0x40,5,15,0xFF, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0x41,0,15,0,0 };
static const u8 mode3[] = { 0x67, 3,0,3,0,2,
    0x5F,0x4F,0x50,0x82,0x55,0x81,0xBF,0x1F,0,0x4F,0x0D,0x0E,0,0,0,0x50,0x9C,0x0E,0x8F,0x28,0x1F,0x96,0xB9,0xA3,0xFF,
    0,0,0,0,0,0x10,0x0E,0,0xFF, 0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,0x0C,0,15,8,0 };
static void vreg(u16 port, u8 i, u8 v) { outb(port, i); outb(port + 1, v); }
static void setmode(const u8 *r) {
    outb(0x3C2, *r++);
    for (int i = 0; i < 5; i++) vreg(0x3C4, i, *r++);
    vreg(0x3D4, 0x11, 0x0E);                       /* unlock CRTC */
    for (int i = 0; i < 25; i++) vreg(0x3D4, i, *r++);
    for (int i = 0; i < 9; i++) vreg(0x3CE, i, *r++);
    for (int i = 0; i < 21; i++) { inb(0x3DA); outb(0x3C0, i); outb(0x3C0, *r++); }
    inb(0x3DA); outb(0x3C0, 0x20);
}
static u8 font[256 * 32], dac[768], back[64000];
static void fontio(int save) {                     /* the text font lives in plane 2 */
    volatile u8 *a = (volatile u8 *)0xA0000;
    vreg(0x3C4, 2, 4); vreg(0x3C4, 4, 7); vreg(0x3CE, 4, 2); vreg(0x3CE, 5, 0); vreg(0x3CE, 6, 4);
    for (int i = 0; i < 256 * 32; i++) if (save) font[i] = a[i]; else a[i] = font[i];
    vreg(0x3C4, 2, 3); vreg(0x3C4, 4, 2); vreg(0x3CE, 4, 0); vreg(0x3CE, 5, 0x10); vreg(0x3CE, 6, 0x0E);
}
static void gfx_on(void) {
    static const u8 pal[][3] = { {0,0,0}, {60,53,40}, {39,27,17}, {20,50,63}, {45,52,18}, {12,35,12}, {52,50,24},
        {63,62,57}, {13,12,14}, {18,12,8}, {48,46,44}, {7,8,13}, {62,62,62}, {63,50,14}, {58,12,10}, {30,32,40} };
    fontio(1); in_gfx = 1;
    outb(0x3C7, 0); for (int i = 0; i < 768; i++) dac[i] = inb(0x3C9);
    setmode(mode13);
    outb(0x3C8, 0); for (int i = 0; i < 48; i++) outb(0x3C9, pal[i / 3][i % 3]);
}
static void gfx_off(void) {
    setmode(mode3); fontio(0); in_gfx = 0;
    outb(0x3C8, 0); for (int i = 0; i < 768; i++) outb(0x3C9, dac[i]);
}
static void dot(int x, int y, u8 c) { if (x >= 0 && x < 320 && y >= 0 && y < 200) back[y * 320 + x] = c; }
static void rect(int x, int y, int w, int h, u8 c) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) dot(x + i, y + j, c); }
static void gtext(int x, int y, const char *s, u8 c) {
    for (; *s; s++, x += 8)
        for (int j = 0; j < 16; j++) for (int i = 0; i < 8; i++)
            if (font[(u8)*s * 32 + j] & (0x80 >> i)) dot(x + i, y + j, c);
}
static void show(void) { memcpy((void *)0xA0000, back, 64000); }

static const char *const sprite[6][16] = {
 {"","","      ####","     ######","     ######","      ####","     ######","      ####",
  "      ####","     ######","     ######","    ########","   ##########","  ############","  ############",""},
 {"","       # #","      #####","     #######","    ##.######","   ##########","  ###########","  ##### #####",
  "   ##  ######","       #####","      ######","     ######","    ########","   ##########","  ############",""},
 {"       ##","      ####","       ##","      ####","     ### ##","    ### ####","    ## #####","    ########",
  "     ######","      ####","     ######","      ####","    ########","  ############"," ##############",""},
 {"","  ##  ####  ##","  ##  ####  ##","  ############","  ############","    ########","     ######","     ######",
  "     ######","     ######","     ######","    ########","   ##########","  ############","  ############",""},
 {"       ##"," ##    ##    ##"," ##    ##    ##","  ##  ####  ##","  ##  ####  ##","  ### #### ###","  ############","   ##########",
  "   ##########","    ########","     ######","    ########","   ##########","  ############","  ############",""},
 {"       ##","     ######","       ##","       ##","  ###  ##  ###"," ##### ## #####"," ##############"," ##############",
  "  ############","   ##########","    ########","    ########","   ##########","  ############","  ############",""} };
static int ink(int t, int x, int y) {
    if (x < 0 || x > 15 || y < 0 || y > 15 || x >= slen(sprite[t][y])) return 0;
    return sprite[t][y][x] == '#';
}
static void piece(int x, int y, int q) {
    int t = iabs(q) - 1;
    for (int j = -1; j <= 16; j++) for (int i = -1; i <= 16; i++) {
        if (ink(t, i, j)) dot(x + i, y + j, q > 0 ? 7 : 8);
        else if (ink(t, i-1, j) || ink(t, i+1, j) || ink(t, i, j-1) || ink(t, i, j+1)) dot(x + i, y + j, q > 0 ? 9 : 10);
    }
}
