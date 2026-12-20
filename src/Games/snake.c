/* ---------- snake: endless, eats VK ---------- */
#define SW 38                      /* arena size in cells, each cell is 2 columns */
#define SH 21
#define SMAX 500                   /* the snake stops growing here, so the game never ends by filling up */
#define NROCK 40

/* PIT channel 0 as a polled 10 ms timer (interrupts stay off) */
static u16 pit_read(void) { outb(0x43, 0); u8 lo = inb(0x40); return lo | inb(0x40) << 8; }
static void pit_init(void) { outb(0x43, 0x34); outb(0x40, 11932 & 255); outb(0x40, 11932 >> 8); }

static u32 seed = 1;
static int rnd(int n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; }

static int sopt[5] = { 4, 0, 3, 0, 0 };   /* speed, walls, VK count, rocks, skin */
static const u8 skins[] = { 0x0A, 0x0B, 0x0D, 0x0E, 0x0C };
static const char *skinname[] = { "Green", "Cyan", "Pink", "Yellow", "Red" };

static void text(int x, int y, const char *s, u8 col) { while (*s) cell(x++, y, *s++, col); }
static void num(int x, int y, int v, u8 col) {
    char b[12]; int n = 0;
    do { b[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) cell(x++, y, b[--n], col);
}
static void tile(int p, char a, char b, u8 col) {
    int x = 2 + p % SW * 2, y = 2 + p / SW;
    cell(x, y, a, col); cell(x + 1, y, b, col);
}
static void box(int x1, int y1, int x2, int y2, u8 col) {
    for (int x = x1; x <= x2; x++) { cell(x, y1, 205, col); cell(x, y2, 205, col); }
    for (int y = y1; y <= y2; y++) { cell(x1, y, 186, col); cell(x2, y, 186, col); }
    cell(x1, y1, 201, col); cell(x2, y1, 187, col); cell(x1, y2, 200, col); cell(x2, y2, 188, col);
}

static int best_load(void) { int f = resolve("~/.snake"); return f < 0 || fs[f].dir ? 0 : atoi_(fs[f].data); }
static void best_save(int v) {
    int f = resolve("~/.snake");
    if (f < 0) f = create("~/.snake", 0);
    if (f < 0 || fs[f].dir) return;
    char b[12]; int i = 11; b[i] = 0;
    do { b[--i] = '0' + v % 10; v /= 10; } while (v);
    fwrite_(f, b + i, 0); sync_();
}

static int menu(void) {
    static const char *label[] = { "Speed", "Walls", "VK count", "Rocks", "Skin" };
    int sel = 0;
    for (;;) {
        for (int i = 0; i < W * H; i++) vga[i] = 0x0F00 | ' ';
        box(18, 3, 61, 20, 0x0B);
        text(32, 5, "V K   S N A K E", 0x0E);
        for (int i = 0; i < 18; i++) cell(30 + i, 7, 219, skins[sopt[4]]);
        text(49, 7, "VK", 0x4F);
        for (int i = 0; i < 5; i++) {
            u8 c = i == sel ? 0x70 : 0x07;
            text(26, 9 + i * 2, "                            ", c);
            text(28, 9 + i * 2, label[i], c);
            if (i == 0 || i == 2) num(46, 9 + i * 2, sopt[i], c);
            else if (i == 4) text(46, 9 + i * 2, skinname[sopt[4]], c);
            else text(46, 9 + i * 2, sopt[i] ? "On" : "Off", c);
        }
        text(28, 19, "Best score:", 0x0A); num(40, 19, best_load(), 0x0A);
        text(17, 22, "Up/Down select   Left/Right change   Enter start   Q quit", 0x08);
        int k = getkey(), d = k == K_RIGHT ? 1 : k == K_LEFT ? -1 : 0;
        if (k == '\n') return 1;
        if (k == 'q' || k == 'Q' || k == 27 || k == K_CTRL + 'c') return 0;
        if (k == K_UP) sel = (sel + 4) % 5;
        if (k == K_DOWN) sel = (sel + 1) % 5;
        if (!d) continue;
        if (sel == 0 || sel == 2) { sopt[sel] += d; if (sopt[sel] < 1) sopt[sel] = 9; if (sopt[sel] > 9) sopt[sel] = 1; }
        else if (sel == 4) sopt[4] = (sopt[4] + d + 5) % 5;
        else sopt[sel] ^= 1;
    }
}

/* grid: 0 empty, 1 snake, 2 VK, 3 golden VK, 4 rock */
static u8 grid[SW * SH];
static int place(u8 what, int head) {
    for (int t = 0; t < 2000; t++) {
        int p = rnd(SW * SH);
        int dx = p % SW - head % SW, dy = p / SW - head / SW;
        if (grid[p] || (what == 4 && dx * dx + dy * dy < 50)) continue;
        grid[p] = what;
        if (what == 2) tile(p, 'V', 'K', 0x4F);
        else if (what == 3) tile(p, 'V', 'K', 0x6E);
        else tile(p, 178, 178, 0x08);
        return p;
    }
    return -1;
}

/* returns 1 to play again, 0 to leave */
static int play(void) {
    static int body[SMAX];                 /* ring buffer of cells */
    static const int DX[] = { 0, 0, -1, 1 }, DY[] = { -1, 1, 0, 0 };
    int tail = 0, len = 3, dir = 3, queue[2], nq = 0, grow = 0;
    int score = 0, eaten = 0, gold = -1, goldleft = 0, wait = 0, pause = 0, dead = 0;
    int best = best_load(), speed = sopt[0];
    u8 skin = skins[sopt[4]];

    for (int i = 0; i < W * H; i++) vga[i] = 0x0F00 | ' ';
    box(1, 1, 78, 23, sopt[1] ? 0x0C : 0x09);
    text(3, 24, "Arrows/WASD move  P pause  +/- speed  R restart  M menu  Q quit", 0x08);
    memset(grid, 0, sizeof grid);
    int head = SH / 2 * SW + SW / 2;
    for (int i = 0; i < 3; i++) { body[i] = head - 2 + i; grid[body[i]] = 1; tile(body[i], 219, 219, skin); }
    tile(head, 254, 254, 0x0F);
    if (sopt[3]) for (int i = 0; i < NROCK; i++) place(4, head);
    for (int i = 0; i < sopt[2]; i++) place(2, head);

    u16 last = pit_read();
    for (;;) {
        int k = pollkey();
        if (k >= 'A' && k <= 'Z') k += 32;
        if (k == 'q' || k == 27 || k == K_CTRL + 'c') { if (score > best) best_save(score); return 0; }
        if (k == 'r' || k == 'm') { if (score > best) best_save(score); if (k == 'm' && !menu()) return 0; return 1; }
        if (k == '\n' && dead) return 1;
        if (k == 'p' || k == ' ') pause = !pause;
        if ((k == '+' || k == '=') && speed < 9) speed++;
        if (k == '-' && speed > 1) speed--;
        int nd = k == K_UP || k == 'w' ? 0 : k == K_DOWN || k == 's' ? 1 : k == K_LEFT || k == 'a' ? 2 : k == K_RIGHT || k == 'd' ? 3 : -1;
        int prev = nq ? queue[nq - 1] : dir;
        if (nd >= 0 && !pause && nq < 2 && (nd ^ prev) > 1) queue[nq++] = nd;   /* no reversing */

        text(3, 0, "SCORE", 0x08); num(9, 0, score, 0x0E);
        text(18, 0, "BEST", 0x08); num(23, 0, score > best ? score : best, 0x0A);
        text(32, 0, "LEVEL", 0x08); num(38, 0, 1 + eaten / 5, 0x0B);
        text(45, 0, "SPEED", 0x08); num(51, 0, speed, 0x0F);
        text(56, 0, "LENGTH", 0x08); num(63, 0, len, 0x0F);
        text(70, 0, pause ? "PAUSED" : "      ", 0x70 * pause);

        u16 t = pit_read();
        int ticked = t > last;             /* counter wrapped: 10 ms passed */
        last = t;
        if (!ticked || pause || dead) continue;
        /* delay in 10 ms ticks: faster with speed and level */
        int delay = 24 - speed * 2 - eaten / 5;
        if (delay < 4) delay = 4;
        if (++wait < delay) continue;
        wait = 0;

        if (nq) { dir = queue[0]; queue[0] = queue[1]; nq--; }
        int x = head % SW + DX[dir], y = head / SW + DY[dir];
        if (sopt[1] && (x < 0 || x >= SW || y < 0 || y >= SH)) dead = 1;
        x = (x + SW) % SW; y = (y + SH) % SH;       /* endless world: come out the other side */
        int next = y * SW + x;
        u8 hit = dead ? 0 : grid[next];
        if (hit == 4 || (hit == 1 && !(next == body[tail] && !grow))) dead = 1;
        if (dead) {
            if (score > best) best_save(score);
            box(24, 9, 55, 15, 0x0C);
            for (int r = 10; r < 15; r++) for (int c = 25; c < 55; c++) cell(c, r, ' ', 0x0F);
            text(35, 10, "GAME OVER", 0x0C);
            text(32, 12, "Score:", 0x0F); num(39, 12, score, 0x0E);
            text(27, 14, "Enter/R again   Q quit", 0x08);
            continue;
        }
        if (hit == 2) { score += 10; grow++; eaten++; }
        if (hit == 3) { score += 50; grow += 3; eaten++; gold = -1; }

        if (grow && len < SMAX) len++;
        else { int old = body[tail]; grid[old] = 0; tile(old, ' ', ' ', 0x0F); tail = (tail + 1) % SMAX; }
        if (grow) grow--;
        tile(head, 219, 219, skin);
        body[(tail + len - 1) % SMAX] = head = next;
        grid[head] = 1;
        tile(head, 254, 254, 0x0F);

        if (hit == 2) {
            place(2, head);
            if (gold < 0 && rnd(5) == 0) { gold = place(3, head); goldleft = 60; }
        }
        if (gold >= 0 && --goldleft == 0) { grid[gold] = 0; tile(gold, ' ', ' ', 0x0F); gold = -1; }
    }
}

static void snake(void) {
    outb(0x3D4, 0x0A); u8 cur = inb(0x3D5);
    outb(0x3D5, 0x20);                     /* hide the cursor */
    pit_init();
    seed ^= (u32)daysec() * 2654435761u ^ pit_read();
    if (!seed) seed = 1;
    if (menu()) while (play()) ;
    outb(0x3D4, 0x0A); outb(0x3D5, cur);
    clear();
}
