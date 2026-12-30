/* ---------- the system mouse in text mode ----------
 * Works wherever the system waits for a key (shell, nano, questions, text plugins):
 *   left button     select text by dragging, double click selects a word; selecting copies
 *   right / middle  paste
 *   wheel           up and down
 * Switched on and off by the 'mouse' plugin; the setting is the file /etc/mouse ("on 5"). */
static int sysmouse, mouse_speed = 5, in_gfx;
static int pt_x, pt_y, pt_fx = W * 4, pt_fy = H * 4;       /* cell, and position in 1/8 cells */
static int pt_shown, pt_btn, sel_a = -1, sel_b, sel_shown;
static char clip[2048];

static void pt_flip(int i) { vga[i] ^= 0x7700; }
static void sel_flip(void) { int a = sel_a < sel_b ? sel_a : sel_b, b = sel_a < sel_b ? sel_b : sel_a; for (int i = a; i <= b; i++) pt_flip(i); }
static void pt_erase(void) {
    if (pt_shown) { pt_flip(pt_y * W + pt_x); pt_shown = 0; }
    if (sel_shown) { sel_flip(); sel_shown = 0; }
}
static void pt_draw(void) {
    if (sel_a >= 0) { sel_flip(); sel_shown = 1; }
    pt_flip(pt_y * W + pt_x); pt_shown = 1;
}
static void sel_copy(void) {                                /* rows without the spaces at their end */
    int a = sel_a < sel_b ? sel_a : sel_b, b = sel_a < sel_b ? sel_b : sel_a, n = 0;
    for (int y = a / W; y <= b / W; y++) {
        int x0 = y == a / W ? a % W : 0, x1 = y == b / W ? b % W : W - 1;
        while (x1 >= x0 && (vga[y * W + x1] & 255) <= ' ') x1--;
        for (int x = x0; x <= x1 && n < (int)sizeof clip - 2; x++) { u8 c = vga[y * W + x]; clip[n++] = c >= ' ' && c < 127 ? c : ' '; }
        if (y < b / W && n < (int)sizeof clip - 2) clip[n++] = ' ';      /* never a line end: pasting must not start a command */
    }
    clip[n] = 0;
}
static int pt_word(int i) { u8 c = vga[i]; return c > ' ' && !(c == '"' || c == '\'' || c == ';' || c == '|' || c == '(' || c == ')' || c == '<' || c == '>'); }
static void pointer_hide(void) { if (!in_gfx) pt_erase(); else pt_shown = sel_shown = 0; sel_a = -1; }
static void pointer_tick(void) {
    static u32 last_click; static int last_cell = -1;
    if (!sysmouse || in_gfx) return;
    if (!mouse_on && !mouse_start()) { sysmouse = 0; return; }
    int moved = mouse_dx || mouse_dy, press = mouse_btn & ~pt_btn, drag = mouse_btn & pt_btn & 1, up = pt_btn & ~mouse_btn & 1;
    if (mouse_wheel) { addkey(mouse_wheel < 0 ? K_UP : K_DOWN); mouse_wheel = 0; return; }
    if (!moved && !press && !up) return;
    pt_erase();
    pt_fx += mouse_dx * mouse_speed / 5; pt_fy += mouse_dy * mouse_speed / 10;
    mouse_dx = mouse_dy = 0; pt_btn = mouse_btn;
    pt_fx = pt_fx < 0 ? 0 : pt_fx > W * 8 - 1 ? W * 8 - 1 : pt_fx; pt_fy = pt_fy < 0 ? 0 : pt_fy > H * 8 - 1 ? H * 8 - 1 : pt_fy;
    pt_x = pt_fx / 8; pt_y = pt_fy / 8;
    int at = pt_y * W + pt_x; static int start;
    if (press & 1) {
        u32 now_ = ms(); sel_a = -1; start = at;
        if (at == last_cell && now_ - last_click < 400 && pt_word(at)) {
            sel_a = sel_b = at;
            while (sel_a % W && pt_word(sel_a - 1)) sel_a--;
            while (sel_b % W < W - 1 && pt_word(sel_b + 1)) sel_b++;
            sel_copy(); start = -1;
        }
        last_cell = at; last_click = now_;
    }
    else if (drag && start >= 0 && at != start) { sel_a = start; sel_b = at; }
    else if (up && start >= 0 && sel_a >= 0) sel_copy();
    if (press & 6) { sel_a = -1; for (const char *s = clip; *s; s++) addkey(*s); }
    pt_draw();
}
/* "on 5" or "off 5" */
static void mouse_setup(const char *s) {
    int on = starts(s, "on"); while (*s && !(*s >= '0' && *s <= '9')) s++;
    int v = atoi_(s); mouse_speed = v < 1 ? 5 : v > 20 ? 20 : v;
    if (!on) { pointer_hide(); if (sysmouse) mouse_stop(); sysmouse = 0; return; }
    npit_init(); sysmouse = mouse_start();
}
