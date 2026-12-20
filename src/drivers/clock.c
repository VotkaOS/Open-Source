/* ---------- clock (CMOS) ---------- */
static u8 cmos(u8 r) { outb(0x70, r); return inb(0x71); }
static int bcd(u8 v) { return (v & 15) + (v >> 4) * 10; }
struct tm { int s, m, h, day, mon, year; };
static void rawnow(struct tm *t) {
    while (cmos(0x0A) & 0x80) ;
    t->s = bcd(cmos(0)); t->m = bcd(cmos(2)); t->h = bcd(cmos(4) & 0x7F);
    t->day = bcd(cmos(7)); t->mon = bcd(cmos(8)); t->year = 2000 + bcd(cmos(9));
}
static int tzmin;                       /* offset added to the hardware clock, in minutes */
static int mdays(int y, int m) {
    static const int d[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return d[(m + 11) % 12] + (m == 2 && y % 4 == 0);
}
static void now(struct tm *t) {
    rawnow(t);
    int m = t->h * 60 + t->m + tzmin;
    if (m < 0) {
        m += 1440;
        if (--t->day < 1) { if (--t->mon < 1) { t->mon = 12; t->year--; } t->day = mdays(t->year, t->mon); }
    } else if (m >= 1440) {
        m -= 1440;
        if (++t->day > mdays(t->year, t->mon)) { t->day = 1; if (++t->mon > 12) { t->mon = 1; t->year++; } }
    }
    t->h = m / 60; t->m = m % 60;
}
static int daysec(void) { struct tm t; rawnow(&t); return t.h * 3600 + t.m * 60 + t.s; }
static int boot_sec;
