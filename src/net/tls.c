/* ---------- TLS 1.2 client: TLS_ECDHE_(RSA|ECDSA)_WITH_AES_128_GCM_SHA256 with X25519 ----------
 * Encrypts and checks the integrity of everything after the handshake.
 * NOTE: the server's certificate is NOT verified yet, so this protects against people who only listen,
 * not against someone who actively sits between VotkaOS and the server. */
#define tl (nm->tls)
static char tls_msg[48];

static void tls_random(u8 *out, int n) {
    static u32 counter;
    for (int off = 0; off < n; off += 32) {
        u8 in[32 + 4 * 6 + 6], h[32]; int o = 0;
        for (int i = 0; i < 8; i++) { in[o++] = ent_pool[i] >> 24; in[o++] = ent_pool[i] >> 16; in[o++] = ent_pool[i] >> 8; in[o++] = ent_pool[i]; }
        u32 v[5] = { npit_read(), ms(), ++counter, my_ip, (u32)daysec() };
        for (int i = 0; i < 5; i++) { in[o++] = v[i] >> 24; in[o++] = v[i] >> 16; in[o++] = v[i] >> 8; in[o++] = v[i]; }
        memcpy(in + o, mac, 6); o += 6;
        sha256(in, o, h);
        for (int i = 0; i < 32; i += 4) ent_add(h[i] << 24 | h[i + 1] << 16 | h[i + 2] << 8 | h[i + 3]);
        for (int i = 0; i < 32 && off + i < n; i++) out[off + i] = h[i];
    }
}

/* wait until `need` more bytes after tl.pos are in the TCP buffer */
static const char *tls_wait(int need) {
    u32 start = ms(); int last = t.rlen;
    while (t.rlen < tl.pos + need) {
        if (t.state == TS_CLOSED || t.fin) return "TLS: the server closed the connection";
        net_poll();
        if (t.rlen != last) { last = t.rlen; start = ms(); }
        if (ms() - start > 15000) return "TLS: no answer from the server";
    }
    return 0;
}

static void aad_make(u8 *aad, u32 hi, u32 lo, int type, int len) {
    aad[0] = hi >> 24; aad[1] = hi >> 16; aad[2] = hi >> 8; aad[3] = hi; aad[4] = lo >> 24; aad[5] = lo >> 16; aad[6] = lo >> 8; aad[7] = lo;
    aad[8] = type; aad[9] = 3; aad[10] = 3; aad[11] = len >> 8; aad[12] = len;
}

/* the next record from the server; decrypts it in place */
static const char *tls_rec(int *type, u8 **body, int *len) {
    const char *e = tls_wait(5);
    if (e) return e;
    int n = get16(nm->tcpbuf + tl.pos + 3);
    if (n > 16640) return "TLS: bad record";
    if ((e = tls_wait(5 + n))) return e;
    u8 *h = nm->tcpbuf + tl.pos, *p = h + 5;
    tl.pos += 5 + n;
    *type = h[0];
    if (tl.enc_s && h[0] != 20) {
        if (n < 24) return "TLS: bad record";
        u8 iv[12], aad[13];
        memcpy(iv, tl.salt_s, 4); memcpy(iv + 4, p, 8);
        aad_make(aad, tl.seq_s_hi, tl.seq_s_lo, h[0], n - 24);
        if (!gcm(tl.rk_s, tl.h_s, iv, aad, 13, p + 8, n - 24, p + 8, p + n - 16, 1)) return "TLS: bad record (wrong key or damaged data)";
        if (++tl.seq_s_lo == 0) tl.seq_s_hi++;
        *body = p + 8; *len = n - 24;
    } else { *body = p; *len = n; }
    return 0;
}

static const char *tls_alert(int level, int desc) {
    scopy(tls_msg, "TLS alert ", sizeof tls_msg);
    char d[8]; int k = 0, v = desc; do { d[k++] = '0' + v % 10; v /= 10; } while (v);
    char o[8]; int j = 0; while (k) o[j++] = d[--k]; o[j] = 0;
    scat(tls_msg, o, sizeof tls_msg);
    (void)level;
    return tls_msg;
}

