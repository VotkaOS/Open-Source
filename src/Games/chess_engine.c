/* ---------- chess engine: full rules, alpha-beta search ---------- */
enum { PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING };
struct pos { signed char b[64]; int side, castle, ep, half; };   /* square 0 = a8, side +1 white */
struct mv { u8 from, to, promo; };
static int iabs(int v) { return v < 0 ? -v : v; }
static int on(int r, int f) { return r >= 0 && r < 8 && f >= 0 && f < 8; }
static const int KN[8][2] = {{1,2},{2,1},{-1,2},{-2,1},{1,-2},{2,-1},{-1,-2},{-2,-1}};
static const int DIR[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};

static void start_pos(struct pos *p) {
    static const int back[] = { ROOK, KNIGHT, BISHOP, QUEEN, KING, BISHOP, KNIGHT, ROOK };
    memset(p, 0, sizeof *p);
    for (int i = 0; i < 8; i++) { p->b[i] = -back[i]; p->b[8+i] = -PAWN; p->b[48+i] = PAWN; p->b[56+i] = back[i]; }
    p->side = 1; p->castle = 15; p->ep = -1;
}
static int attacked(const struct pos *p, int sq, int by) {
    int r = sq / 8, f = sq % 8;
    for (int df = -1; df <= 1; df += 2)
        if (on(r + by, f + df) && p->b[(r + by) * 8 + f + df] == by * PAWN) return 1;
    for (int i = 0; i < 8; i++) {
        int y = r + KN[i][0], x = f + KN[i][1];
        if (on(y, x) && p->b[y * 8 + x] == by * KNIGHT) return 1;
    }
    for (int d = 0; d < 8; d++)
        for (int k = 1; ; k++) {
            int y = r + DIR[d][0] * k, x = f + DIR[d][1] * k;
            if (!on(y, x)) break;
            int q = p->b[y * 8 + x] * by;
            if (!p->b[y * 8 + x]) continue;
            if (q == QUEEN || q == (d < 4 ? ROOK : BISHOP) || (q == KING && k == 1)) return 1;
            break;
        }
    return 0;
}
static int in_check(const struct pos *p, int side) {
    for (int i = 0; i < 64; i++) if (p->b[i] == side * KING) return attacked(p, i, -side);
    return 0;
}
static void add(struct mv *m, int *n, int from, int to, int pawn) {
    if (pawn && (to < 8 || to >= 56)) for (int q = QUEEN; q >= KNIGHT; q--) m[(*n)++] = (struct mv){ from, to, q };
    else m[(*n)++] = (struct mv){ from, to, 0 };
}
static int pseudo(const struct pos *p, struct mv *m) {
    int n = 0, s = p->side;
    for (int i = 0; i < 64; i++) {
        int pc = p->b[i] * s, r = i / 8, f = i % 8;
        if (pc <= 0) continue;
        if (pc == PAWN) {
            int y = r - s;
            if (!on(y, f)) continue;
            if (!p->b[y * 8 + f]) {
                add(m, &n, i, y * 8 + f, 1);
                if (r == (s > 0 ? 6 : 1) && !p->b[(y - s) * 8 + f]) add(m, &n, i, (y - s) * 8 + f, 0);
            }
            for (int df = -1; df <= 1; df += 2)
                if (on(y, f + df) && (p->b[y * 8 + f + df] * s < 0 || y * 8 + f + df == p->ep)) add(m, &n, i, y * 8 + f + df, 1);
        } else if (pc == KNIGHT || pc == KING) {
            for (int d = 0; d < 8; d++) {
                int y = r + (pc == KING ? DIR : KN)[d][0], x = f + (pc == KING ? DIR : KN)[d][1];
                if (on(y, x) && p->b[y * 8 + x] * s <= 0) add(m, &n, i, y * 8 + x, 0);
            }
            int home = s > 0 ? 60 : 4, bits = s > 0 ? p->castle : p->castle >> 2;
            if (pc == KING && i == home && !attacked(p, home, -s)) {
                if ((bits & 1) && p->b[home+3] == s * ROOK && !p->b[home+1] && !p->b[home+2] && !attacked(p, home+1, -s))
                    add(m, &n, i, home + 2, 0);
                if ((bits & 2) && p->b[home-4] == s * ROOK && !p->b[home-1] && !p->b[home-2] && !p->b[home-3] && !attacked(p, home-1, -s))
                    add(m, &n, i, home - 2, 0);
            }
        } else {
            for (int d = pc == BISHOP ? 4 : 0; d < (pc == ROOK ? 4 : 8); d++)
                for (int k = 1; ; k++) {
                    int y = r + DIR[d][0] * k, x = f + DIR[d][1] * k;
                    if (!on(y, x) || p->b[y * 8 + x] * s > 0) break;
                    add(m, &n, i, y * 8 + x, 0);
                    if (p->b[y * 8 + x]) break;
                }
        }
    }
    return n;
}
static void make(struct pos *p, struct mv m) {
    int s = p->side, pc = p->b[m.from] * s;
    p->half = (pc == PAWN || p->b[m.to]) ? 0 : p->half + 1;
    if (pc == PAWN && m.to == p->ep) p->b[m.to + 8 * s] = 0;
    p->ep = (pc == PAWN && iabs(m.to - m.from) == 16) ? (m.from + m.to) / 2 : -1;
    if (pc == KING && m.to - m.from == 2) { p->b[m.from + 1] = p->b[m.from + 3]; p->b[m.from + 3] = 0; }
    if (pc == KING && m.from - m.to == 2) { p->b[m.from - 1] = p->b[m.from - 4]; p->b[m.from - 4] = 0; }
    p->b[m.to] = m.promo ? s * m.promo : p->b[m.from];
    p->b[m.from] = 0;
    int sq[2] = { m.from, m.to };
    for (int i = 0; i < 2; i++) {
        if (sq[i] == 60) p->castle &= ~3;
        if (sq[i] == 63) p->castle &= ~1;
        if (sq[i] == 56) p->castle &= ~2;
        if (sq[i] == 4) p->castle &= ~12;
        if (sq[i] == 7) p->castle &= ~4;
        if (sq[i] == 0) p->castle &= ~8;
    }
    p->side = -s;
}
static int legal(const struct pos *p, struct mv *out) {
    struct mv m[256]; int n = pseudo(p, m), k = 0;
    for (int i = 0; i < n; i++) {
        struct pos q = *p; make(&q, m[i]);
        if (!in_check(&q, p->side)) out[k++] = m[i];
    }
    return k;
}

