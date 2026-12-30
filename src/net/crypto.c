/* ---------- crypto for TLS 1.2: SHA-256, HMAC, PRF, AES-128-GCM, X25519 (32-bit integers only) ---------- */

/* ---- SHA-256 ---- */
struct sha { u32 h[8]; u8 buf[64]; u32 fill, total; };
static const u32 sha_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha_init(struct sha *s) {
    static const u32 iv[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    for (int i = 0; i < 8; i++) s->h[i] = iv[i];
    s->fill = s->total = 0;
}
static void sha_block(struct sha *s, const u8 *p) {
    u32 w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++) w[i] = (u32)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
        u32 s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        u32 s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (int i = 0; i < 64; i++) {
        u32 t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + sha_k[i] + w[i];
        u32 t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
static void sha_update(struct sha *s, const void *data, u32 n) {
    const u8 *p = data;
    s->total += n;
    while (n) {
        u32 k = 64 - s->fill; if (k > n) k = n;
        memcpy(s->buf + s->fill, p, k); s->fill += k; p += k; n -= k;
        if (s->fill == 64) { sha_block(s, s->buf); s->fill = 0; }
    }
}
static void sha_final(struct sha *src, u8 *out) {       /* works on a copy: the running hash can go on */
    struct sha s = *src;
    u32 bits_hi = s.total >> 29, bits_lo = s.total << 3;
    u8 pad[72]; int n = 0;
    pad[n++] = 0x80;
    while ((s.fill + n) % 64 != 56) pad[n++] = 0;
    pad[n++] = bits_hi >> 24; pad[n++] = bits_hi >> 16; pad[n++] = bits_hi >> 8; pad[n++] = bits_hi;
    pad[n++] = bits_lo >> 24; pad[n++] = bits_lo >> 16; pad[n++] = bits_lo >> 8; pad[n++] = bits_lo;
    sha_update(&s, pad, n);
    for (int i = 0; i < 8; i++) { out[i * 4] = s.h[i] >> 24; out[i * 4 + 1] = s.h[i] >> 16; out[i * 4 + 2] = s.h[i] >> 8; out[i * 4 + 3] = s.h[i]; }
}
static void sha256(const void *d, u32 n, u8 *out) { struct sha s; sha_init(&s); sha_update(&s, d, n); sha_final(&s, out); }

static void hmac256(const u8 *key, int kl, const u8 *msg, int ml, u8 *out) {
    u8 k[64], pad[64], in[32]; struct sha s;
    memset(k, 0, 64);
    if (kl > 64) sha256(key, kl, k); else memcpy(k, key, kl);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    sha_init(&s); sha_update(&s, pad, 64); sha_update(&s, msg, ml); sha_final(&s, in);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    sha_init(&s); sha_update(&s, pad, 64); sha_update(&s, in, 32); sha_final(&s, out);
}
/* TLS 1.2 PRF (P_SHA256) */
static void tls_prf(const u8 *sec, int sl, const char *label, const u8 *seed, int seedl, u8 *out, int outl) {
    u8 ls[128], a[32], blk[32 + 128]; int ll = slen(label);
    memcpy(ls, label, ll); memcpy(ls + ll, seed, seedl); ll += seedl;
    hmac256(sec, sl, ls, ll, a);
    for (int done = 0; done < outl;) {
        memcpy(blk, a, 32); memcpy(blk + 32, ls, ll);
        u8 o[32]; hmac256(sec, sl, blk, 32 + ll, o);
        for (int i = 0; i < 32 && done < outl; i++) out[done++] = o[i];
        hmac256(sec, sl, a, 32, a);
    }
}

/* ---- AES-128 (encrypt only) + GCM ---- */
static u8 aes_sbox[256];
static int aes_ready;
static u8 xt(u8 x) { return (x << 1) ^ ((x & 0x80) ? 0x1B : 0); }
static void aes_tables(void) {
    u8 p = 1, q = 1;
    do {
        p = p ^ xt(p);                                  /* multiply p by 3 */
        q ^= q << 1; q ^= q << 2; q ^= q << 4; if (q & 0x80) q ^= 0x09;   /* divide q by 3 */
        u8 x = q ^ ((q << 1) | (q >> 7)) ^ ((q << 2) | (q >> 6)) ^ ((q << 3) | (q >> 5)) ^ ((q << 4) | (q >> 4));
        aes_sbox[p] = x ^ 0x63;
    } while (p != 1);
    aes_sbox[0] = 0x63;
    aes_ready = 1;
}
static void aes_expand(const u8 *key, u8 *rk /* 176 bytes */) {
    if (!aes_ready) aes_tables();
    memcpy(rk, key, 16);
    u8 rc = 1;
    for (int i = 16; i < 176; i += 4) {
        u8 t[4] = { rk[i - 4], rk[i - 3], rk[i - 2], rk[i - 1] };
        if (i % 16 == 0) {
            u8 x = t[0]; t[0] = aes_sbox[t[1]] ^ rc; t[1] = aes_sbox[t[2]]; t[2] = aes_sbox[t[3]]; t[3] = aes_sbox[x];
            rc = xt(rc);
        }
        for (int k = 0; k < 4; k++) rk[i + k] = rk[i - 16 + k] ^ t[k];
    }
}
static void aes_block(const u8 *rk, const u8 *in, u8 *out) {
    u8 s[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ rk[i];
    for (int r = 1; r <= 10; r++) {
        u8 t[16];
        for (int i = 0; i < 16; i++) t[i] = aes_sbox[s[i]];
        /* shift rows: state is column-major, row i shifts left by i */
        for (int c = 0; c < 4; c++) for (int row = 0; row < 4; row++) s[c * 4 + row] = t[((c + row) & 3) * 4 + row];
        if (r < 10)
            for (int c = 0; c < 4; c++) {
                u8 *p = s + c * 4, a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3], all = a0 ^ a1 ^ a2 ^ a3;
                p[0] ^= all ^ xt(a0 ^ a1); p[1] ^= all ^ xt(a1 ^ a2); p[2] ^= all ^ xt(a2 ^ a3); p[3] ^= all ^ xt(a3 ^ a0);
            }
        for (int i = 0; i < 16; i++) s[i] ^= rk[r * 16 + i];
    }
    memcpy(out, s, 16);
}
static void gf_mul(u8 *x, const u8 *h) {                /* x = x * h in GF(2^128), GCM bit order */
    u8 z[16], v[16];
    memset(z, 0, 16); memcpy(v, h, 16);
    for (int i = 0; i < 128; i++) {
        if ((x[i >> 3] >> (7 - (i & 7))) & 1) for (int k = 0; k < 16; k++) z[k] ^= v[k];
        int lsb = v[15] & 1;
        for (int k = 15; k > 0; k--) v[k] = (v[k] >> 1) | (v[k - 1] << 7);
        v[0] >>= 1;
        if (lsb) v[0] ^= 0xE1;
    }
    memcpy(x, z, 16);
}
static void ghash_part(u8 *y, const u8 *h, const u8 *d, int n) {
    while (n > 0) {
        int k = n < 16 ? n : 16;
        for (int i = 0; i < k; i++) y[i] ^= d[i];
        gf_mul(y, h);
        d += k; n -= k;
    }
}
static void gcm_tag(const u8 *rk, const u8 *h, const u8 *j0, const u8 *aad, int al, const u8 *ct, int n, u8 *tag) {
    u8 y[16], l[16], t[16];
    memset(y, 0, 16);
    ghash_part(y, h, aad, al);
    ghash_part(y, h, ct, n);
    memset(l, 0, 16);
    l[4] = (al * 8) >> 24; l[5] = (al * 8) >> 16; l[6] = (al * 8) >> 8; l[7] = al * 8;
    l[12] = (n * 8) >> 24; l[13] = (n * 8) >> 16; l[14] = (n * 8) >> 8; l[15] = n * 8;
    for (int i = 0; i < 16; i++) y[i] ^= l[i];
    gf_mul(y, h);
    aes_block(rk, j0, t);
    for (int i = 0; i < 16; i++) tag[i] = y[i] ^ t[i];
}
static void gcm_ctr(const u8 *rk, const u8 *j0, const u8 *in, int n, u8 *out) {
    u8 ctr[16], ks[16];
    memcpy(ctr, j0, 16);
    for (int off = 0; off < n; off += 16) {
        for (int k = 15; k >= 12; k--) if (++ctr[k]) break;
        aes_block(rk, ctr, ks);
        int k = n - off < 16 ? n - off : 16;
        for (int i = 0; i < k; i++) out[off + i] = in[off + i] ^ ks[i];
    }
}
/* AES-GCM, 12 byte nonce, 16 byte tag. encrypt: in -> out, tag written. decrypt: tag checked first, returns 1 if good */
static int gcm(const u8 *rk, const u8 *h, const u8 *iv, const u8 *aad, int al, const u8 *in, int n, u8 *out, u8 *tag, int dec) {
    u8 j0[16], t[16];
    memcpy(j0, iv, 12); j0[12] = j0[13] = j0[14] = 0; j0[15] = 1;
    if (dec) {
        gcm_tag(rk, h, j0, aad, al, in, n, t);
        int diff = 0;
        for (int i = 0; i < 16; i++) diff |= t[i] ^ tag[i];
        if (diff) return 0;
        gcm_ctr(rk, j0, in, n, out);
        return 1;
    }
    gcm_ctr(rk, j0, in, n, out);
    gcm_tag(rk, h, j0, aad, al, out, n, tag);
    return 1;
}

/* ---- X25519: numbers are 32 limbs of 8 bits, so no 64-bit arithmetic is needed ---- */
typedef int fe[32];
static void fe_carry(int *o) {
    for (int k = 0; k < 3; k++) {
        int c = 0;
        for (int i = 0; i < 32; i++) { o[i] += c; c = o[i] >> 8; o[i] &= 255; }
        o[0] += 38 * c;
    }
}
static void fe_add(int *o, const int *a, const int *b) { for (int i = 0; i < 32; i++) o[i] = a[i] + b[i]; fe_carry(o); }
static void fe_sub(int *o, const int *a, const int *b) { for (int i = 0; i < 32; i++) o[i] = a[i] - b[i]; fe_carry(o); }
static void fe_mul(int *o, const int *a, const int *b) {
    int t[63];
    for (int i = 0; i < 63; i++) t[i] = 0;
    for (int i = 0; i < 32; i++) for (int j = 0; j < 32; j++) t[i + j] += a[i] * b[j];
    for (int i = 0; i < 31; i++) t[i] += 38 * t[i + 32];
    for (int i = 0; i < 32; i++) o[i] = t[i];
    fe_carry(o);
}
static void fe_swap(int *a, int *b, int bit) {
    int m = -bit;
    for (int i = 0; i < 32; i++) { int t = m & (a[i] ^ b[i]); a[i] ^= t; b[i] ^= t; }
}
static void fe_inv(int *o, const int *in) {
    fe c;
    for (int i = 0; i < 32; i++) c[i] = in[i];
    for (int a = 253; a >= 0; a--) { fe_mul(c, c, c); if (a != 2 && a != 4) fe_mul(c, c, in); }
    for (int i = 0; i < 32; i++) o[i] = c[i];
}
static void fe_pack(u8 *out, const int *n) {
    fe t; int u[32];
    for (int i = 0; i < 32; i++) t[i] = n[i];
    fe_carry(t);
    for (int k = 0; k < 2; k++) {                        /* fold bit 255 (2^255 = 19) */
        int c = t[31] >> 7; t[31] &= 127; t[0] += 19 * c;
        for (int i = 0; i < 31; i++) { t[i + 1] += t[i] >> 8; t[i] &= 255; }
    }
    int c = 19;                                          /* subtract p if t >= p: t + 19 reaches 2^255 */
    for (int i = 0; i < 32; i++) { u[i] = t[i] + c; c = u[i] >> 8; u[i] &= 255; }
    if (u[31] & 128) { u[31] &= 127; for (int i = 0; i < 32; i++) t[i] = u[i]; }
    for (int i = 0; i < 32; i++) out[i] = t[i];
}
static void x25519(u8 *out, const u8 *scalar, const u8 *point) {
    static const fe k121665 = { 0x41, 0xDB, 0x01 };
    u8 z[32]; fe x, a, b, c, d, e, f;
    memcpy(z, scalar, 32); z[31] = (z[31] & 127) | 64; z[0] &= 248;
    for (int i = 0; i < 32; i++) { x[i] = point[i]; a[i] = c[i] = d[i] = 0; }
    x[31] &= 127;
    for (int i = 0; i < 32; i++) b[i] = x[i];
    a[0] = d[0] = 1;
    for (int i = 254; i >= 0; i--) {
        int r = (z[i >> 3] >> (i & 7)) & 1;
        fe_swap(a, b, r); fe_swap(c, d, r);
        fe_add(e, a, c); fe_sub(a, a, c); fe_add(c, b, d); fe_sub(b, b, d);
        fe_mul(d, e, e); fe_mul(f, a, a); fe_mul(a, c, a); fe_mul(c, b, e);
        fe_add(e, a, c); fe_sub(a, a, c); fe_mul(b, a, a); fe_sub(c, d, f);
        fe_mul(a, c, k121665); fe_add(a, a, d); fe_mul(c, c, a); fe_mul(a, d, f);
        fe_mul(d, b, x); fe_mul(b, e, e);
        fe_swap(a, b, r); fe_swap(c, d, r);
    }
    fe_inv(c, c); fe_mul(a, a, c);
    fe_pack(out, a);
}

/* ---- TLS state lives in the network memory block (see nic.c) ---- */
struct tlsst {
    u8 rk_c[176], rk_s[176], h_c[16], h_s[16], salt_c[4], salt_s[4];
    u32 seq_c_hi, seq_c_lo, seq_s_hi, seq_s_lo;
    int enc_c, enc_s;
    int pos;                         /* how far the record reader has got in the TCP buffer */
    int closed, over;
    int consume;                     /* size of the handshake message handed out last */
    int srvlen; u8 srv[20000];       /* handshake messages from the server, being assembled */
    int plen; u8 plain[262144];       /* decrypted application data */
    u8 sbuf[16700];                  /* record being sent */
};

/* ---- entropy: timing of packets and timers, mixed into a pool (a VM has little of it) ---- */
static u32 ent_pool[8], ent_i;
static void ent_add(u32 v) { u32 k = ent_i++ & 7; ent_pool[k] = (ent_pool[k] ^ v) * 2654435761u + (ent_pool[(k + 1) & 7] >> 7) + 0x9E3779B9u; }
