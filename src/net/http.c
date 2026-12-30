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

/* one request; plugins fill in the same structure (keep in sync with SDK-Libs/include/vkl.h) */
#define VKH_PARTIAL  1                      /* a too big or cut answer is not an error: keep what fits, set truncated */
#define VKH_NOFOLLOW 2                      /* do not follow redirects, just report the 3xx status */
struct vk_http {
    const char *url, *method;               /* method 0 = GET */
    const char *headers;                    /* extra lines, each ending with \r\n, or 0 */
    const char *body; int body_len;
    char *out; int max;                     /* the answer goes here */
    char *head; int head_max;               /* its header lines, or 0 */
    int flags;
    int (*progress)(int bytes);             /* called while loading, anything but 0 cancels; or 0 */
    int len, status, truncated;             /* results */
};

/* resolves a Location: header against the address it came from */
static int http_join(char *cur, int max, const char *v) {
    if (ci_starts(v, "http://") || ci_starts(v, "https://")) { scopy(cur, v, max); return 1; }
    int k = 0; while (cur[k] && cur[k] != ':') k++;
    if (v[0] == '/' && v[1] == '/') { cur[k + 1] = 0; scat(cur, v, max); return 1; }
    int h = k + 3; while (cur[h] && cur[h] != '/' && cur[h] != '?') h++;
    if (v[0] == '/') { cur[h] = 0; scat(cur, v, max); return 1; }
    int q = h; for (int i = h; cur[i] && cur[i] != '?'; i++) if (cur[i] == '/') q = i;
    cur[q] = 0; scat(cur, "/", max); scat(cur, v, max);
    return 1;
}
static const char *http_once(struct vk_http *r, const char *cur, const char *method, char *loc, int locmax) {
    int tls = ci_starts(cur, "https://");
    if (!tls && !ci_starts(cur, "http://")) return "only http:// and https:// links work";
    char host[100]; int port = tls ? 443 : 80, i = tls ? 8 : 7, h = 0;
    while (cur[i] && cur[i] != '/' && cur[i] != ':' && cur[i] != '?' && cur[i] != '#' && h < 99) host[h++] = cur[i++];
    host[h] = 0;
    if (cur[i] == ':') { port = 0; i++; while (cur[i] >= '0' && cur[i] <= '9' && port < 65536) port = port * 10 + cur[i++] - '0'; }
    if (cur[i] && cur[i] != '/' && cur[i] != '?' && cur[i] != '#') return "bad link";
    if (!host[0] || port < 1 || port > 65535) return "bad link";
    int body = r->body && !seq(method, "GET") && !seq(method, "HEAD") ? r->body_len : 0;

    char *req = nm->req; int max = sizeof nm->req; char pn[12];
    scopy(req, method, max); scat(req, " ", max);
    if (cur[i] != '/') scat(req, "/", max);
    int n0 = slen(req);
    for (; cur[i] && cur[i] != '#' && n0 < max - 1; i++) { if ((u8)cur[i] <= ' ') return "bad link"; req[n0++] = cur[i]; }
    req[n0] = 0;
    scat(req, " HTTP/1.1\r\nHost: ", max); scat(req, host, max);
    if (port != (tls ? 443 : 80)) { port_str(pn, port); scat(req, ":", max); scat(req, pn, max); }
    scat(req, "\r\nConnection: close\r\n", max);
    int ua = 0; for (const char *p = r->headers; p && *p; p++) if ((p == r->headers || p[-1] == '\n') && ci_starts(p, "user-agent:")) ua = 1;
    if (!ua) scat(req, "User-Agent: VotkaOS\r\nAccept: */*\r\n", max);
    if (r->headers) scat(req, r->headers, max);
    if (body || seq(method, "POST")) { scat(req, "Content-Length: ", max); if (body) port_str(pn, body); else scopy(pn, "0", 12); scat(req, pn, max); scat(req, "\r\n", max); }
    scat(req, "\r\n", max);
    int rl = slen(req);
    if (rl >= max - 1) return "the request is too long";

    if (!net_up && !net_start(!r->progress && !capture)) return "no network";
    u32 ip; const char *e = dns_resolve(host, &ip);
    if (e) { scopy(http_msg, host, sizeof http_msg); scat(http_msg, ": ", sizeof http_msg); scat(http_msg, e, sizeof http_msg); return http_msg; }
    e = tcp_open(ip, port, nm->tcpbuf, sizeof nm->tcpbuf);
    if (e) return e;
    if (tls && (e = tls_handshake(host))) { tcp_close(); return e; }
    e = tls ? tls_write((const u8 *)req, rl) : tcp_send((const u8 *)req, rl);
    if (!e && body) e = tls ? tls_write((const u8 *)r->body, body) : tcp_send((const u8 *)r->body, body);
    if (e) { tcp_close(); return e; }

    /* wait for the whole answer: the server closes the connection (or says close_notify) when it is done */
    const u8 *b = tls ? tl.plain : nm->tcpbuf;
    int last_len = -1, dots = 0, got = 0, stop = 0; u32 last = ms(), began = last; const char *terr2 = 0;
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
                if (seq(method, "HEAD")) break;
                if (hdr_get((const char *)b, he, "content-length:", v, sizeof v) && got >= he + atoi_(v)) break;
                if ((r->flags & VKH_PARTIAL) && got - he > r->max + 4096) break;
            }
            if (r->progress && r->progress(got)) { stop = 1; break; }
        }
        if (ended && (!tls || tl.pos == pos0)) break;
        watchkeys(); if (stopkey) { stop = 1; break; }
        if ((r->flags & VKH_PARTIAL) && (tls ? tl.over || t.over : t.over)) break;
        if (ms() - last > 15000 || ms() - began > 120000) break;
    }
    int over = tls ? tl.over || t.over : t.over, fin = tls ? tl.closed || t.fin : t.fin, rst = t.rst; const char *terr = t.err;
    if (tls) tls_close();
    tcp_close();
    if (stop) return "stopped";
    if (terr2) return terr2;
    int he = find_hdr_end(b, got), part = r->flags & VKH_PARTIAL;
    if (he < 0) { if (over) return "the answer is too big"; return rst && terr ? terr : "no answer from the server"; }
    if (got > 12 && b[0] == 'H') r->status = atoi_((const char *)b + 9);
    if (r->head && r->head_max > 0) { int n = he < r->head_max ? he : r->head_max - 1; memcpy(r->head, b, n); r->head[n] = 0; }
    if (r->status >= 300 && r->status < 400 && r->status != 304) hdr_get((const char *)b, he, "location:", loc, locmax);
    if (over && !part) return "the answer is too big";
    if (seq(method, "HEAD")) return 0;
    int n = 0, cut = over;
    char te[24] = "", cl[24];
    hdr_get((const char *)b, he, "transfer-encoding:", te, sizeof te);
    int has_cl = hdr_get((const char *)b, he, "content-length:", cl, sizeof cl);
    if (ci_starts(te, "chunked")) {
        int p = he;
        for (;;) {
            int used, sz = hex_num(b + p, got - p, &used);
            if (used < 0 || sz < 0) { cut = 1; break; }
            p += used;
            if (sz == 0) break;
            if (sz > got - p) { cut = 1; sz = got - p; }
            if (sz > r->max - n) { if (!part) return "file too big"; cut = 1; sz = r->max - n; }
            memcpy(r->out + n, b + p, sz); n += sz; p += sz + 2;
            if (cut) break;
        }
    } else {
        n = got - he;
        if (has_cl && n < atoi_(cl)) cut = 1;
        if (has_cl && n > atoi_(cl)) n = atoi_(cl);
        if (n > r->max) { if (!part) return "file too big"; n = r->max; cut = 1; }
        memcpy(r->out, b + he, n);
        if (!fin && !has_cl) cut = 1;
    }
    if (cut && !part) return "incomplete download (the connection was cut)";
    r->len = n; r->truncated = cut;
    return 0;
}
static const char *http_do(struct vk_http *r) {
    char cur[1100], loc[1100]; const char *method = r->method ? r->method : "GET";
    if (slen(r->url) > 1090) return "link too long";
    scopy(cur, r->url, sizeof cur);
    net_enter();
    for (int hop = 0; hop < 8; hop++) {
        loc[0] = 0; r->len = r->status = r->truncated = 0;
        const char *e = http_once(r, cur, method, loc, sizeof loc);
        if (e) return e;
        if (!loc[0] || (r->flags & VKH_NOFOLLOW)) return 0;
        if (r->status != 307 && r->status != 308 && !seq(method, "HEAD")) method = "GET";
        http_join(cur, sizeof cur, loc);
    }
    return "too many redirects";
}
/* downloads `url` (http:// or https://) into out (at most max bytes); follows redirects */
static const char *http_get(const char *url, u8 *out, int max, int *outlen) {
    struct vk_http r; memset(&r, 0, sizeof r);
    r.url = url; r.out = (char *)out; r.max = max;
    const char *e = http_do(&r);
    if (e) return e;
    http_status = r.status;
    if (r.status != 200) {
        char m[24] = "HTTP error "; int n = slen(m); int s = http_status; m[n++] = '0' + s / 100 % 10; m[n++] = '0' + s / 10 % 10; m[n++] = '0' + s % 10; m[n] = 0;
        scopy(http_msg, m, sizeof http_msg);
        if (http_status == 404) scat(http_msg, " (not found, wrong link?)", sizeof http_msg);
        return http_msg;
    }
    *outlen = r.len;
    return 0;
}
