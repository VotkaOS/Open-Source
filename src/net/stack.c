/* ---------- network stack: Ethernet, ARP, IPv4, ICMP, UDP, DHCP, DNS ---------- */
static u32 my_ip, my_mask, my_gw, my_dns;            /* host order: 10.0.2.15 = 0x0A00020F */
static u32 rnd_state = 12345;
static u32 nrnd(void) { rnd_state = rnd_state * 1664525u + 1013904223u + npit_read() + ms(); return rnd_state >> 8; }

static u16 get16(const u8 *p) { return p[0] << 8 | p[1]; }
static u32 get32(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void put16(u8 *p, u32 v) { p[0] = v >> 8; p[1] = v; }
static void put24(u8 *p, u32 v) { p[0] = v >> 16; p[1] = v >> 8; p[2] = v; }
static void put32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static u32 csum_add(u32 s, const u8 *p, int n) {
    while (n > 1) { s += p[0] << 8 | p[1]; p += 2; n -= 2; }
    if (n) s += p[0] << 8;
    return s;
}
static u16 csum_end(u32 s) { while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return ~s; }

/* ---- ARP cache ---- */
#define ARPN 8
static u32 arp_ip[ARPN]; static u8 arp_mac[ARPN][6]; static int arp_next;
static const u8 bcast[6] = { 255, 255, 255, 255, 255, 255 };

static void arp_learn(u32 ip, const u8 *m) {
    for (int i = 0; i < ARPN; i++) if (arp_ip[i] == ip) { memcpy(arp_mac[i], m, 6); return; }
    arp_ip[arp_next] = ip; memcpy(arp_mac[arp_next], m, 6); arp_next = (arp_next + 1) % ARPN;
}
static const u8 *arp_find(u32 ip) {
    for (int i = 0; i < ARPN; i++) if (arp_ip[i] == ip) return arp_mac[i];
    return 0;
}
static void arp_packet(int op, const u8 *dmac, u32 dip) {
    u8 *f = nm->rpf;
    memcpy(f, op == 1 ? bcast : dmac, 6); memcpy(f + 6, mac, 6); put16(f + 12, 0x0806);
    put16(f + 14, 1); put16(f + 16, 0x0800); f[18] = 6; f[19] = 4; put16(f + 20, op);
    memcpy(f + 22, mac, 6); put32(f + 28, my_ip);
    if (op == 1) memset(f + 32, 0, 6); else memcpy(f + 32, dmac, 6);
    put32(f + 38, dip);
    nic_send(f, 42);
}

/* ---- sending IPv4 ---- */
static void net_poll(void);
static const u8 *next_hop_mac(u32 dst, int block) {
    if (dst == 0xFFFFFFFFu || (my_mask && dst == (my_ip | ~my_mask))) return bcast;
    u32 hop = (my_mask && ((dst ^ my_ip) & my_mask) == 0) ? dst : my_gw;
    if (!hop) return 0;
    const u8 *m = arp_find(hop);
    for (int tries = 0; !m && block && tries < 4; tries++) {
        arp_packet(1, 0, hop);
        u32 t = ms();
        while (!(m = arp_find(hop)) && ms() - t < 500) net_poll();
    }
    return m;
}
/* the payload is already at frame+34; returns 1 if sent */
static int ip_out(u8 *f, u32 dst, int proto, int len, int block) {
    const u8 *m = next_hop_mac(dst, block);
    if (!m) return 0;
    static u16 ipid;
    memcpy(f, m, 6); memcpy(f + 6, mac, 6); put16(f + 12, 0x0800);
    u8 *h = f + 14;
    h[0] = 0x45; h[1] = 0; put16(h + 2, 20 + len); put16(h + 4, ++ipid); put16(h + 6, 0x4000);
    h[8] = 64; h[9] = proto; put16(h + 10, 0); put32(h + 12, my_ip); put32(h + 16, dst);
    put16(h + 10, csum_end(csum_add(0, h, 20)));
    nic_send(f, 34 + len);
    return 1;
}

/* ---- UDP: one waiting slot ---- */
static u16 udp_want;            /* local port we wait for, 0 = none */
static int udp_len;             /* length of the packet in udp_buf, 0 = nothing yet */
static u8 udp_buf[600];

static void udp_send(u32 dst, int sport, int dport, const u8 *d, int len) {
    u8 *f = nm->txf, *u = f + 34;
    put16(u, sport); put16(u + 2, dport); put16(u + 4, 8 + len); put16(u + 6, 0);
    memcpy(u + 8, d, len);
    u8 ph[12]; put32(ph, my_ip); put32(ph + 4, dst); ph[8] = 0; ph[9] = 17; put16(ph + 10, 8 + len);
    u16 c = csum_end(csum_add(csum_add(0, ph, 12), u, 8 + len));
    put16(u + 6, c ? c : 0xFFFF);
    ip_out(f, dst, 17, 8 + len, 1);
}

/* ---- ICMP ---- */
static int ping_seq = -1;       /* sequence number we are waiting for, -1 = none */
static int ping_ok;

static void icmp_in(u32 src, const u8 *p, int len) {
    if (len < 8) return;
    if (p[0] == 8) {            /* echo request: answer */
        u8 *f = nm->rpf, *r = f + 34;
        memcpy(r, p, len); r[0] = 0; put16(r + 2, 0);
        put16(r + 2, csum_end(csum_add(0, r, len)));
        ip_out(f, src, 1, len, 0);
    } else if (p[0] == 0 && get16(p + 4) == 0x5656 && get16(p + 6) == (u32)ping_seq) ping_ok = 1;
}

/* ---- TCP hook (net/tcp.c) ---- */
static void tcp_in(u32 src, const u8 *seg, int len);

/* ---- receive path ---- */
static void ip_in(const u8 *f, int len) {
    const u8 *h = f + 14;
    if (len < 34 || (h[0] >> 4) != 4) return;
    int ihl = (h[0] & 15) * 4, tot = get16(h + 2);
    if (ihl < 20 || tot < ihl || tot > len - 14) return;
    if (get16(h + 6) & 0x3FFF) return;                             /* fragments are not supported */
    u32 src = get32(h + 12), dst = get32(h + 16);
    if (my_ip && dst != my_ip && dst != 0xFFFFFFFFu && dst != (my_ip | ~my_mask)) return;
    if (my_mask && ((src ^ my_ip) & my_mask) == 0) arp_learn(src, f + 6);
    const u8 *p = h + ihl; int pl = tot - ihl;
    if (h[9] == 1) icmp_in(src, p, pl);
    else if (h[9] == 17 && pl >= 8 && udp_want && get16(p + 2) == udp_want && !udp_len) {
        int n = get16(p + 4) - 8; if (n > pl - 8) n = pl - 8; if (n > (int)sizeof udp_buf) n = sizeof udp_buf;
        if (n > 0) { memcpy(udp_buf, p + 8, n); udp_len = n; }
    }
    else if (h[9] == 6 && pl >= 20) tcp_in(src, p, pl);
}

static void net_poll(void) {
    for (int k = 0; k < 8; k++) {
        int len = nic_recv();
        if (!len) return;
        const u8 *f = nm->rxf;
        if (len < 14) continue;
        int et = get16(f + 12);
        if (et == 0x0806 && len >= 42 && get16(f + 14) == 1) {
            u32 sip = get32(f + 28), tip = get32(f + 38);
            if (get16(f + 20) == 2 && tip == my_ip) arp_learn(sip, f + 22);
            else if (get16(f + 20) == 1 && my_ip && tip == my_ip) { arp_learn(sip, f + 22); arp_packet(2, f + 22, sip); }
        } else if (et == 0x0800) ip_in(f, len);
    }
}

/* ---- DHCP ---- */
static int dhcp_msg(int type, u32 xid, u32 want, u32 server) {
    u8 m[300]; memset(m, 0, sizeof m);
    m[0] = 1; m[1] = 1; m[2] = 6; put32(m + 4, xid); put16(m + 10, 0x8000);
    memcpy(m + 28, mac, 6); put32(m + 236, 0x63825363u);
    int o = 240;
    m[o++] = 53; m[o++] = 1; m[o++] = type;
    if (type == 3) { m[o++] = 50; m[o++] = 4; put32(m + o, want); o += 4; m[o++] = 54; m[o++] = 4; put32(m + o, server); o += 4; }
    m[o++] = 55; m[o++] = 3; m[o++] = 1; m[o++] = 3; m[o++] = 6;
    m[o++] = 255;
    udp_send(0xFFFFFFFFu, 68, 67, m, 300);
    return 1;
}
/* waits for a reply of `type` (2 offer, 5 ack); fills the lease on success */
static int dhcp_wait(u32 xid, int type, u32 *yi, u32 *server, u32 *mask, u32 *gw, u32 *dns) {
    u32 t = ms();
    while (ms() - t < 2500) {
        net_poll();
        if (!udp_len) continue;
        const u8 *m = udp_buf; int n = udp_len; udp_len = 0;
        if (n < 241 || m[0] != 2 || get32(m + 4) != xid || get32(m + 236) != 0x63825363u) continue;
        int mt = 0; u32 sv = 0, mk = 0, gt = 0, dn = 0;
        for (int o = 240; o < n && m[o] != 255;) {
            if (m[o] == 0) { o++; continue; }
            int c = m[o], l = o + 1 < n ? m[o + 1] : 0;
            if (o + 2 + l > n) break;
            if (c == 53 && l >= 1) mt = m[o + 2];
            else if (c == 54 && l >= 4) sv = get32(m + o + 2);
            else if (c == 1 && l >= 4) mk = get32(m + o + 2);
            else if (c == 3 && l >= 4) gt = get32(m + o + 2);
            else if (c == 6 && l >= 4) dn = get32(m + o + 2);
            o += 2 + l;
        }
        if (mt == 6) return -1;
        if (mt != type) continue;
        *yi = get32(m + 16); *server = sv; *mask = mk; *gw = gt; *dns = dn;
        return 1;
    }
    return 0;
}
static int dhcp_run(void) {
    my_ip = 0; my_mask = 0; my_gw = 0;
    udp_want = 68;
    for (int tries = 0; tries < 4; tries++) {
        u32 xid = nrnd(), yi, sv, mk, gw, dn;
        udp_len = 0;
        dhcp_msg(1, xid, 0, 0);
        if (dhcp_wait(xid, 2, &yi, &sv, &mk, &gw, &dn) != 1) continue;
        dhcp_msg(3, xid, yi, sv);
        u32 y2, s2, m2, g2, d2;
        if (dhcp_wait(xid, 5, &y2, &s2, &m2, &g2, &d2) != 1) continue;
        my_ip = y2 ? y2 : yi; my_mask = m2 ? m2 : 0xFFFFFF00u; my_gw = g2 ? g2 : gw; my_dns = d2 ? d2 : (dn ? dn : gw);
        udp_want = 0;
        return 1;
    }
    udp_want = 0;
    return 0;
}

/* ---- DNS ---- */
static int parse_ip(const char *s, u32 *out) {
    u32 v = 0; int parts = 0;
    for (;;) {
        if (*s < '0' || *s > '9') return 0;
        int n = 0, d = 0;
        while (*s >= '0' && *s <= '9') { n = n * 10 + *s++ - '0'; if (++d > 3 || n > 255) return 0; }
        v = v << 8 | n; parts++;
        if (!*s) break;
        if (*s++ != '.') return 0;
    }
    if (parts != 4) return 0;
    *out = v; return 1;
}
static int dns_skip(const u8 *m, int n, int o) {                    /* returns the offset after a name, -1 on error */
    while (o < n) {
        int c = m[o];
        if (!c) return o + 1;
        if ((c & 0xC0) == 0xC0) return o + 2 <= n ? o + 2 : -1;
        o += c + 1;
    }
    return -1;
}
static const char *dns_resolve(const char *host, u32 *ip) {
    if (parse_ip(host, ip)) return 0;
    if (!my_dns) return "no DNS server";
    int hl = slen(host);
    if (hl < 1 || hl > 200) return "bad host name";
    u8 q[300]; int o = 12;
    for (const char *p = host; *p;) {
        const char *e = p; while (*e && *e != '.') e++;
        int l = e - p;
        if (l < 1 || l > 63) return "bad host name";
        q[o++] = l; memcpy(q + o, p, l); o += l;
        p = *e ? e + 1 : e;
    }
    q[o++] = 0; put16(q + o, 1); put16(q + o + 2, 1); o += 4;
    u16 id = nrnd(), port = 49152 + nrnd() % 10000;
    memset(q, 0, 12); put16(q, id); put16(q + 2, 0x0100); put16(q + 4, 1);
    udp_want = port;
    for (int tries = 0; tries < 3; tries++) {
        udp_len = 0;
        udp_send(my_dns, port, 53, q, o);
        u32 t = ms();
        while (ms() - t < 2000) {
            net_poll();
            if (!udp_len) continue;
            const u8 *m = udp_buf; int n = udp_len; udp_len = 0;
            if (n < 12 || get16(m) != id || !(m[2] & 0x80)) continue;
            int rc = m[3] & 15;
            if (rc == 3) { udp_want = 0; return "no such host"; }
            if (rc) { udp_want = 0; return "DNS server error"; }
            int p = 12;
            for (int i = get16(m + 4); i > 0; i--) { p = dns_skip(m, n, p); if (p < 0) break; p += 4; }
            for (int i = get16(m + 6); p > 0 && p + 10 <= n && i > 0; i--) {
                p = dns_skip(m, n, p);
                if (p < 0 || p + 10 > n) break;
                int type = get16(m + p), rl = get16(m + p + 8);
                if (type == 1 && rl == 4 && p + 14 <= n) { *ip = get32(m + p + 10); udp_want = 0; return 0; }
                p += 10 + rl;
            }
            udp_want = 0; return "no address for this host";
        }
    }
    udp_want = 0;
    return "DNS server does not answer";
}

/* ---- ping ---- */
static int ping_once(u32 dst, int seq, u32 *rtt) {
    u8 d[40]; memset(d, 0, sizeof d);
    d[0] = 8; put16(d + 4, 0x5656); put16(d + 6, seq);
    for (int i = 8; i < 40; i++) d[i] = 'a' + i % 23;
    put16(d + 2, csum_end(csum_add(0, d, 40)));
    memcpy(nm->txf + 34, d, 40);
    ping_seq = seq; ping_ok = 0;
    u32 t = ms();
    if (!ip_out(nm->txf, dst, 1, 40, 1)) { ping_seq = -1; return 0; }
    while (!ping_ok && ms() - t < 2000) net_poll();
    *rtt = ms() - t; ping_seq = -1;
    return ping_ok;
}

/* ---- bring the network up (once; later calls only check) ---- */
static int net_tried, net_up;
static int net_start(int verbose) {
    if (net_up) return 1;
    if (!net_tried || !nic_type) {
        net_tried = 1;
        if (verbose) print("Looking for a network card...\n");
        if (!nic_start()) { if (verbose) { print("No supported network card found (Intel e1000, Realtek RTL8139).\n"); } return 0; }
        if (verbose) { print("Found "); print(nic_name); print(", MAC "); for (int i = 0; i < 6; i++) { char h[3] = { "0123456789abcdef"[mac[i] >> 4], "0123456789abcdef"[mac[i] & 15], 0 }; print(h); if (i < 5) putc_(':'); } putc_('\n'); }
    }
    if (verbose) print("Asking for an address (DHCP)...\n");
    if (!dhcp_run()) { if (verbose) print("No answer from a DHCP server. Is the cable / virtual network connected?\n"); return 0; }
    net_up = 1;
    return 1;
}
