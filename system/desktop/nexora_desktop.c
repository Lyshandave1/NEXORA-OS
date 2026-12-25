/*
 * NEXORA OS - freestanding software-rendered desktop shell/compositor
 * (Phase 5 milestone)
 *
 * Draws a NEXORA-owned desktop directly into /dev/fb0 using the software
 * framebuffer helpers (system/include/nexora_gfx.h): wallpaper gradient, top
 * status panel, bottom dock, and a composited application window for the
 * built-in desktop apps (Welcome, Files, Terminal, Settings, About).
 *
 * Layout is authored for a 1280x720 logical canvas and centered in the
 * current framebuffer mode (the QEMU Phase 5 test uses VGA EDID 1280x720).
 * Rendering is pure CPU blitting with no GPU, DRM, libc or third-party
 * graphics toolkit.
 *
 * Interactive input in this milestone is line-oriented over the serial
 * console (the session's stdin/stdout), because no USB/PS2 input stack is
 * enabled in the Phase 5 kernel yet:
 *
 *   1..5 / welcome|files|terminal|settings|about  open a window
 *   0 / close                                    close the window
 *   t / theme                                    toggle teal <-> violet
 *   q / quit                                     return to the shell
 */

#include "nexora_gfx.h"

#define LOGICAL_W 1280
#define LOGICAL_H 720

enum {
    APP_NONE = 0,
    APP_WELCOME = 1,
    APP_FILES = 2,
    APP_TERMINAL = 3,
    APP_SETTINGS = 4,
    APP_ABOUT = 5
};

struct nx_theme {
    const char *name;
    unsigned int bg_top;
    unsigned int bg_bottom;
    unsigned int panel;
    unsigned int panel_line;
    unsigned int card;
    unsigned int card_alt;
    unsigned int border;
    unsigned int accent;
    unsigned int accent_dim;
    unsigned int text;
    unsigned int muted;
    unsigned int danger;
};

static const struct nx_theme themes[2] = {
    {
        "teal",
        NX_RGB(0x05, 0x12, 0x22), NX_RGB(0x0C, 0x2E, 0x4A),
        NX_RGB(0x08, 0x19, 0x2B), NX_RGB(0x17, 0x3E, 0x57),
        NX_RGB(0x0D, 0x22, 0x38), NX_RGB(0x11, 0x2B, 0x44),
        NX_RGB(0x1E, 0x4A, 0x63), NX_RGB(0x2D, 0xD4, 0xBF),
        NX_RGB(0x16, 0x6B, 0x6A), NX_RGB(0xF2, 0xF7, 0xFA),
        NX_RGB(0x8F, 0xB3, 0xC7), NX_RGB(0xF8, 0x71, 0x71)
    },
    {
        "violet",
        NX_RGB(0x12, 0x09, 0x24), NX_RGB(0x2B, 0x14, 0x4E),
        NX_RGB(0x17, 0x0D, 0x2C), NX_RGB(0x3A, 0x24, 0x68),
        NX_RGB(0x22, 0x14, 0x40), NX_RGB(0x2D, 0x1B, 0x54),
        NX_RGB(0x4C, 0x31, 0x83), NX_RGB(0xF4, 0x72, 0xB6),
        NX_RGB(0x7A, 0x35, 0x70), NX_RGB(0xF7, 0xF3, 0xFF),
        NX_RGB(0xC4, 0xB2, 0xE4), NX_RGB(0xFB, 0x71, 0x85)
    }
};

struct nx_desktop {
    struct nx_fb fb;
    int ox;
    int oy;
    int app;
    int theme;
    long uid;
    unsigned long frame;
    char last[64];
    char kernel[160];
};

static const char *app_name(int app)
{
    switch (app) {
    case APP_WELCOME: return "welcome";
    case APP_FILES: return "files";
    case APP_TERMINAL: return "terminal";
    case APP_SETTINGS: return "settings";
    case APP_ABOUT: return "about";
    default: return "none";
    }
}

