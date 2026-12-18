/* ---------- serial port COM1 (16550): the link to the host bridge used by 'vk' ---------- */
#define COM1 0x3F8
static int com_ok, com_tried;

static void com_init(void) {
    com_tried = 1;
    outb(COM1 + 1, 0);                    /* no interrupts, we poll */
    outb(COM1 + 3, 0x80);                 /* baud divisor 1 = 115200 */
    outb(COM1 + 0, 1); outb(COM1 + 1, 0);
    outb(COM1 + 3, 3);                    /* 8N1 */
    outb(COM1 + 2, 0xC7);                 /* enable and clear FIFOs */
    outb(COM1 + 4, 0x0B);
    outb(COM1 + 7, 0xA5);                 /* scratch register: is there really a UART? */
    com_ok = inb(COM1 + 7) == 0xA5;
}
static void com_flush(void) { for (int i = 0; i < 4096 && (inb(COM1 + 5) & 1); i++) inb(COM1); }
static void com_putc(u8 c) {
    for (int i = 0; i < 1000000 && !(inb(COM1 + 5) & 0x20); i++) ;
    outb(COM1, c);
}
static void com_puts(const char *s) { while (*s) com_putc(*s++); }
/* one byte, or -1 if nothing came for `secs` seconds */
static int com_getc(int secs) {
    int start = daysec(), spins = 0;
    for (;;) {
        if (inb(COM1 + 5) & 1) return inb(COM1);
        if (++spins >= 50000) {
            spins = 0;
            if ((daysec() - start + 86400) % 86400 >= secs) return -1;
        }
    }
}
static int com_line(char *out, int max, int secs) {
    int n = 0;
    for (;;) {
        int c = com_getc(secs);
        if (c < 0) return 0;
        if (c == '\n') { out[n] = 0; return 1; }
        if (c != '\r' && n < max - 1) out[n++] = c;
    }
}
