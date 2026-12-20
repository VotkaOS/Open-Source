/* ---------- the game ---------- */
#define UMAX 400
static struct pos hist_[UMAX + 1];
static struct mv moves_[UMAX];
static int nply, cmode, level = 2, cursq = 52, selsq = -1;    /* cmode: 0 white, 1 black, 2 two players */
static const char *result;

static int sx(int s) { return 4 + (cmode == 1 ? 7 - s % 8 : s % 8) * 24; }
static int sy(int s) { return 4 + (cmode == 1 ? 7 - s / 8 : s / 8) * 24; }
static void sqname(int s, char *o) { o[0] = 'a' + s % 8; o[1] = '8' - s / 8; }

static void render(const char *status) {
    struct pos *p = &hist_[nply];
    struct mv m[256]; int n = selsq >= 0 ? legal(p, m) : 0;
    rect(0, 0, 320, 200, 11);
    rect(2, 2, 196, 196, 9);
    for (int s = 0; s < 64; s++) {
        int x = sx(s), y = sy(s);
        u8 c = (s / 8 + s % 8) & 1 ? 2 : 1;
        if (nply && (s == moves_[nply-1].from || s == moves_[nply-1].to)) c = 6;
        if (p->b[s] == p->side * KING && in_check(p, p->side)) c = 14;
        if (s == selsq) c = 4;
        rect(x, y, 24, 24, c);
        if (p->b[s]) piece(x + 4, y + 4, p->b[s]);
        for (int i = 0; i < n; i++) if (m[i].from == selsq && m[i].to == s) {
            if (p->b[s]) for (int k = 0; k < 6; k++) { rect(x+k, y, 1, 6-k, 5); rect(x+23-k, y, 1, 6-k, 5); rect(x+k, y+18+k, 1, 6-k, 5); rect(x+23-k, y+18+k, 1, 6-k, 5); }
            else rect(x + 9, y + 9, 6, 6, 5);
        }
        if (s == cursq) { rect(x, y, 24, 2, 3); rect(x, y+22, 24, 2, 3); rect(x, y, 2, 24, 3); rect(x+22, y, 2, 24, 3); }
    }
    gtext(204, 4, "VOTKA CHESS", 13);
    gtext(204, 24, p->side > 0 ? "White to move" : "Black to move", 12);
    gtext(204, 40, status, result || in_check(p, p->side) ? 14 : 15);
    for (int i = nply > 4 ? nply - 4 : 0, row = 0; i < nply; i++, row++) {
        char t[10] = {0};
        sqname(moves_[i].from, t); t[2] = '-'; sqname(moves_[i].to, t + 3);
        gtext(224, 64 + row * 16, t, i == nply - 1 ? 12 : 15);
    }
    gtext(204, 136, "Enter select", 15);
    gtext(204, 152, "U  undo", 15);
    gtext(204, 168, "N  new game", 15);
    gtext(204, 184, "Q  quit", 15);
}
static void draw_all(const char *status) {
    render(status);
    show();
}

static int chess_menu(void) {
    static const char *opt[] = { "Play White vs computer", "Play Black vs computer", "Two players" };
    static const char *lv[] = { "< Level: Easy >", "< Level: Medium >", "< Level: Hard >" };
    int sel = cmode;
    for (;;) {
        rect(0, 0, 320, 200, 11);
        for (int i = 0; i < 8; i++) { rect(i * 40, 0, 40, 12, i & 1 ? 2 : 1); rect(i * 40, 188, 40, 12, i & 1 ? 1 : 2); }
        gtext(116, 22, "VOTKA CHESS", 13);
        for (int i = 0; i < 6; i++) piece(96 + i * 22, 46, i + 1);
        for (int i = 0; i < 4; i++) {
            const char *s = i < 3 ? opt[i] : lv[level - 1];
            if (i == sel) rect(48, 74 + i * 22, 224, 20, 2);
            gtext(160 - slen(s) * 4, 76 + i * 22, s, i == sel ? 12 : 15);
        }
        gtext(64, 168, "Arrows + Enter.  Q quit", 15);
        show();
        int k = getkey();
        if (k == 'q' || k == 27) return 0;
        if (k == K_UP) sel = (sel + 3) % 4;
        if (k == K_DOWN) sel = (sel + 1) % 4;
        if (sel == 3 && (k == K_RIGHT || k == '\n')) level = level % 3 + 1;
        else if (sel == 3 && k == K_LEFT) level = (level + 1) % 3 + 1;
        else if (k == '\n') { cmode = sel; return 1; }
    }
}