static const char *window_title(int app)
{
    switch (app) {
    case APP_WELCOME: return "WELCOME";
    case APP_FILES: return "FILES";
    case APP_TERMINAL: return "TERMINAL";
    case APP_SETTINGS: return "SETTINGS";
    case APP_ABOUT: return "ABOUT NEXORA OS";
    default: return "NEXORA DESKTOP";
    }
}

static long now_ms(void)
{
    struct nx_timespec ts;

    if (nx_syscall2(NX_SYS_clock_gettime, 1, (long)&ts) != 0)
        return 0;
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void log_line(const char *s)
{
    nx_puts_fd(1, s);
}

static void append_kv(char *buf, nx_ulong cap, nx_ulong *pos,
                      const char *key, const char *value)
{
    nx_append(buf, cap, pos, " ");
    nx_append(buf, cap, pos, key);
    nx_append(buf, cap, pos, "=");
    nx_append(buf, cap, pos, value);
}

static void append_kv_num(char *buf, nx_ulong cap, nx_ulong *pos,
                          const char *key, unsigned long value)
{
    nx_append(buf, cap, pos, " ");
    nx_append(buf, cap, pos, key);
    nx_append(buf, cap, pos, "=");
    nx_append_ulong(buf, cap, pos, value);
}

static void ui_rect(struct nx_desktop *d, int x, int y, int w, int h,
                    unsigned int c)
{
    nx_gfx_rect(&d->fb, d->ox + x, d->oy + y, w, h, c);
}

static void ui_round(struct nx_desktop *d, int x, int y, int w, int h,
                     int radius, unsigned int c)
{
    nx_gfx_round_rect(&d->fb, d->ox + x, d->oy + y, w, h, radius, c);
}

static void ui_outline(struct nx_desktop *d, int x, int y, int w, int h,
                       int radius, int t, unsigned int c)
{
    nx_gfx_round_outline(&d->fb, d->ox + x, d->oy + y, w, h, radius, t, c);
}

static void ui_text(struct nx_desktop *d, int x, int y, int scale,
                    unsigned int c, const char *s)
{
    nx_gfx_text(&d->fb, d->ox + x, d->oy + y, scale, c, s);
}

static void ui_text_center(struct nx_desktop *d, int x, int y, int w,
                           int scale, unsigned int c, const char *s)
{
    int tw = nx_gfx_text_width(s, scale);
    nx_gfx_text(&d->fb, d->ox + x + (w - tw) / 2, d->oy + y, scale, c, s);
}

static void draw_panel(struct nx_desktop *d, const struct nx_theme *t)
{
    char line[192];
    nx_ulong pos = 0;

    ui_rect(d, 0, 0, LOGICAL_W, 54, t->panel);
    ui_rect(d, 0, 53, LOGICAL_W, 1, t->panel_line);
    ui_rect(d, 0, 0, 7, 54, t->accent);
    ui_text(d, 24, 17, 2, t->text, "NEXORA OS");
    ui_text(d, 178, 22, 1, t->muted, "DESKTOP SHELL / SOFTWARE RENDER");
    ui_text_center(d, 320, 22, 640, 1, t->muted,
                   "1-5 APPS  |  0 CLOSE  |  T THEME  |  Q QUIT");

    nx_append(line, sizeof(line), &pos, "UID ");
    nx_append_ulong(line, sizeof(line), &pos, (unsigned long)d->uid);
    nx_append(line, sizeof(line), &pos, "  |  THEME ");
    nx_append(line, sizeof(line), &pos, t->name);
    nx_append(line, sizeof(line), &pos, "  |  FRAME ");
    nx_append_ulong(line, sizeof(line), &pos, d->frame);
    ui_text(d, LOGICAL_W - nx_gfx_text_width(line, 1) - 20, 22, 1,
            t->accent, line);
}

static void draw_dock(struct nx_desktop *d, const struct nx_theme *t)
{
    static const char *labels[5] = {
        "WELCOME", "FILES", "TERMINAL", "SETTINGS", "ABOUT"
    };
    static const char letters[5] = { 'W', 'F', 'T', 'S', 'A' };
    int dock_w = 880;
    int dock_h = 84;
    int dock_x = (LOGICAL_W - dock_w) / 2;
    int dock_y = LOGICAL_H - dock_h - 18;
    int i;

    ui_round(d, dock_x, dock_y, dock_w, dock_h, 24, t->panel);
    ui_outline(d, dock_x, dock_y, dock_w, dock_h, 24, 1, t->border);
    for (i = 0; i < 5; i++) {
        int tile_x = dock_x + 34 + i * 166;
        int tile_y = dock_y + 10;
        int active = d->app == i + 1;
        unsigned int tile = active ? t->accent : t->card_alt;
        unsigned int ink = active ? t->panel : t->text;

        if (active)
            ui_round(d, tile_x - 5, tile_y - 5, 54, 54, 15,
                     t->accent_dim);
        ui_round(d, tile_x, tile_y, 44, 44, 12, tile);
        {
            char ch[2];
            ch[0] = letters[i];
            ch[1] = '\0';
            ui_text(d, tile_x + 15, tile_y + 10, 3, ink, ch);
        }
        ui_text(d, tile_x - 6, tile_y + 50, 1,
                active ? t->accent : t->muted, labels[i]);
    }
}

static void draw_feature_card(struct nx_desktop *d, const struct nx_theme *t,
                              int x, int y, int w, int h,
                              const char *label, const char *value)
{
    ui_round(d, x, y, w, h, 16, t->card);
    ui_outline(d, x, y, w, h, 16, 1, t->border);
    ui_rect(d, x + 18, y + 20, 5, 18, t->accent);
    ui_text(d, x + 32, y + 24, 1, t->accent, label);
    ui_text(d, x + 18, y + 56, 2, t->text, value);
}

static void draw_welcome(struct nx_desktop *d, const struct nx_theme *t,
                         int x, int y)
{
    ui_text(d, x, y, 3, t->text, "WELCOME TO NEXORA OS");
    ui_rect(d, x, y + 34, 96, 4, t->accent);
    ui_text(d, x, y + 52, 2, t->muted,
            "INDEPENDENT LINUX-BASED OPERATING SYSTEM");
    ui_text(d, x, y + 84, 1, t->muted,
            "OWN BOOT CHAIN  /  OWN USERSPACE  /  NO TELEMETRY  /  NO CUSTOM CRYPTO");

    draw_feature_card(d, t, x, y + 122, 420, 104, "DESKTOP",
                      "SOFTWARE RENDER 1280X720");
    draw_feature_card(d, t, x + 448, y + 122, 420, 104, "UPDATES",
                      "SIGNED NXPKG2 + ROLLBACK");
    draw_feature_card(d, t, x, y + 246, 420, 104, "APPS",
                      "LANDLOCK + SECCOMP SANDBOX");
    draw_feature_card(d, t, x + 448, y + 246, 420, 104, "KERNEL",
                      "UPSTREAM LINUX 6.18.70");
    ui_text(d, x, y + 378, 1, t->muted,
            "THIS IS THE NEXORA-OWNED DESKTOP SHELL, PHASE 5 MILESTONE.");
}

static void draw_files(struct nx_desktop *d, const struct nx_theme *t,
                       int x, int y)
{
    static const char *paths[6] = {
        "/", "/ETC/NEXORA", "/USR/BIN", "/USR/LIBEXEC/NEXORA-APPS",
        "/VAR/LIB/NEXORA", "/ROOT  /HOME/NEXORA"
    };
    static const char *descs[6] = {
        "NEXORA ROOT FILESYSTEM (EXT4)",
        "SYSTEM POLICY + APP PROFILES",
        "NEXORA FREESTANDING USERLAND",
        "SANDBOXED APPLICATIONS",
        "SIGNED PACKAGES + UPDATE STATE",
        "USER HOME DIRECTORIES"
    };
    int i;

    ui_text(d, x, y, 3, t->text, "FILES");
    ui_rect(d, x, y + 34, 64, 4, t->accent);
    for (i = 0; i < 6; i++) {
        int row_y = y + 62 + i * 56;
        ui_round(d, x, row_y, 890, 46, 10, i % 2 == 0 ? t->card : t->card_alt);
        ui_rect(d, x + 16, row_y + 17, 12, 12, t->accent);
        ui_text(d, x + 42, row_y + 17, 2, t->text, paths[i]);
        ui_text(d, x + 400, row_y + 20, 1, t->muted, descs[i]);
    }
}

static void draw_terminal(struct nx_desktop *d, const struct nx_theme *t,
                          int x, int y)
{
    char line[160];
    nx_ulong pos = 0;

    ui_text(d, x, y, 3, t->text, "TERMINAL");
    ui_rect(d, x, y + 34, 96, 4, t->accent);
    ui_round(d, x, y + 58, 890, 300, 14, NX_RGB(0x04, 0x0C, 0x14));
    ui_outline(d, x, y + 58, 890, 300, 14, 1, t->border);
    ui_text(d, x + 22, y + 80, 2, t->accent, "NEXORA DESKTOP SHELL");
    ui_text(d, x + 22, y + 112, 1, t->muted,
            "SERIAL-DRIVEN INPUT - LINE COMMANDS 1-5, 0, T, Q");

    pos = 0;
    nx_append(line, sizeof(line), &pos, "NEXORA@NEXORA:~$ DESKTOP --RENDER");
    ui_text(d, x + 22, y + 152, 2, t->text, line);

    pos = 0;
    nx_append(line, sizeof(line), &pos, "LOGICAL=1280X720 FB=");
    nx_append_ulong(line, sizeof(line), &pos, (unsigned long)d->fb.width);
    nx_append(line, sizeof(line), &pos, "X");
    nx_append_ulong(line, sizeof(line), &pos, (unsigned long)d->fb.height);
    nx_append(line, sizeof(line), &pos, " BPP=");
    nx_append_ulong(line, sizeof(line), &pos, (unsigned long)d->fb.bpp);
    ui_text(d, x + 22, y + 184, 2, t->muted, line);

    pos = 0;
    nx_append(line, sizeof(line), &pos, "FRAME=");
    nx_append_ulong(line, sizeof(line), &pos, d->frame);
    nx_append(line, sizeof(line), &pos, " THEME=");
    nx_append(line, sizeof(line), &pos, t->name);
    nx_append(line, sizeof(line), &pos, " LAST=");
    nx_append(line, sizeof(line), &pos, d->last);
    ui_text(d, x + 22, y + 216, 2, t->muted, line);

    ui_text(d, x + 22, y + 268, 2, t->accent, "COMMAND OK");
    ui_text(d, x + 22, y + 316, 1, t->muted,
            "APPS: WELCOME  FILES  TERMINAL  SETTINGS  ABOUT");
}

static void draw_settings(struct nx_desktop *d, const struct nx_theme *t,
                          int x, int y)
{
    static const char *keys[6] = {
        "DISPLAY", "LOGICAL LAYOUT", "RENDERER", "THEME", "COMPOSITOR",
        "INPUT"
    };
    char display[64];
    nx_ulong pos = 0;
    int i;

    pos = 0;
    nx_append_ulong(display, sizeof(display), &pos,
                    (unsigned long)d->fb.width);
    nx_append(display, sizeof(display), &pos, "X");
    nx_append_ulong(display, sizeof(display), &pos,
                    (unsigned long)d->fb.height);
    nx_append(display, sizeof(display), &pos, " @ ");
    nx_append_ulong(display, sizeof(display), &pos,
                    (unsigned long)d->fb.bpp);
    nx_append(display, sizeof(display), &pos, " BPP");

    ui_text(d, x, y, 3, t->text, "SETTINGS");
    ui_rect(d, x, y + 34, 96, 4, t->accent);
    for (i = 0; i < 6; i++) {
        int row_y = y + 64 + i * 54;
        const char *value;
        switch (i) {
        case 0: value = display; break;
        case 1: value = "1280X720"; break;
        case 2: value = "CPU SOFTWARE BLIT"; break;
        case 3: value = t->name; break;
        case 4: value = "NEXORA-DESKTOP (FREESTANDING)"; break;
        default: value = "SERIAL CONSOLE (LINE COMMANDS)"; break;
        }
        ui_round(d, x, row_y, 890, 44, 10, t->card);
        ui_text(d, x + 20, row_y + 16, 1, t->muted, keys[i]);
        ui_text(d, x + 280, row_y + 16, 2, t->text, value);
    }
    ui_text(d, x, y + 404, 1, t->accent, "PRESS T TO TOGGLE TEAL / VIOLET");
}

static void draw_about(struct nx_desktop *d, const struct nx_theme *t,
                       int x, int y)
{
    ui_text(d, x, y, 3, t->text, "NEXORA OS");
    ui_rect(d, x, y + 34, 96, 4, t->accent);
    ui_text(d, x, y + 54, 2, t->accent, "PHASE 5 - DESKTOP EXPERIENCE");
    ui_text(d, x, y + 92, 2, t->text, d->kernel);
    ui_text(d, x, y + 142, 2, t->muted, "INIT: NEXORA-INIT (PID 1, OWN SYSTEM MANAGER)");
    ui_text(d, x, y + 178, 2, t->muted, "USERSPACE: FREESTANDING, NO LIBC, RAW SYSCALLS");
    ui_text(d, x, y + 214, 2, t->muted, "SECURITY: SIGNED BOOT, ARGON2ID, SANDBOX, SIGNED UPDATES");
    ui_text(d, x, y + 250, 2, t->muted, "NETWORK: DEFAULT-DENY (INHERITED SECCOMP-BPF)");
    ui_text(d, x, y + 300, 1, t->muted, "LICENSE: APACHE-2.0  |  NO TELEMETRY  |  NO CUSTOM CRYPTO");
    ui_text(d, x, y + 334, 1, t->muted,
            "CREDITS: LINUX KERNEL, PHC ARGON2, TWEETNACL (SEE DOCS/PROVENANCE.MD)");
}

static void draw_window(struct nx_desktop *d, const struct nx_theme *t)
{
    int wx = 150;
    int wy = 82;
    int ww = 980;
    int wh = 508;
    int content_y = wy + 86;

    ui_round(d, wx + 6, wy + 8, ww, wh, 20, NX_RGB(0x03, 0x0A, 0x12));
    ui_round(d, wx, wy, ww, wh, 20, t->card);
    ui_outline(d, wx, wy, ww, wh, 20, 1, t->border);
    ui_rect(d, wx + 1, wy + 1, ww - 2, 44, t->card_alt);
    ui_round(d, wx + 18, wy + 14, 16, 16, 8, t->accent);
    ui_text(d, wx + 46, wy + 17, 2, t->text, window_title(d->app));
    ui_text(d, wx + ww - 126, wy + 20, 1, t->muted, "NEXORA APP");
    ui_rect(d, wx + 1, wy + 44, ww - 2, 1, t->border);

    switch (d->app) {
    case APP_WELCOME:
        draw_welcome(d, t, wx + 40, content_y);
        break;
    case APP_FILES:
        draw_files(d, t, wx + 40, content_y);
        break;
    case APP_TERMINAL:
        draw_terminal(d, t, wx + 40, content_y);
        break;
    case APP_SETTINGS:
        draw_settings(d, t, wx + 40, content_y);
        break;
    case APP_ABOUT:
        draw_about(d, t, wx + 40, content_y);
        break;
    default:
        break;
    }
}

static void draw_empty_state(struct nx_desktop *d, const struct nx_theme *t)
{
    int cx = LOGICAL_W / 2;
    int y = 270;

    ui_text_center(d, 0, y, LOGICAL_W, 4, t->text, "NEXORA DESKTOP");
    ui_rect(d, cx - 60, y + 52, 120, 4, t->accent);
    ui_text_center(d, 0, y + 82, LOGICAL_W, 2, t->muted,
                   "NO WINDOW OPEN - PRESS 1 TO 5 TO LAUNCH AN APP");
    ui_text_center(d, 0, y + 120, LOGICAL_W, 1, t->muted,
                   "WELCOME  /  FILES  /  TERMINAL  /  SETTINGS  /  ABOUT");
}

static void draw_status_line(struct nx_desktop *d, const struct nx_theme *t)
{
    char line[128];
    nx_ulong pos = 0;

    ui_round(d, 150, LOGICAL_H - 136, 980, 26, 12, t->panel);
    pos = 0;
    nx_append(line, sizeof(line), &pos, "LAST: ");
    nx_append(line, sizeof(line), &pos, d->last[0] ? d->last : "INITIAL RENDER");
    ui_round(d, 158, LOGICAL_H - 130, 8, 8, 4, t->accent);
    nx_append(line, sizeof(line), &pos, "");
    ui_text(d, 174, LOGICAL_H - 128, 1, t->muted, line);
    ui_text(d, 760, LOGICAL_H - 128, 1, t->accent,
            "STATUS: READY  |  NO NETWORK  |  SOFTWARE RENDER");
}

static void render_frame(struct nx_desktop *d)
{
    const struct nx_theme *t = &themes[d->theme];
    int cw = LOGICAL_W;
    int ch = LOGICAL_H;

    nx_gfx_fill(&d->fb, NX_RGB(0x02, 0x06, 0x0C));
    if (d->fb.width < cw)
        cw = d->fb.width;
    if (d->fb.height < ch)
        ch = d->fb.height;
    (void)cw;
    (void)ch;

    nx_gfx_gradient(&d->fb, d->ox, d->oy, LOGICAL_W, LOGICAL_H,
                    t->bg_top, t->bg_bottom);

    /* Subtle decorative rings in the wallpaper. */
    nx_gfx_ring(&d->fb, d->ox + 1110, d->oy + 520, 210, 2, t->border);
    nx_gfx_ring(&d->fb, d->ox + 1110, d->oy + 520, 150, 2, t->border);
    nx_gfx_ring(&d->fb, d->ox + 80, d->oy + 600, 120, 2, t->border);

    draw_panel(d, t);
    if (d->app == APP_NONE)
        draw_empty_state(d, t);
    else
        draw_window(d, t);
    draw_status_line(d, t);
    draw_dock(d, t);
    nx_gfx_heartbeat(&d->fb);
}

static void set_last(struct nx_desktop *d, const char *text)
{
    (void)nx_strlcpy(d->last, text, sizeof(d->last));
}

static int command_app(const char *cmd)
{
    if (nx_strcmp(cmd, "1") == 0 || nx_strcmp(cmd, "welcome") == 0)
        return APP_WELCOME;
    if (nx_strcmp(cmd, "2") == 0 || nx_strcmp(cmd, "files") == 0)
        return APP_FILES;
    if (nx_strcmp(cmd, "3") == 0 || nx_strcmp(cmd, "terminal") == 0)
        return APP_TERMINAL;
    if (nx_strcmp(cmd, "4") == 0 || nx_strcmp(cmd, "settings") == 0)
        return APP_SETTINGS;
    if (nx_strcmp(cmd, "5") == 0 || nx_strcmp(cmd, "about") == 0)
        return APP_ABOUT;
    return -1;
}

static void log_ready(struct nx_desktop *d, long render_ms)
{
    char line[320];
    nx_ulong pos = 0;
    const struct nx_theme *t = &themes[d->theme];

    nx_append(line, sizeof(line), &pos, "NEXORA-DESKTOP: compositor ready");
    append_kv_num(line, sizeof(line), &pos, "width", (unsigned long)d->fb.width);
    append_kv_num(line, sizeof(line), &pos, "height", (unsigned long)d->fb.height);
    append_kv_num(line, sizeof(line), &pos, "bpp", (unsigned long)d->fb.bpp);
    nx_append(line, sizeof(line), &pos, " logical=1280x720");
    append_kv_num(line, sizeof(line), &pos, "uid", (unsigned long)d->uid);
    append_kv(line, sizeof(line), &pos, "app", app_name(d->app));
    append_kv(line, sizeof(line), &pos, "theme", t->name);
    append_kv_num(line, sizeof(line), &pos, "frame", d->frame);
    append_kv_num(line, sizeof(line), &pos, "render_ms", (unsigned long)render_ms);
    nx_append(line, sizeof(line), &pos, "\n");
    log_line(line);
}

static void log_draw(struct nx_desktop *d, long render_ms)
{
    char line[256];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, "NEXORA-DESKTOP: draw");
    append_kv_num(line, sizeof(line), &pos, "frame", d->frame);
    append_kv(line, sizeof(line), &pos, "app", app_name(d->app));
    append_kv(line, sizeof(line), &pos, "theme", themes[d->theme].name);
    append_kv_num(line, sizeof(line), &pos, "render_ms", (unsigned long)render_ms);
    append_kv(line, sizeof(line), &pos, "last", d->last);
    nx_append(line, sizeof(line), &pos, "\n");
    log_line(line);
}

