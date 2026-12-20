/* ---------- TCP: one client connection at a time ---------- */
#define T_FIN 1
#define T_SYN 2
#define T_RST 4
#define T_PSH 8
#define T_ACK 16
enum { TS_CLOSED, TS_SYN, TS_OPEN };

static struct {
    int state;
    u32 rip; u16 lport, rport;
    u32 iss, snd_nxt, snd_una, rcv_nxt;
    u8 *rbuf; int rmax, rlen;
    int fin, rst, over;
    const char *err;
} t;

static void tcp_seg(u8 *f, u32 dip, u16 sport, u16 dport, u32 seq, u32 ack, int flags, const u8 *d, int dl, int mss) {
    u8 *s = f + 34;
    int hl = mss ? 24 : 20;
    put16(s, sport); put16(s + 2, dport); put32(s + 4, seq); put32(s + 8, ack);
    s[12] = (hl / 4) << 4; s[13] = flags; put16(s + 14, 8192); put16(s + 16, 0); put16(s + 18, 0);
    if (mss) { s[20] = 2; s[21] = 4; put16(s + 22, 1460); }
    if (dl) memcpy(s + hl, d, dl);
    u8 ph[12]; put32(ph, my_ip); put32(ph + 4, dip); ph[8] = 0; ph[9] = 6; put16(ph + 10, hl + dl);
    put16(s + 16, csum_end(csum_add(csum_add(0, ph, 12), s, hl + dl)));
    ip_out(f, dip, 6, hl + dl, f == nm->txf);
}

static void tcp_in(u32 src, const u8 *s, int len) {
    int hl = (s[12] >> 4) * 4, fl = s[13];
    if (hl < 20 || hl > len) return;
    u16 sport = get16(s), dport = get16(s + 2);
    u32 seq = get32(s + 4), ack = get32(s + 8);
    const u8 *d = s + hl; int dl = len - hl;
    if (t.state == TS_CLOSED || src != t.rip || sport != t.rport || dport != t.lport) {
        if (!(fl & T_RST))                                         /* nobody wants this: tell the sender to stop */
            tcp_seg(nm->rpf, src, dport, sport, (fl & T_ACK) ? ack : 0, seq + dl + ((fl & (T_SYN | T_FIN)) ? 1 : 0), T_RST | T_ACK, 0, 0, 0);
        return;
    }
    if (fl & T_RST) { if (!t.err) t.err = t.state == TS_SYN ? "connection refused" : "connection reset by the server"; t.state = TS_CLOSED; t.rst = 1; return; }
    if (t.state == TS_SYN) {
        if ((fl & (T_SYN | T_ACK)) == (T_SYN | T_ACK) && ack == t.iss + 1) {
            t.rcv_nxt = seq + 1; t.snd_una = ack; t.state = TS_OPEN;
            tcp_seg(nm->rpf, t.rip, t.lport, t.rport, t.snd_nxt, t.rcv_nxt, T_ACK, 0, 0, 0);
        }
        return;
    }
    if (fl & T_ACK) { if ((int)(ack - t.snd_una) > 0 && (int)(ack - t.snd_nxt) <= 0) t.snd_una = ack; }
    int skip = (int)(t.rcv_nxt - seq);                              /* part of this segment we already have */
    if (skip > 0) { if (skip >= dl) { d += dl; dl = 0; } else { d += skip; dl -= skip; } seq = t.rcv_nxt; }
    if (seq != t.rcv_nxt) {                                        /* a gap: ask again for what we expect */
        if (dl || (fl & T_FIN)) tcp_seg(nm->rpf, t.rip, t.lport, t.rport, t.snd_nxt, t.rcv_nxt, T_ACK, 0, 0, 0);
        return;
    }
    int ackit = (fl & T_SYN) ? 1 : 0;
    if (dl > 0) {
        if (t.rlen + dl <= t.rmax) { memcpy(t.rbuf + t.rlen, d, dl); t.rlen += dl; } else t.over = 1;
        t.rcv_nxt += dl; ackit = 1;
    }
    if ((fl & T_FIN) && !t.fin) { t.fin = 1; t.rcv_nxt++; ackit = 1; }
    else if (fl & T_FIN) ackit = 1;
    if (ackit) tcp_seg(nm->rpf, t.rip, t.lport, t.rport, t.snd_nxt, t.rcv_nxt, T_ACK, 0, 0, 0);
}

/* connects; the answer will be copied into buf (up to max bytes) as it arrives */
static const char *tcp_open(u32 ip, u16 port, u8 *buf, int max) {
    memset(&t, 0, sizeof t);
    t.rip = ip; t.rport = port; t.lport = 49152 + nrnd() % 10000;
    t.iss = nrnd() << 8 ^ nrnd(); t.snd_nxt = t.snd_una = t.iss + 1;
    t.rbuf = buf; t.rmax = max;
    t.state = TS_SYN;
    for (int tries = 0; tries < 5; tries++) {
        tcp_seg(nm->txf, ip, t.lport, port, t.iss, 0, T_SYN, 0, 0, 1);
        u32 start = ms(), wait = 1000u << (tries > 2 ? 2 : tries);
        while (t.state == TS_SYN && ms() - start < wait) net_poll();
        if (t.state == TS_OPEN) return 0;
        if (t.state == TS_CLOSED) return t.err ? t.err : "connection refused";
    }
    t.state = TS_CLOSED;
    return "connection timed out";
}

static const char *tcp_send(const u8 *d, int len) {
    while (len > 0) {
        int n = len > 1400 ? 1400 : len;
        u32 seq = t.snd_nxt, end = seq + n;
        t.snd_nxt = end;                                           /* from now on the server may acknowledge it */
        int tries = 0;
        for (;;) {
            tcp_seg(nm->txf, t.rip, t.lport, t.rport, seq, t.rcv_nxt, T_ACK | T_PSH, d, n, 0);
            u32 start = ms();
            while (t.state == TS_OPEN && (int)(t.snd_una - end) < 0 && ms() - start < 1000) net_poll();
            if (t.state != TS_OPEN) return t.err ? t.err : "connection closed";
            if ((int)(t.snd_una - end) >= 0) break;
            if (++tries >= 6) return "the server does not answer";
        }
        d += n; len -= n;
    }
    return 0;
}

static void tcp_close(void) {
    if (t.state == TS_OPEN) {
        tcp_seg(nm->txf, t.rip, t.lport, t.rport, t.snd_nxt, t.rcv_nxt, T_FIN | T_ACK, 0, 0, 0);
        t.snd_nxt++;
        u32 start = ms();
        while (t.state == TS_OPEN && (int)(t.snd_una - t.snd_nxt) < 0 && ms() - start < 500) net_poll();
    }
    t.state = TS_CLOSED;
}