static const char *judge(const struct pos *p) {
    struct mv m[256];
    if (!legal(p, m)) return !in_check(p, p->side) ? "Stalemate" : p->side > 0 ? "Black wins!" : "White wins!";
    if (p->half >= 100) return "Draw: 50 moves";
    int minor = 0, other = 0;
    for (int i = 0; i < 64; i++) { int t = iabs(p->b[i]); if (t == KNIGHT || t == BISHOP) minor++; else if (t && t != KING) other++; }
    if (!other && minor < 2) return "Draw";
    int same = 0;                                  /* threefold repetition */
    for (int i = 0; i < nply; i++) {
        const struct pos *o = &hist_[i]; int j = 0;
        while (j < 64 && o->b[j] == p->b[j]) j++;
        same += j == 64 && o->side == p->side && o->castle == p->castle && o->ep == p->ep;
    }
    return same >= 2 ? "Draw: repeat" : 0;
}
static void play_move(struct mv m) {
    if (nply >= UMAX) return;
    hist_[nply + 1] = hist_[nply]; make(&hist_[nply + 1], m);
    moves_[nply++] = m; selsq = -1;
    result = judge(&hist_[nply]);
    if (!result && nply == UMAX) result = "Draw: too long";
}
static void new_game(void) { nply = 0; selsq = -1; result = 0; start_pos(&hist_[0]); cursq = cmode == 1 ? 12 : 52; }

static void pick(void) {                           /* Enter on cursq */
    struct pos *p = &hist_[nply];
    struct mv m[256]; int n = legal(p, m);
    for (int i = 0; i < n; i++) if (m[i].from == selsq && m[i].to == cursq) {
        struct mv c = m[i];
        if (c.promo) {
            for (;;) {
                draw_all("Q R B or N?");
                int k = getkey() | 32;
                if (k == 'q') c.promo = QUEEN; else if (k == 'r') c.promo = ROOK;
                else if (k == 'b') c.promo = BISHOP; else if (k == 'n') c.promo = KNIGHT; else continue;
                break;
            }
        }
        play_move(c); return;
    }
    selsq = p->b[cursq] * p->side > 0 && cursq != selsq ? cursq : -1;
}

static void chess(void) {
    pit_init();
    gfx_on();
    int running = chess_menu();
    new_game();
    while (running) {
        struct pos *p = &hist_[nply];
        if (!result && cmode != 2 && p->side != (cmode ? -1 : 1)) {
            draw_all("Thinking...");
            seed ^= pit_read() * 2654435761u;
            play_move(best_move(p, level + 1, seed));
            continue;
        }
        draw_all(result ? result : in_check(p, p->side) ? "CHECK!" : "Your move");
        int k = getkey();
        int flip = cmode == 1 ? -1 : 1, r = cursq / 8, f = cursq % 8;
        if (k >= 'A' && k <= 'Z') k += 32;
        if (k == 'q' || k == 27 || k == K_CTRL + 'c') break;
        if (k == 'n') { running = chess_menu(); new_game(); }
        if (k == 'u' && nply) {
            int me = cmode ? -1 : 1;
            do nply--; while (cmode != 2 && nply && hist_[nply].side != me);
            selsq = -1; result = 0;
        }
        if (k == K_UP) r -= flip;
        if (k == K_DOWN) r += flip;
        if (k == K_LEFT) f -= flip;
        if (k == K_RIGHT) f += flip;
        if (on(r, f)) cursq = r * 8 + f;
        if (k == '\n' && !result) pick();
    }
    gfx_off(); clear();
}