static long meminfo_kb(const char *key)
{
    char buf[4096];
    nx_ulong len;
    nx_ulong klen = nx_strlen(key);
    char *p;

    len = nx_read_file("/proc/meminfo", buf, sizeof(buf) - 1);
    if (len == 0)
        return -1;
    buf[len] = '\0';
    p = buf;
    while (*p != '\0') {
        char *line = p;
        nx_ulong i;
        int match = 1;

        while (*p != '\0' && *p != '\n')
            p++;
        if (*p == '\n')
            *p++ = '\0';
        for (i = 0; i < klen; i++) {
            if (line[i] != key[i]) {
                match = 0;
                break;
            }
        }
        if (!match || line[klen] != ':')
            continue;
        {
            char *q = line + klen + 1;
            unsigned long value = 0;
            int any = 0;

            while (*q == ' ' || *q == '\t')
                q++;
            while (*q >= '0' && *q <= '9') {
                value = value * 10UL + (unsigned long)(*q - '0');
                q++;
                any = 1;
            }
            if (any)
                return (long)value;
        }
    }
    return -1;
}

static void log_memory(void)
{
    long total = meminfo_kb("MemTotal");
    long avail = meminfo_kb("MemAvailable");
    unsigned long t = total > 0 ? (unsigned long)total : 0;
    unsigned long a = avail > 0 ? (unsigned long)avail : 0;
    unsigned long used = (t > a && a > 0) ? t - a : 0;
    char line[192];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, "NEXORA-DESKTOP: memory mem_total_kb=");
    nx_append_ulong(line, sizeof(line), &pos, t);
    nx_append(line, sizeof(line), &pos, " mem_available_kb=");
    nx_append_ulong(line, sizeof(line), &pos, a);
    nx_append(line, sizeof(line), &pos, " used_kb=");
    nx_append_ulong(line, sizeof(line), &pos, used);
    nx_append(line, sizeof(line), &pos, "\n");
    log_line(line);
}

