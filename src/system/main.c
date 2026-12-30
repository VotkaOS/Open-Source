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
    int ex = mknode("examples", me, 1);
    fwrite_(mknode("hello.vk", ex, 0),
        "# VotkaOS's own script language. Start it with: run hello.vk\n"
        "ask name \"Your name? \"\n"
        "if name == \"\" { let name = user }\n"
        "color yellow\n"
        "say \"Salam {name}!\"\n"
        "color green\n"
        "for i in 1..3 { say \"{i} x {i} = {i * i}\" }\n"
        "$ echo This line comes from a shell command\n", 0);
    fwrite_(mknode("hello.sh", ex, 0),
        "#!/bin/sh\n"
        "# sh hello.sh NAME\n"
        "name=${1:-$USER}\n"
        "echo \"Salam $name!\"\n"
        "for i in 1 2 3; do\n"
        "    echo \"$i x $i = $((i * i))\"\n"
        "done\n", 0);
    fwrite_(mknode("hello.bat", ex, 0),
        "@echo off\n"
        "rem bat hello.bat NAME\n"
        "set name=%1\n"
        "if \"%name%\"==\"\" set name=%USERNAME%\n"
        "echo Salam %name%!\n"
        "for /l %%i in (1,1,3) do (\n"
        "    set /a n=%%i*%%i\n"
        "    echo %%i x %%i = %n%\n"
        ")\n", 0);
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
    { int m = resolve("/etc/mouse"); if (m >= 0 && !fs[m].dir) mouse_setup(fs[m].data); }
    print("\nVotkaOS 0.8.0. Welcome "); print(cfg.user); print("! Type 'help'.\nGames: snake, chess\n\n");
    char line[256];
    for (;;) { readline(line); stopkey = 0; run(line); sync_(); }
}