static const char *tls_send_rec(int type, const u8 *data, int n) {
    u8 *o = tl.sbuf; int len;
    o[0] = type; o[1] = 3; o[2] = 3;
    if (!tl.enc_c) { put16(o + 3, n); memcpy(o + 5, data, n); len = 5 + n; }
    else {
        u8 iv[12], aad[13];
        put16(o + 3, n + 24);
        aad_make(aad, tl.seq_c_hi, tl.seq_c_lo, type, n);
        memcpy(iv, tl.salt_c, 4); memcpy(iv + 4, aad, 8); memcpy(o + 5, aad, 8);
        gcm(tl.rk_c, tl.h_c, iv, aad, 13, data, n, o + 13, o + 13 + n, 0);
        if (++tl.seq_c_lo == 0) tl.seq_c_hi++;
        len = 5 + 8 + n + 16;
    }
    return tcp_send(o, len);
}

/* next handshake message from the server (several can share a record, one can span records) */
static void hs_done(void) { memmove(tl.srv, tl.srv + tl.consume, tl.srvlen - tl.consume); tl.srvlen -= tl.consume; tl.consume = 0; }
static const char *hs_get(int *type, u8 **body, int *len) {
    if (tl.consume) hs_done();
    for (;;) {
        if (tl.srvlen >= 4) {
            int l = tl.srv[1] << 16 | tl.srv[2] << 8 | tl.srv[3];
            if (l + 4 > (int)sizeof tl.srv) return "TLS: the server sent a handshake message that is too big";
            if (tl.srvlen >= l + 4) { *type = tl.srv[0]; *body = tl.srv + 4; *len = l; tl.consume = l + 4; return 0; }
        }
        int rt, n; u8 *b;
        const char *e = tls_rec(&rt, &b, &n);
        if (e) return e;
        if (rt == 21) return n >= 2 ? tls_alert(b[0], b[1]) : "TLS: alert";
        if (rt == 20) { if (tl.srvlen) return "TLS: unexpected ChangeCipherSpec"; tl.enc_s = 1; tl.seq_s_hi = tl.seq_s_lo = 0; continue; }
        if (rt != 22) return "TLS: unexpected record during the handshake";
        if (tl.srvlen + n > (int)sizeof tl.srv) return "TLS: handshake data too big";
        memcpy(tl.srv + tl.srvlen, b, n); tl.srvlen += n;
    }
}

