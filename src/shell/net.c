/* ---------- network commands: ifconfig, ping, nslookup, wget, curl ---------- */
static void print_ip(u32 ip) {
    printn(ip >> 24); putc_('.'); printn(ip >> 16 & 255); putc_('.'); printn(ip >> 8 & 255); putc_('.'); printn(ip & 255);
}
static int need_net(const char *cmd) {
    net_enter();
    if (net_up) return 1;
    if (net_start(!capture)) return 1;
    err(cmd, 0, "network is not available");
    return 0;
}
static void cmd_ifconfig(const char *arg) {
    net_enter();
    if (arg && seq(arg, "dhcp")) { net_up = 0; net_tried = 1; }
    if (!net_up && !net_start(1)) return;
    print("eth0: "); print(nic_name); print("  MAC ");
    for (int i = 0; i < 6; i++) { char h[3] = { "0123456789abcdef"[mac[i] >> 4], "0123456789abcdef"[mac[i] & 15], 0 }; print(h); if (i < 5) putc_(':'); }
    print("\n  inet "); print_ip(my_ip); print("  netmask "); print_ip(my_mask);
    print("\n  gateway "); print_ip(my_gw); print("  dns "); print_ip(my_dns); putc_('\n');
}
static void cmd_ping(int na, char **a, int hasc) {
    if (!na) { err("ping", 0, "usage: ping [-c COUNT] HOST"); return; }
    int count = hasc && na >= 2 ? atoi_(a[0]) : 4;
    if (count < 1) count = 1;
    if (count > 20) count = 20;
    const char *host = a[na - 1];
    if (!need_net("ping")) return;
    u32 ip; const char *e = dns_resolve(host, &ip);
    if (e) { err("ping", host, e); return; }
    print("PING "); print(host); print(" ("); print_ip(ip); print(")\n");
    int got = 0;
    for (int i = 0; i < count; i++) {
        u32 rtt;
        if (ping_once(ip, i + 1, &rtt)) { got++; print("reply from "); print_ip(ip); print(": seq="); printn(i + 1); print(" time="); printn(rtt); print(" ms\n"); }
        else { print("seq="); printn(i + 1); print(" no reply\n"); }
        if (i + 1 < count) { u32 t = ms(); while (ms() - t < 800) net_poll(); }
    }
    printn(count); print(" sent, "); printn(got); print(" received\n");
}
static void cmd_nslookup(const char *host) {
    if (!host) { err("nslookup", 0, "usage: nslookup HOST"); return; }
    if (!need_net("nslookup")) return;
    u32 ip; const char *e = dns_resolve(host, &ip);
    if (e) { err("nslookup", host, e); return; }
    print(host); print(" has address "); print_ip(ip); putc_('\n');
}
/* wget URL [FILE]  saves the answer;  curl URL  prints it */
static void cmd_get(const char *cmd, int na, char **a) {
    if (!na) { err(cmd, 0, seq(cmd, "wget") ? "usage: wget URL [FILE]" : "usage: curl URL"); return; }
    if (!need_net(cmd)) return;
    int n = 0;
    const char *e = http_get(a[0], dl, seq(cmd, "wget") ? DATAN : IDX_MAX, &n);
    if (e) { err(cmd, 0, e); return; }
    if (seq(cmd, "curl")) {
        for (int i = 0; i < n; i++) { u8 c = dl[i]; if (c == '\n' || c == '\t' || (c >= 32 && c < 127)) putc_(c); else if (c != '\r') putc_('.'); }
        if (n && dl[n - 1] != '\n') putc_('\n');
        return;
    }
    char name[NAMEN];
    if (na >= 2) scopy(name, a[1], NAMEN);
    else {
        const char *u = a[0], *b = u; int k = 0;
        for (const char *p = u + 7; *p && *p != '?' && *p != '#'; p++) if (*p == '/') b = p + 1;
        if (b == u) b = u + slen(u);
        while (b[k] && b[k] != '?' && b[k] != '#' && k < NAMEN - 1) { name[k] = b[k]; k++; }
        name[k] = 0;
        if (!k || (b >= u + 7 && b[-1] == ':')) scopy(name, "index.html", NAMEN);
    }
    int f = resolve(name);
    if (f < 0) f = create(name, 0);
    if (f < 0 || fs[f].dir) { err(cmd, name, "cannot write this file"); return; }
    memcpy(fs[f].data, dl, n); fs[f].data[n < DATAN ? n : DATAN - 1] = 0; fs[f].size = n; now(&fs[f].mtime);
    print("Saved "); printn(n); print(" bytes to "); print(name); putc_('\n');
}