static const int VAL[] = { 0, 100, 320, 330, 500, 900, 0 };
static int eval(const struct pos *p) {          /* from the side to move */
    int s = 0, big = 0;
    for (int i = 0; i < 64; i++) if (iabs(p->b[i]) > PAWN) big += VAL[iabs(p->b[i])];
    for (int i = 0; i < 64; i++) {
        int q = p->b[i]; if (!q) continue;
        int c = q > 0 ? 1 : -1, t = q * c, r = i / 8, f = i % 8;
        int mid = 14 - iabs(2 * r - 7) - iabs(2 * f - 7);       /* 0 corner .. 12 centre */
        int adv = c > 0 ? 6 - r : r - 1, v = VAL[t];
        if (t == PAWN) v += adv * 6 + (f == 3 || f == 4 ? adv * 4 : 0);
        else if (t == KING) v += big > 2600 ? -mid * 4 - adv * 8 : mid * 4;
        else if (t != ROOK && t != QUEEN) v += mid * 3;
        else v += mid;
        s += c * v;
    }
    return s * p->side;
}
static void order(const struct pos *p, struct mv *m, int n) {   /* captures first */
    int sc[256];
    for (int i = 0; i < n; i++) {
        int v = iabs(p->b[m[i].to]);
        sc[i] = (v ? VAL[v] * 10 - VAL[iabs(p->b[m[i].from])] / 10 + 1000 : 0) + VAL[m[i].promo];
    }
    for (int i = 1; i < n; i++) {
        struct mv t = m[i]; int v = sc[i], j = i;
        while (j && sc[j-1] < v) { m[j] = m[j-1]; sc[j] = sc[j-1]; j--; }
        m[j] = t; sc[j] = v;
    }
}
static int search(const struct pos *p, int depth, int alpha, int beta, int ply) {
    int quiet = depth <= 0, check = !quiet && in_check(p, p->side);
    if (quiet) {
        int e = eval(p);
        if (e >= beta || ply > 12) return e;
        if (e > alpha) alpha = e;
    } else if (p->half >= 100) return 0;
    struct mv m[256]; int n = pseudo(p, m), any = 0;
    order(p, m, n);
    for (int i = 0; i < n; i++) {
        if (quiet && !p->b[m[i].to] && !m[i].promo) continue;
        struct pos q = *p; make(&q, m[i]);
        if (in_check(&q, p->side)) continue;
        any = 1;
        int v = -search(&q, depth - 1, -beta, -alpha, ply + 1);
        if (v >= beta) return v;
        if (v > alpha) alpha = v;
    }
    if (!quiet && !any) return check ? -30000 + ply : 0;
    return alpha;
}
static struct mv best_move(const struct pos *p, int depth, u32 r) {
    struct mv m[256]; int n = legal(p, m), alpha = -32000, b = 0;
    order(p, m, n);
    for (int i = 0; i < n; i++) {
        struct pos q = *p; make(&q, m[i]);
        int noise = (r >> (i % 24)) & 7;           /* so games differ */
        int v = -search(&q, depth - 1, -32000, -alpha + 8, 1) + noise;
        if (v > alpha) { alpha = v; b = i; }
    }
    return m[b];
}