static const char *tls_handshake(const char *host) {
    struct sha th; sha_init(&th);
    memset(&tl, 0, sizeof tl);
    int hl = slen(host);
    if (hl > 200) return "host name too long";
    u8 cr[32], sr[32], priv[32], pub[32], spub[32], base[32];
    tls_random(cr, 32); tls_random(priv, 32);
    memset(base, 0, 32); base[0] = 9;
    x25519(pub, priv, base);

    /* ClientHello */
    u8 ch[512]; int o = 0;
    ch[o++] = 1; o += 3;
    ch[o++] = 3; ch[o++] = 3; memcpy(ch + o, cr, 32); o += 32; ch[o++] = 0;
    put16(ch + o, 4); o += 2; ch[o++] = 0xC0; ch[o++] = 0x2F; ch[o++] = 0xC0; ch[o++] = 0x2B;   /* RSA and ECDSA servers */
    ch[o++] = 1; ch[o++] = 0;
    int ext = o; o += 2;
    put16(ch + o, 0); put16(ch + o + 2, hl + 5); put16(ch + o + 4, hl + 3); ch[o + 6] = 0; put16(ch + o + 7, hl); memcpy(ch + o + 9, host, hl); o += 9 + hl;
    put16(ch + o, 10); put16(ch + o + 2, 6); put16(ch + o + 4, 4); put16(ch + o + 6, 0x001D); put16(ch + o + 8, 0x0017); o += 10;   /* P-256 only because servers with an ECDSA certificate want to see it */
    put16(ch + o, 11); put16(ch + o + 2, 2); ch[o + 4] = 1; ch[o + 5] = 0; o += 6;
    { static const u16 sig[] = { 0x0403, 0x0804, 0x0401, 0x0503, 0x0805, 0x0501, 0x0806, 0x0601 };
      put16(ch + o, 13); put16(ch + o + 2, 18); put16(ch + o + 4, 16); o += 6;
      for (int i = 0; i < 8; i++) { put16(ch + o, sig[i]); o += 2; } }
    put16(ch + ext, o - ext - 2);
    put24(ch + 1, o - 4);
    sha_update(&th, ch, o);
    const char *e = tls_send_rec(22, ch, o);
    if (e) return e;

    /* ServerHello ... ServerHelloDone */
    int got_sh = 0, got_ske = 0;
    for (;;) {
        int type, len; u8 *b;
        if ((e = hs_get(&type, &b, &len))) return e;
        sha_update(&th, tl.srv, len + 4);
        if (type == 2) {
            if (len < 38 || get16(b) != 0x0303) return "the server does not speak TLS 1.2";
            memcpy(sr, b + 2, 32);
            int sid = b[34];
            if (len < 35 + sid + 3) return "TLS: bad ServerHello";
            if (get16(b + 35 + sid) != 0xC02F && get16(b + 35 + sid) != 0xC02B) return "TLS: the server does not offer ECDHE-AES128-GCM-SHA256";
            got_sh = 1;
        } else if (type == 12) {
            if (len < 36 || b[0] != 3 || get16(b + 1) != 0x001D || b[3] != 32) return "TLS: the server uses a key exchange VotkaOS does not know";
            memcpy(spub, b + 4, 32); got_ske = 1;
        } else if (type == 14) break;
    }
    if (!got_sh || !got_ske) return "TLS: incomplete server answer";

    /* keys */
    u8 pre[32], seed[64], master[48], kb[40];
    x25519(pre, priv, spub);
    { int z = 0; for (int i = 0; i < 32; i++) z |= pre[i]; if (!z) return "TLS: bad key from the server"; }
    memcpy(seed, cr, 32); memcpy(seed + 32, sr, 32);
    tls_prf(pre, 32, "master secret", seed, 64, master, 48);
    memcpy(seed, sr, 32); memcpy(seed + 32, cr, 32);
    tls_prf(master, 48, "key expansion", seed, 64, kb, 40);
    aes_expand(kb, tl.rk_c); aes_expand(kb + 16, tl.rk_s);
    { u8 z[16]; memset(z, 0, 16); aes_block(tl.rk_c, z, tl.h_c); aes_block(tl.rk_s, z, tl.h_s); }
    memcpy(tl.salt_c, kb + 32, 4); memcpy(tl.salt_s, kb + 36, 4);
    memset(priv, 0, 32); memset(pre, 0, 32);

    /* ClientKeyExchange, ChangeCipherSpec, Finished */
    u8 cke[37]; cke[0] = 16; put24(cke + 1, 33); cke[4] = 32; memcpy(cke + 5, pub, 32);
    sha_update(&th, cke, 37);
    if ((e = tls_send_rec(22, cke, 37))) return e;
    { u8 one = 1; if ((e = tls_send_rec(20, &one, 1))) return e; }
    tl.enc_c = 1;
    u8 hash[32], fin[16];
    sha_final(&th, hash);
    fin[0] = 20; put24(fin + 1, 12);
    tls_prf(master, 48, "client finished", hash, 32, fin + 4, 12);
    sha_update(&th, fin, 16);
    sha_final(&th, hash);                                  /* what the server's Finished must cover */
    if ((e = tls_send_rec(22, fin, 16))) return e;

    /* server Finished */
    u8 want[12];
    tls_prf(master, 48, "server finished", hash, 32, want, 12);
    int type, len; u8 *b;
    if ((e = hs_get(&type, &b, &len))) return e;
    if (type != 20 || len != 12) return "TLS: the server did not finish the handshake";
    int diff = 0; for (int i = 0; i < 12; i++) diff |= b[i] ^ want[i];
    if (diff) return "TLS: the server's Finished message is wrong";
    tl.consume = 0; tl.srvlen = 0;
    memset(master, 0, 48);
    return 0;
}

static const char *tls_write(const u8 *d, int n) {
    while (n > 0) {
        int k = n > 8000 ? 8000 : n;
        const char *e = tls_send_rec(23, d, k);
        if (e) return e;
        d += k; n -= k;
    }
    return 0;
}

/* decrypts every complete record that has arrived; plain text collects in tl.plain */
static const char *tls_pump(void) {
    for (;;) {
        if (t.rlen < tl.pos + 5) return 0;
        int n = get16(nm->tcpbuf + tl.pos + 3);
        if (n > 16640) return "TLS: bad record";
        if (t.rlen < tl.pos + 5 + n) return 0;
        int type, len; u8 *b;
        const char *e = tls_rec(&type, &b, &len);
        if (e) return e;
        if (type == 23) {
            if (tl.plen + len <= (int)sizeof tl.plain) { memcpy(tl.plain + tl.plen, b, len); tl.plen += len; } else tl.over = 1;
        } else if (type == 21 && len >= 2) {
            if (b[1] == 0) tl.closed = 1;
            else if (b[0] == 2) return tls_alert(b[0], b[1]);
        }
    }
}

static void tls_close(void) {
    if (tl.enc_c && t.state == TS_OPEN) { u8 al[2] = { 1, 0 }; tls_send_rec(21, al, 2); }
}