__attribute__((noreturn)) void desktop_main(void)
{
    struct nx_desktop d;
    struct nx_utsname uts;
    char cmdline[64];
    long render_ms;
    int first = 1;

    memset(&d, 0, sizeof(d));
    d.app = APP_WELCOME;
    d.theme = 0;
    d.uid = nx_getuid();
    d.frame = 0;
    (void)nx_strlcpy(d.last, "BOOT", sizeof(d.last));
    if (nx_syscall1(NX_SYS_uname, (long)&uts) == 0) {
        nx_ulong pos = 0;
        nx_append(d.kernel, sizeof(d.kernel), &pos, "KERNEL: LINUX ");
        nx_append(d.kernel, sizeof(d.kernel), &pos, uts.release);
    } else {
        (void)nx_strlcpy(d.kernel, "KERNEL: LINUX", sizeof(d.kernel));
    }

    /* The login session passes the privileged framebuffer file description
     * as fd 3 after dropping to the user uid. When launched manually by root
     * from the shell, fall back to opening /dev/fb0 directly. */
    if (nx_gfx_open_fd(&d.fb, 3) != 0 &&
        nx_gfx_open(&d.fb, "/dev/fb0") != 0) {
        log_line("NEXORA-DESKTOP: error: cannot open framebuffer (fd 3 or /dev/fb0)\n");
        (void)nx_syscall1(NX_SYS_exit, 1);
        for (;;)
            ;
    }
    d.ox = (d.fb.width - LOGICAL_W) / 2;
    d.oy = (d.fb.height - LOGICAL_H) / 2;

    for (;;) {
        int eof = 0;
        long len;

        render_ms = now_ms();
        d.frame++;
        render_frame(&d);
        render_ms = now_ms() - render_ms;
        if (first) {
            log_ready(&d, render_ms);
            log_memory();
            first = 0;
        } else {
            log_draw(&d, render_ms);
        }

        len = nx_read_line(0, cmdline, sizeof(cmdline), &eof);
        if (len <= 0) {
            if (eof)
                nx_sleep_ms(50);
            continue;
        }
        if (cmdline[0] == '\0')
            continue;

        if (nx_strcmp(cmdline, "q") == 0 || nx_strcmp(cmdline, "quit") == 0 ||
            nx_strcmp(cmdline, "exit") == 0) {
            char line[128];
            nx_ulong pos = 0;
            nx_append(line, sizeof(line), &pos, "NEXORA-DESKTOP: exit");
            append_kv_num(line, sizeof(line), &pos, "frames", d.frame);
            append_kv(line, sizeof(line), &pos, "app", app_name(d.app));
            append_kv(line, sizeof(line), &pos, "theme", themes[d.theme].name);
            nx_append(line, sizeof(line), &pos, "\n");
            log_line(line);
            break;
        } else if (nx_strcmp(cmdline, "0") == 0 ||
                   nx_strcmp(cmdline, "close") == 0) {
            d.app = APP_NONE;
            set_last(&d, "CLOSE WINDOW");
        } else if (nx_strcmp(cmdline, "t") == 0 ||
                   nx_strcmp(cmdline, "theme") == 0) {
            d.theme = d.theme ? 0 : 1;
            set_last(&d, d.theme ? "THEME -> VIOLET" : "THEME -> TEAL");
        } else {
            int app = command_app(cmdline);
            if (app > 0) {
                static const char *names[6] = {
                    "", "OPEN WELCOME", "OPEN FILES", "OPEN TERMINAL",
                    "OPEN SETTINGS", "OPEN ABOUT"
                };
                d.app = app;
                set_last(&d, names[app]);
            } else {
                char msg[64];
                nx_ulong pos = 0;
                nx_append(msg, sizeof(msg), &pos, "UNKNOWN COMMAND: ");
                nx_append(msg, sizeof(msg), &pos, cmdline);
                set_last(&d, msg);
            }
        }
    }

    nx_gfx_close(&d.fb);
    (void)nx_syscall1(NX_SYS_exit, 0);
    for (;;)
        ;
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "and $-16, %%rsp\n"
        "call desktop_main\n"
        "1: jmp 1b\n"
        :
        :
        : "memory");
}
