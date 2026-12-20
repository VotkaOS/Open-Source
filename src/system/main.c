static void first_boot(void) {
    color = 0x0B; print("=== VotkaOS setup ===\n\n"); color = 0x0A;
    askname("Your user name [user]: ", cfg.user, "user");
    askname("Computer name [votka]: ", cfg.host, "votka");
    askpass();
    asktz(1);
    memset(fsmem, 0, sizeof fsmem);
    fs[0].used = 1; fs[0].dir = 1; fs[0].mode = 0755; now(&fs[0].mtime);
    int home = mknode("home", 0, 1);
    mknode("bin", 0, 1); mknode("etc", 0, 1); mknode("tmp", 0, 1);
    int me = mknode(cfg.user, home, 1);
    fwrite_(mknode("readme.txt", me, 0), "Salam! Welcome to VotkaOS.\n", 0);
    if (disk_sectors >= 8192) {       /* empty drive: installs by itself; used drive: asks for ERASE */
        print("Drive found, installing VotkaOS on it...\n");
        install();
    } else print("No IDE hard disk found: running live, files are lost at power off.\n");
}

void kmain(void) {
    color = 0x0A; clear();
    ata_detect();
    installed = load();
    if (installed) {
        set_tzmin();
        while (cfg.pass) {
            char in[32];
            print(cfg.host); print(" login: "); print(cfg.user); putc_('\n');
            ask("Password: ", in, 32, 1);
            if (hash(in) == cfg.pass) break;
            print("Wrong password.\n"); delay_sec(2);
        }
    } else first_boot();
    cwd = oldcwd = resolve("~");
    if (cwd < 0) cwd = oldcwd = 0;
    boot_sec = daysec();
    print("\nVotkaOS 0.6.1. Welcome "); print(cfg.user); print("! Type 'help'.\nGames: snake, chess\n\n");
    char line[256];
    for (;;) { readline(line); run(line); sync_(); }
}
