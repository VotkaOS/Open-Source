/* ---------- small extras ---------- */
static u8 textcolor = 0x0A;
static const char *ep;
static int bad;
static int expr(void);
static int factor(void) {
    if (*ep == '-') { ep++; return -factor(); }
    if (*ep == '(') { ep++; int v = expr(); if (*ep == ')') ep++; else bad = 1; return v; }
    if (*ep < '0' || *ep > '9') { bad = 1; return 0; }
    int v = 0; while (*ep >= '0' && *ep <= '9') v = v * 10 + *ep++ - '0';
    return v;
}
static int term(void) {
    int v = factor();
    while (*ep == '*' || *ep == '/' || *ep == '%') {
        char o = *ep++; int r = factor();
        if (o == '*') v *= r;
        else if (!r || (r == -1 && v == (int)0x80000000)) bad = 1;
        else v = o == '/' ? v / r : v % r;
    }
    return v;
}
static int expr(void) {
    int v = term();
    while (*ep == '+' || *ep == '-') { char o = *ep++; int r = term(); v = o == '+' ? v + r : v - r; }
    return v;
}
