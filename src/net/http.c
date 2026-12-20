/* ---------- HTTP client: http:// and https:// (TLS in tls.c) ---------- */
static int http_dots;                       /* print a dot for every 2 KB received (used by vk) */
static int http_status;

static int ci_starts(const char *s, const char *pre) { while (*pre) { if (lower(*s) != *pre) return 0; s++; pre++; } return 1; }
/* value of the header `name` (lower case, with the colon) in the header block, or 0 */
static int hdr_get(const char *h, int hl, const char *name, char *out, int max) {
    const char *end = h + hl;
    while (h < end) {
        const char *eol = h; while (eol < end && *eol != '\n') eol++;
        if (ci_starts(h, name)) {
            const char *v = h + slen(name); while (v < eol && (*v == ' ' || *v == '\t')) v++;
            const char *e = eol; while (e > v && (e[-1] == '\r' || e[-1] == ' ')) e--;
            int n = e - v; if (n > max - 1) n = max - 1;
            memcpy(out, v, n); out[n] = 0; return 1;
        }
        h = eol + 1;
    }
    return 0;
}
static int find_hdr_end(const u8 *b, int n) {              /* offset after the empty line, or -1 */
    for (int i = 0; i + 3 < n; i++) if (b[i] == '\r' && b[i + 1] == '\n' && b[i + 2] == '\r' && b[i + 3] == '\n') return i + 4;
    return -1;
}
static int hxv(int c) { c = lower(c); return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
static int hex_num(const u8 *s, int n, int *used) {         /* chunk size line */
    int v = 0, i = 0;
    while (i < n && hxv(s[i]) >= 0) { v = v * 16 + hxv(s[i]); i++; }
    while (i < n && s[i] != '\n') i++;
    *used = i < n ? i + 1 : -1;
    return v;
}

static char http_msg[100];

static void port_str(char *o, int v) { int k = 0, d = 1; while (v / d >= 10) d *= 10; while (d) { o[k++] = '0' + v / d % 10; d /= 10; } o[k] = 0; }

/* downloads `url` (http:// or https://) into out (at most max bytes of body); follows redirects */
static const char *http_get(const char *url, u8 *out, int max, int *outlen) {
    char cur[260]; scopy(cur, url, sizeof cur);
    net_enter();
    for (int hop = 0; hop < 6; hop++) {
        int tls = ci_starts(cur, "https://");
        if (!tls && !ci_starts(cur, "http://")) return "only http:// and https:// links work";
        char host[100], path[170]; int port = tls ? 443 : 80, i = tls ? 8 : 7, h = 0;
        while (cur[i] && cur[i] != '/' && cur[i] != ':' && h < 99) host[h++] = cur[i++];
        host[h] = 0;
        if (cur[i] == ':') { port = 0; i++; while (cur[i] >= '0' && cur[i] <= '9') port = port * 10 + cur[i++] - '0'; }
        if (cur[i] && cur[i] != '/') return "bad link";
        scopy(path, cur[i] ? cur + i : "/", sizeof path);
        if (!host[0] || port < 1 || port > 65535) return "bad link";

        if (!net_up && !net_start(1)) return "no network";
        u32 ip; const char *e = dns_resolve(host, &ip);
        if (e) { scopy(http_msg, host, sizeof http_msg); scat(http_msg, ": ", sizeof http_msg); scat(http_msg, e, sizeof http_msg); return http_msg; }
        e = tcp_open(ip, port, nm->tcpbuf, sizeof nm->tcpbuf);
        if (e) return e;
        if (tls && (e = tls_handshake(host))) { tcp_close(); return e; }
        char req[420]; scopy(req, "GET ", sizeof req); scat(req, path, sizeof req); scat(req, " HTTP/1.1\r\nHost: ", sizeof req);
        scat(req, host, sizeof req);
        if (port != (tls ? 443 : 80)) { char pn[8]; port_str(pn, port); scat(req, ":", sizeof req); scat(req, pn, sizeof req); }
        scat(req, "\r\nUser-Agent: VotkaOS\r\nAccept: */*\r\nConnection: close\r\n\r\n", sizeof req);
        e = tls ? tls_write((const u8 *)req, slen(req)) : tcp_send((const u8 *)req, slen(req));
        if (e) { tcp_close(); return e; }

        /* wait for the whole answer: the server closes the connection (or says close_notify) when it is done */
        const u8 *b = tls ? tl.plain : nm->tcpbuf;
        int last_len = -1, dots = 0, got = 0; u32 last = ms(), began = last; const char *terr2 = 0;
        for (;;) {
            net_poll();
            int ended = t.fin || t.state != TS_OPEN;
            int pos0 = tl.pos;
            if (tls) { terr2 = tls_pump(); got = tl.plen; if (terr2 || tl.closed) break; }
            else got = t.rlen;
            if (got != last_len) {
                last_len = got; last = ms();
                if (http_dots) while (dots < got / 2048) { putc_('.'); dots++; }
                int he = find_hdr_end(b, got);
                if (he > 0) {
                    char v[24];
                    if (hdr_get((const char *)b, he, "content-length:", v, sizeof v) && got >= he + atoi_(v)) break;
                }
            }
            if (ended && (!tls || tl.pos == pos0)) break;
            if (ms() - last > 15000 || ms() - began > 120000) break;
        }
        int over = tls ? tl.over : t.over, fin = tls ? tl.closed || t.fin : t.fin, rst = t.rst; const char *terr = t.err;
        if (tls) tls_close();
        tcp_close();
        if (terr2) return terr2;
        int he = find_hdr_end(b, got);
        if (he < 0) { if (over) return "the answer is too big"; return rst && terr ? terr : "no answer from the server"; }
        http_status = 0;
        if (got > 12 && b[0] == 'H') http_status = atoi_((const char *)b + 9);
        char v[260];
        if (http_status >= 300 && http_status < 400 && http_status != 304 && hdr_get((const char *)b, he, "location:", v, sizeof v)) {
            if (ci_starts(v, "http://") || ci_starts(v, "https://")) scopy(cur, v, sizeof cur);
            else if (v[0] == '/') {
                scopy(cur, tls ? "https://" : "http://", sizeof cur); scat(cur, host, sizeof cur);
                if (port != (tls ? 443 : 80)) { char pn[8]; port_str(pn, port); scat(cur, ":", sizeof cur); scat(cur, pn, sizeof cur); }
                scat(cur, v, sizeof cur);
            }
            else return "redirected to a link VotkaOS cannot follow";
            continue;
        }
        if (http_status != 200) {
            char m[24] = "HTTP error "; int n = slen(m); int s = http_status; m[n++] = '0' + s / 100 % 10; m[n++] = '0' + s / 10 % 10; m[n++] = '0' + s % 10; m[n] = 0;
            scopy(http_msg, m, sizeof http_msg);
            if (http_status == 404) scat(http_msg, " (not found, wrong link?)", sizeof http_msg);
            return http_msg;
        }
        if (over) return "the answer is too big";
        int n = 0;
        char te[24] = "", cl[24];
        hdr_get((const char *)b, he, "transfer-encoding:", te, sizeof te);
        int has_cl = hdr_get((const char *)b, he, "content-length:", cl, sizeof cl);
        if (ci_starts(te, "chunked")) {
            int p = he;
            for (;;) {
                int used, sz = hex_num(b + p, got - p, &used);
                if (used < 0) return "incomplete download (the connection was cut)";
                p += used;
                if (sz == 0) break;
                if (p + sz > got) return "incomplete download (the connection was cut)";
                if (n + sz > max) return "file too big";
                memcpy(out + n, b + p, sz); n += sz; p += sz + 2;
            }
        } else {
            n = got - he;
            if (has_cl && n < atoi_(cl)) return "incomplete download (the connection was cut)";
            if (has_cl && n > atoi_(cl)) n = atoi_(cl);
            if (n > max) return "file too big";
            memcpy(out, b + he, n);
            if (!fin && !has_cl) return "incomplete download (the connection was cut)";
        }
        *outlen = n;
        return 0;
    }
    return "too many redirects";
}
