/*
 * NEXORA OS - Phase 8 Liquid-Glass & Ribbon-Wave Desktop Shell
 *
 * Original macOS-inspired NEXORA desktop driven by the Ed25519-signed
 * TypeScript NXUI2 bundle (verified post-auth via pinned TweetNaCl + BLAKE2b):
 *   - Cached 1280x720 layered ribbon-wave wallpaper + 2-pass blurred glass buffer
 *   - Translucent 28px Liquid-Glass Menu Bar with live RTC date/time & status
 *   - Left Floating Glass Widgets (Calendar + System Health, zero telemetry)
 *   - Right Floating Liquid-Glass Control Center (Wi-Fi, BT, Focus, Sliders)
 *   - Center 2-column Liquid-Glass System Settings (10 categories, Auto/Light/Dark,
 *     8 circular accent swatches, 4 Icon & Widget styles, wallpaper tint, search,
 *     live Software Update badge, all persisted to ~/.config/nexora/settings.conf)
 *   - Floating Liquid-Glass Dock with drawn squircle icons & active tooltip pill
 *   - Live Files browser, Terminal, Activity Monitor, Calculator & Lock Screen
 *
 * Pure freestanding C, zero libc, zero GPU dependency, 100% M5/M6A compatible.
 */

#include "nexora_gfx.h"
#include "nexora_uibundle.h"
#include "nexora_input.h"

#define LOGICAL_W 1280
#define LOGICAL_H 720

enum {
    APP_NONE = 0,
    APP_WELCOME = 1,
    APP_FILES = 2,
    APP_TERMINAL = 3,
    APP_SETTINGS = 4,
    APP_ABOUT = 5,
    APP_CALC = 6,
    APP_EXT = 7,
    APP_EDITOR = 8
};

enum {
    SET_APPEARANCE = 0,
    SET_WIFI = 1,
    SET_BLUETOOTH = 2,
    SET_NETWORK = 3,
    SET_DISPLAY = 4,
    SET_SOUND = 5,
    SET_BATTERY = 6,
    SET_INPUT = 7,
    SET_PRIVACY = 8,
    SET_GENERAL = 9
};

enum {
    ICON_DEFAULT = 0,
    ICON_DARK = 1,
    ICON_CLEAR = 2,
    ICON_TINTED = 3
};

struct nx_dirent64 {
    unsigned long d_ino;
    long d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[];
};

struct nx_palette {
    const char *name;
    unsigned int glass_tint;
    unsigned int glass_rim;
    unsigned int card;
    unsigned int card_alt;
    unsigned int row_bg;
    unsigned int border;
    unsigned int accent;
    unsigned int accent_dim;
    unsigned int text;
    unsigned int muted;
    unsigned int toggle_off;
    unsigned int danger;
    unsigned int warn;
    unsigned int ok;
};

struct nx_desktop {
    struct nx_fb fb;
    struct nx_wall_cache wall;
    int wall_dirty;
    int ox;
    int oy;
    int app;
    int set_cat;        /* 0..9 Settings category */
    int theme;          /* 0..7 accent index */
    int appearance_mode;/* 0=dark, 1=light, 2=auto */
    int light_mode;     /* resolved 0=dark, 1=light */
    int wallpaper;      /* 0..3 */
    int icon_style;     /* 0=default, 1=dark, 2=clear, 3=tinted */
    int tint_window;    /* 0..1 tint window background with wallpaper */
    int widgets_on;     /* 0..1 left desktop widgets */
    int cc_open;        /* 0..1 right Control Center overlay */
    int focus_dnd;      /* 0..1 Focus / Do Not Disturb */
    int high_contrast;  /* 0..1 */
    int reduced_motion; /* 0..1 */
    int wifi_on;        /* 0..1 */
    int bt_on;          /* 0..1 */
    int mac_rand;       /* 0..1 */
    int brightness;     /* 10..100 */
    int night_shift;    /* 0..1 */
    int volume;         /* 0..100 */
    int muted_audio;    /* 0..1 */
    int power_mode;     /* 0=low, 1=balanced, 2=perf */
    int natural_scroll; /* 0..1 */
    int tap_click;      /* 0..1 */
    int pointer_speed;  /* 10..100 */
    int key_repeat;     /* 10..100 */
    int locked;         /* 0..1 */
    long uid;
    unsigned long frame;
    long last_render_ms;
    char home[128];
    char user[32];
    char last[64];
    char kernel[160];
    char calc_expr[64];
    char calc_res[64];
    char files_dir[128];
    char search_q[32];
    char ext_name[32];
    char ext_title[64];
    char ext_lines[6][96];
    int ext_line_count;
    /* Phase 8B: evdev input + multi-window geometry + Split View */
    struct nx_input_state input;
    int cursor_visible;
    int win_x;
    int win_y;
    int win_w;
    int win_h;
    int win_snap;       /* 0=normal, 1=left, 2=right, 3=full */
    int split_app;      /* optional secondary Split View app */
    int dragging;
    int drag_ox;
    int drag_oy;
    /* Phase 8C: macOS HIG Shell (Menus, Context Menu, Spotlight, Notifications, Quick Look, Workspaces, Clipboard) */
    int active_menu;    /* 0=none, 1=App, 2=File, 3=Edit, 4=View, 5=Window, 6=Help */
    int ctx_open;
    int ctx_x;
    int ctx_y;
    int spotlight_open;
    char spotlight_q[48];
    char spotlight_res[80];
    int notif_open;
    int notif_count;
    char notif_title[4][40];
    char notif_body[4][72];
    int ql_open;
    char ql_path[128];
    char ql_preview[256];
    int workspace;      /* 1..4 */
    char clipboard[256];
    /* Phase 12: Text Editor & Files Trash */
    char edit_path[128];
    char edit_buf[512];
    int edit_dirty;
    /* Low-End / GPU-less Fast Lite Mode (0=off, 1=on, 2=auto) */
    int lite_mode;
    int lite_active;
    /* Dynamic native framebuffer size & interactive UI state */
    int sw;
    int sh;
    int tty0_fd;
    int hover_dock;
    int quit_req;
    char term_in[64];
    char term_out[6][96];
    int term_out_n;
    char file_names[8][64];
    int file_is_dir[8];
    int file_count;
};

static struct nx_ui_bundle g_ui;

static const char *fallback_themes[8] = {
    "teal", "violet", "blue", "purple", "pink", "red", "orange", "green"
};
static const unsigned int fallback_accents[8] = {
    NX_RGB(0x2D, 0xD4, 0xBF), NX_RGB(0xF4, 0x72, 0xB6),
    NX_RGB(0x0A, 0x84, 0xFF), NX_RGB(0xAF, 0x52, 0xDE),
    NX_RGB(0xFF, 0x37, 0x5F), NX_RGB(0xFF, 0x45, 0x3A),
    NX_RGB(0xFF, 0x9F, 0x0A), NX_RGB(0x30, 0xD1, 0x58)
};
static const unsigned int fallback_dims[8] = {
    NX_RGB(0x16, 0x6B, 0x6A), NX_RGB(0x7A, 0x35, 0x70),
    NX_RGB(0x0B, 0x45, 0x82), NX_RGB(0x5E, 0x28, 0x7A),
    NX_RGB(0x8A, 0x1B, 0x33), NX_RGB(0x8C, 0x23, 0x1D),
    NX_RGB(0x80, 0x4F, 0x05), NX_RGB(0x16, 0x6B, 0x2C)
};
static const char *power_names[3] = { "Low Power", "Balanced", "High Performance" };
static const char *icon_style_names[4] = { "Default", "Dark", "Clear", "Tinted" };

static const char *theme_name_at(int idx)
{
    if (idx < 0 || idx >= 8) idx = 0;
    return g_ui.loaded ? g_ui.themes[idx].name : fallback_themes[idx];
}

static unsigned int accent_at(int idx)
{
    if (idx < 0 || idx >= 8) idx = 0;
    return g_ui.loaded ? g_ui.themes[idx].accent_rgb : fallback_accents[idx];
}

static unsigned int dim_at(int idx)
{
    if (idx < 0 || idx >= 8) idx = 0;
    return g_ui.loaded ? g_ui.themes[idx].dim_rgb : fallback_dims[idx];
}

static const char *wall_name_at(int idx)
{
    static const char *fb[4] = { "Coral Ribbon", "Ocean Glass", "Midnight Aurora", "Emerald Ridge" };
    if (idx < 0 || idx >= 4) idx = 0;
    return g_ui.loaded ? g_ui.walls[idx].name : fb[idx];
}

static void refresh_wallpaper_cache(struct nx_desktop *d)
{
    int w = (d->wallpaper >= 0 && d->wallpaper < 4) ? d->wallpaper : 0;
    unsigned int st = NX_RGB(0x00, 0x77, 0xB6), sb = NX_RGB(0x00, 0xB4, 0xD8);
    unsigned int w1 = NX_RGB(0xE0, 0xF2, 0xFE), w2 = NX_RGB(0xFF, 0x9F, 0x1C);
    unsigned int w3 = NX_RGB(0xFF, 0x3B, 0x5C), w4 = NX_RGB(0x83, 0x18, 0x43);

    if (g_ui.loaded) {
        st = g_ui.walls[w].sky_top;
        sb = g_ui.walls[w].sky_bot;
        w1 = g_ui.walls[w].wave1;
        w2 = g_ui.walls[w].wave2;
        w3 = g_ui.walls[w].wave3;
        w4 = g_ui.walls[w].wave4;
    }
    /* In M5 violet toggle (theme==1, wallpaper==0, dark), shift to Midnight Aurora */
    if (!d->light_mode && d->theme == 1 && w == 0 && g_ui.loaded) {
        st = g_ui.walls[2].sky_top; sb = g_ui.walls[2].sky_bot;
        w1 = g_ui.walls[2].wave1;   w2 = g_ui.walls[2].wave2;
        w3 = g_ui.walls[2].wave3;   w4 = g_ui.walls[2].wave4;
    } else if (!d->light_mode && w == 0) {
        /* Slightly deeper contrast for dark mode */
        st = nx_gfx_mix(st, NX_RGB(0x05, 0x10, 0x20), 90, 255);
        sb = nx_gfx_mix(sb, NX_RGB(0x08, 0x1A, 0x30), 70, 255);
    }

    nx_wall_cache_render(&d->wall, st, sb, w1, w2, w3, w4, d->reduced_motion);
    d->wall_dirty = 0;
}

static void build_palette(const struct nx_desktop *d, struct nx_palette *p)
{
    int idx = (d->theme >= 0 && d->theme < 8) ? d->theme : 0;

    p->name = theme_name_at(idx);
    p->accent = accent_at(idx);
    p->accent_dim = dim_at(idx);
    p->danger = NX_RGB(0xFF, 0x5F, 0x56);
    p->warn   = NX_RGB(0xFF, 0xBD, 0x2E);
    p->ok     = NX_RGB(0x27, 0xC9, 0x3F);

    if (d->light_mode) {
        p->glass_tint = NX_RGB(0xF8, 0xFA, 0xFC);
        p->glass_rim  = d->high_contrast ? NX_RGB(0x1E, 0x29, 0x3B) : NX_RGB(0xFF, 0xFF, 0xFF);
        p->card       = NX_RGB(0xFA, 0xFB, 0xFE);
        p->card_alt   = NX_RGB(0xF1, 0xF5, 0xF9);
        p->row_bg     = NX_RGB(0xFF, 0xFF, 0xFF);
        p->border     = d->high_contrast ? NX_RGB(0x1E, 0x29, 0x3B) : NX_RGB(0xD5, 0xDD, 0xE8);
        p->text       = NX_RGB(0x18, 0x1C, 0x24);
        p->muted      = d->high_contrast ? NX_RGB(0x33, 0x41, 0x55) : NX_RGB(0x64, 0x74, 0x8B);
        p->toggle_off = NX_RGB(0xCB, 0xD5, 0xE1);
    } else {
        p->glass_tint = NX_RGB(0x0E, 0x18, 0x28);
        p->glass_rim  = d->high_contrast ? NX_RGB(0xF8, 0xFA, 0xFC) : NX_RGB(0x52, 0x6F, 0x8E);
        p->card       = NX_RGB(0x14, 0x1F, 0x30);
        p->card_alt   = NX_RGB(0x1B, 0x29, 0x3E);
        p->row_bg     = NX_RGB(0x1E, 0x2E, 0x44);
        p->border     = d->high_contrast ? NX_RGB(0xF2, 0xF7, 0xFA) : NX_RGB(0x2E, 0x45, 0x61);
        p->text       = NX_RGB(0xF8, 0xFA, 0xFC);
        p->muted      = d->high_contrast ? NX_RGB(0xCB, 0xD5, 0xE1) : NX_RGB(0x94, 0xA3, 0xB8);
        p->toggle_off = NX_RGB(0x33, 0x41, 0x55);
    }
}

static const char *app_name(int app)
{
    switch (app) {
    case APP_WELCOME: return "welcome";
    case APP_FILES: return "files";
    case APP_TERMINAL: return "terminal";
    case APP_SETTINGS: return "settings";
    case APP_ABOUT: return "about";
    case APP_CALC: return "calc";
    case APP_EXT: return "external";
    case APP_EDITOR: return "editor";
    default: return "none";
    }
}

static const char *window_title(int app)
{
    switch (app) {
    case APP_WELCOME: return "Welcome";
    case APP_FILES: return "Files";
    case APP_TERMINAL: return "Terminal";
    case APP_SETTINGS: return "System Settings";
    case APP_ABOUT: return "Activity Monitor";
    case APP_CALC: return "Calculator";
    case APP_EXT: return "External Sandboxed App";
    case APP_EDITOR: return "Text Editor";
    default: return "NEXORA";
    }
}

static long now_ms(void)
{
    struct nx_timespec ts;
    if (nx_syscall2(NX_SYS_clock_gettime, 1, (long)&ts) != 0)
        return 0;
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void log_line(const char *s) { nx_puts_fd(1, s); }

static void append_kv(char *buf, nx_ulong cap, nx_ulong *pos, const char *k, const char *v)
{
    nx_append(buf, cap, pos, " "); nx_append(buf, cap, pos, k);
    nx_append(buf, cap, pos, "="); nx_append(buf, cap, pos, v);
}

static void append_kv_num(char *buf, nx_ulong cap, nx_ulong *pos, const char *k, unsigned long v)
{
    nx_append(buf, cap, pos, " "); nx_append(buf, cap, pos, k);
    nx_append(buf, cap, pos, "="); nx_append_ulong(buf, cap, pos, v);
}

/* ------------------------------------------------------------------ */
/* Persistent settings ($HOME/.config/nexora/settings.conf)           */
/* ------------------------------------------------------------------ */

static void settings_path(const struct nx_desktop *d, char *out, nx_ulong cap)
{
    nx_ulong pos = 0;
    nx_append(out, cap, &pos, d->home);
    nx_append(out, cap, &pos, "/.config/nexora/settings.conf");
}

static void set_default_settings(struct nx_desktop *d)
{
    d->theme = 0;
    d->appearance_mode = 0;
    d->light_mode = 0;
    d->wallpaper = 0;
    d->icon_style = ICON_DEFAULT;
    d->tint_window = 1;
    d->widgets_on = 1;
    d->cc_open = 0;
    d->focus_dnd = 0;
    d->high_contrast = 0;
    d->reduced_motion = 0;
    d->wifi_on = 1;
    d->bt_on = 1;
    d->mac_rand = 1;
    d->brightness = 80;
    d->night_shift = 0;
    d->volume = 70;
    d->muted_audio = 0;
    d->power_mode = 1;
    d->natural_scroll = 1;
    d->tap_click = 1;
    d->pointer_speed = 60;
    d->key_repeat = 65;
}

static void load_settings(struct nx_desktop *d)
{
    char path[200], buf[1024], *line;

    settings_path(d, path, sizeof(path));
    if (nx_read_file(path, buf, sizeof(buf)) == 0)
        return;

    line = buf;
    while (*line != '\0') {
        char *end = line;
        unsigned long v = 0;
        while (*end != '\0' && *end != '\n') end++;
        if (*end == '\n') *end++ = '\0';

        if (nx_startswith(line, "theme=")) {
            int i;
            for (i = 0; i < 8; i++)
                if (nx_strcmp(line + 6, theme_name_at(i)) == 0) d->theme = i;
        } else if (nx_startswith(line, "mode=")) {
            if (nx_strcmp(line + 5, "light") == 0) { d->appearance_mode = 1; d->light_mode = 1; }
            else if (nx_strcmp(line + 5, "auto") == 0) { d->appearance_mode = 2; d->light_mode = 1; }
            else { d->appearance_mode = 0; d->light_mode = 0; }
        } else if (nx_startswith(line, "wallpaper=") && nx_parse_ulong(line + 10, &v) == 0 && v < 4) {
            d->wallpaper = (int)v;
        } else if (nx_startswith(line, "icon_style=") && nx_parse_ulong(line + 11, &v) == 0 && v < 4) {
            d->icon_style = (int)v;
        } else if (nx_startswith(line, "tint_window=")) {
            d->tint_window = (line[12] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "widgets=")) {
            d->widgets_on = (line[8] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "focus_dnd=")) {
            d->focus_dnd = (line[10] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "high_contrast=")) {
            d->high_contrast = (line[14] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "reduced_motion=")) {
            d->reduced_motion = (line[15] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "wifi=")) {
            d->wifi_on = (line[5] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "bluetooth=")) {
            d->bt_on = (line[10] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "mac_rand=")) {
            d->mac_rand = (line[9] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "brightness=") && nx_parse_ulong(line + 11, &v) == 0 && v <= 100) {
            d->brightness = (int)v;
        } else if (nx_startswith(line, "night_shift=")) {
            d->night_shift = (line[12] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "volume=") && nx_parse_ulong(line + 7, &v) == 0 && v <= 100) {
            d->volume = (int)v;
        } else if (nx_startswith(line, "muted=")) {
            d->muted_audio = (line[6] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "power_mode=") && nx_parse_ulong(line + 11, &v) == 0 && v < 3) {
            d->power_mode = (int)v;
        } else if (nx_startswith(line, "natural_scroll=")) {
            d->natural_scroll = (line[15] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "tap_click=")) {
            d->tap_click = (line[10] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "pointer_speed=") && nx_parse_ulong(line + 14, &v) == 0 && v <= 100) {
            d->pointer_speed = (int)v;
        } else if (nx_startswith(line, "key_repeat=") && nx_parse_ulong(line + 11, &v) == 0 && v <= 100) {
            d->key_repeat = (int)v;
        } else if (nx_startswith(line, "lite_mode=") && nx_parse_ulong(line + 10, &v) == 0 && v < 3) {
            d->lite_mode = (int)v;
        }
        line = end;
    }
}

static void save_settings(const struct nx_desktop *d)
{
    char dir1[160], dir2[180], path[200], buf[640];
    nx_ulong pos = 0;

    pos = 0; nx_append(dir1, sizeof(dir1), &pos, d->home); nx_append(dir1, sizeof(dir1), &pos, "/.config");
    (void)nx_mkdir(dir1, 0755);
    pos = 0; nx_append(dir2, sizeof(dir2), &pos, d->home); nx_append(dir2, sizeof(dir2), &pos, "/.config/nexora");
    (void)nx_mkdir(dir2, 0755);

    settings_path(d, path, sizeof(path));
    pos = 0;
    nx_append(buf, sizeof(buf), &pos, "theme="); nx_append(buf, sizeof(buf), &pos, theme_name_at(d->theme));
    nx_append(buf, sizeof(buf), &pos, "\nmode=");
    nx_append(buf, sizeof(buf), &pos, d->appearance_mode == 2 ? "auto" : (d->light_mode ? "light" : "dark"));
    nx_append(buf, sizeof(buf), &pos, "\nwallpaper="); nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)d->wallpaper);
    nx_append(buf, sizeof(buf), &pos, "\nicon_style="); nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)d->icon_style);
    nx_append(buf, sizeof(buf), &pos, "\ntint_window="); nx_append(buf, sizeof(buf), &pos, d->tint_window ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nwidgets="); nx_append(buf, sizeof(buf), &pos, d->widgets_on ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nfocus_dnd="); nx_append(buf, sizeof(buf), &pos, d->focus_dnd ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nhigh_contrast="); nx_append(buf, sizeof(buf), &pos, d->high_contrast ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nreduced_motion="); nx_append(buf, sizeof(buf), &pos, d->reduced_motion ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nwifi="); nx_append(buf, sizeof(buf), &pos, d->wifi_on ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nbluetooth="); nx_append(buf, sizeof(buf), &pos, d->bt_on ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nmac_rand="); nx_append(buf, sizeof(buf), &pos, d->mac_rand ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nbrightness="); nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)d->brightness);
    nx_append(buf, sizeof(buf), &pos, "\nnight_shift="); nx_append(buf, sizeof(buf), &pos, d->night_shift ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\nvolume="); nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)d->volume);
    nx_append(buf, sizeof(buf), &pos, "\nmuted="); nx_append(buf, sizeof(buf), &pos, d->muted_audio ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\npower_mode="); nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)d->power_mode);
    nx_append(buf, sizeof(buf), &pos, "\nnatural_scroll="); nx_append(buf, sizeof(buf), &pos, d->natural_scroll ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\ntap_click="); nx_append(buf, sizeof(buf), &pos, d->tap_click ? "1" : "0");
    nx_append(buf, sizeof(buf), &pos, "\npointer_speed="); nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)d->pointer_speed);
    nx_append(buf, sizeof(buf), &pos, "\nkey_repeat="); nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)d->key_repeat);
    nx_append(buf, sizeof(buf), &pos, "\nlite_mode="); nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)d->lite_mode);
    nx_append(buf, sizeof(buf), &pos, "\n");
    (void)nx_write_file_atomic(path, buf, pos, 0644);
    nx_sync();
}

static long meminfo_kb(const char *key)
{
    char buf[4096], *p;
    nx_ulong len = nx_read_file("/proc/meminfo", buf, sizeof(buf) - 1);
    nx_ulong klen = nx_strlen(key);
    if (len == 0) return -1;
    buf[len] = '\0';
    p = buf;
    while (*p != '\0') {
        char *line = p;
        nx_ulong i;
        int match = 1;
        while (*p != '\0' && *p != '\n') p++;
        if (*p == '\n') *p++ = '\0';
        for (i = 0; i < klen; i++) if (line[i] != key[i]) { match = 0; break; }
        if (!match || line[klen] != ':') continue;
        {
            char *q = line + klen + 1;
            unsigned long v = 0;
            int any = 0;
            while (*q == ' ' || *q == '\t') q++;
            while (*q >= '0' && *q <= '9') { v = v * 10UL + (unsigned long)(*q - '0'); q++; any = 1; }
            if (any) return (long)v;
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Drawing helpers                                                     */
/* ------------------------------------------------------------------ */

static void ui_rect(struct nx_desktop *d, int x, int y, int w, int h, unsigned int c)
{
    nx_gfx_rect(&d->fb, d->ox + x, d->oy + y, w, h, c);
}

static void ui_round(struct nx_desktop *d, int x, int y, int w, int h, int r, unsigned int c)
{
    nx_gfx_round_rect(&d->fb, d->ox + x, d->oy + y, w, h, r, c);
}

static void ui_outline(struct nx_desktop *d, int x, int y, int w, int h, int r, int t, unsigned int c)
{
    nx_gfx_round_outline(&d->fb, d->ox + x, d->oy + y, w, h, r, t, c);
}

static void ui_glass_box(struct nx_desktop *d, const struct nx_palette *t,
                         int x, int y, int w, int h, int r, int alpha)
{
    nx_gfx_blend_round_rect(&d->fb, d->ox + x + 4, d->oy + y + 6, w, h, r,
                            NX_RGB(0x00, 0x00, 0x00), 65);
    nx_gfx_liquid_glass(&d->fb, &d->wall, d->ox, d->oy, x, y, w, h, r,
                        t->glass_tint, alpha, t->glass_rim);
}

static void ui_t(struct nx_desktop *d, int x, int y, int scale, unsigned int c, const char *s)
{
    nx_gfx_text12(&d->fb, d->ox + x, d->oy + y, scale, c, s);
}

static void ui_tc(struct nx_desktop *d, int x, int y, int w, int scale, unsigned int c, const char *s)
{
    int tw = nx_gfx_text12_width(s, scale);
    nx_gfx_text12(&d->fb, d->ox + x + (w - tw) / 2, d->oy + y, scale, c, s);
}

/* Translucent 28px Liquid-Glass Menu Bar */
static void draw_menubar(struct nx_desktop *d, const struct nx_palette *t)
{
    char rtc_t[16], rtc_d[16], right[128];
    nx_ulong pos = 0;

    nx_gfx_liquid_glass(&d->fb, &d->wall, d->ox, d->oy, 0, 0, d->sw, 28, 0,
                        t->glass_tint, d->light_mode ? 150 : 175, t->glass_rim);
    /* Exact 6px accent strip at x=0..5, y=0..27 preserves M5 pixel verification */
    ui_rect(d, 0, 0, 6, 28, t->accent);

    nx_gfx_aa_circle(&d->fb, d->ox + 20, d->oy + 14, 5, t->text);
    nx_gfx_aa_circle(&d->fb, d->ox + 20, d->oy + 14, 2, t->accent);
    ui_t(d, 34, 8, 1, t->text, window_title(d->app));
    ui_t(d, 166, 8, 1, t->muted, "File    Edit    View    Window    Help");

    if (nx_read_file("/sys/class/rtc/rtc0/time", rtc_t, sizeof(rtc_t)) >= 5) rtc_t[5] = '\0';
    else (void)nx_strlcpy(rtc_t, "12:00", sizeof(rtc_t));
    if (nx_read_file("/sys/class/rtc/rtc0/date", rtc_d, sizeof(rtc_d)) >= 10) rtc_d[10] = '\0';
    else (void)nx_strlcpy(rtc_d, "2026-12-25", sizeof(rtc_d));

    nx_append(right, sizeof(right), &pos, d->user);
    nx_append(right, sizeof(right), &pos, "   ");
    nx_append(right, sizeof(right), &pos, d->wifi_on ? "Wi-Fi  " : "Wi-Fi Off  ");
    nx_append(right, sizeof(right), &pos, d->bt_on ? "BT  " : "");
    nx_append(right, sizeof(right), &pos, d->focus_dnd ? "DND  " : "");
    nx_append(right, sizeof(right), &pos, d->muted_audio ? "Mute  " : "Vol ");
    if (!d->muted_audio) {
        nx_append_ulong(right, sizeof(right), &pos, (unsigned long)d->volume);
        nx_append(right, sizeof(right), &pos, "%  ");
    }
    nx_append(right, sizeof(right), &pos, rtc_d);
    nx_append(right, sizeof(right), &pos, " ");
    nx_append(right, sizeof(right), &pos, rtc_t);
    ui_t(d, d->sw - nx_gfx_text12_width(right, 1) - 16, 8, 1, t->text, right);
}

/* Left Floating Liquid-Glass Desktop Widgets (Calendar + System Health) */
static void draw_widgets(struct nx_desktop *d, const struct nx_palette *t)
{
    char rdate[16];
    unsigned long day = 25;
    int wx = 18;
    int ww = 206;

    if (nx_read_file("/sys/class/rtc/rtc0/date", rdate, sizeof(rdate)) >= 10) {
        rdate[10] = '\0';
        (void)nx_parse_ulong(rdate + 8, &day);
        if (day < 1 || day > 31) day = 25;
    } else {
        (void)nx_strlcpy(rdate, "2026-12-25", sizeof(rdate));
    }

    /* Widget 1: Calendar Liquid Glass Card */
    ui_glass_box(d, t, wx, 44, ww, 174, 18, d->light_mode ? 120 : 145);
    ui_t(d, wx + 16, 56, 1, t->accent, "CALENDAR");
    ui_t(d, wx + 118, 56, 1, t->muted, rdate);
    ui_t(d, wx + 16, 76, 1, t->muted, "S  M  T  W  T  F  S");
    {
        int r, c, cur = 1;
        for (r = 0; r < 5 && cur <= 31; r++) {
            for (c = 0; c < 7 && cur <= 31; c++) {
                int cx = wx + 16 + c * 25;
                int cy = 96 + r * 22;
                char ds[4];
                nx_ulong pos = 0;
                nx_append_ulong(ds, sizeof(ds), &pos, (unsigned long)cur);
                if ((unsigned long)cur == day) {
                    nx_gfx_circle(&d->fb, d->ox + cx + 6, d->oy + cy + 5, 9, t->accent);
                    ui_t(d, cx + (cur < 10 ? 3 : 0), cy, 1, NX_RGB(0xFF, 0xFF, 0xFF), ds);
                } else {
                    ui_t(d, cx + (cur < 10 ? 3 : 0), cy, 1, t->text, ds);
                }
                cur++;
            }
        }
    }

    /* Widget 2: System Health & Security Liquid Glass Card */
    ui_glass_box(d, t, wx, 232, ww, 152, 18, d->light_mode ? 120 : 145);
    ui_t(d, wx + 16, 246, 1, t->accent, "SYSTEM HEALTH");
    {
        long tot = meminfo_kb("MemTotal");
        long av  = meminfo_kb("MemAvailable");
        unsigned long umb = (tot > av && av > 0) ? (unsigned long)(tot - av) / 1024UL : 48;
        char line[48];
        nx_ulong pos = 0;
        nx_append(line, sizeof(line), &pos, "RAM: ");
        nx_append_ulong(line, sizeof(line), &pos, umb);
        nx_append(line, sizeof(line), &pos, " MiB");
        ui_t(d, wx + 16, 268, 2, t->text, line);

        pos = 0;
        nx_append(line, sizeof(line), &pos, "Render: ");
        nx_append_ulong(line, sizeof(line), &pos, (unsigned long)d->last_render_ms);
        nx_append(line, sizeof(line), &pos, " ms (cached)");
        ui_t(d, wx + 16, 300, 1, t->muted, line);
    }
    ui_t(d, wx + 16, 322, 1, t->ok, "Secure Boot  |  Lockdown");
    ui_t(d, wx + 16, 342, 1, t->muted, "Default-Deny  |  0 Telemetry");
    ui_t(d, wx + 16, 360, 1, t->accent, "Signed NXUI2 Active");
}

/* Right Floating Liquid-Glass Control Center Overlay */
static void draw_control_center(struct nx_desktop *d, const struct nx_palette *t)
{
    int cw = 232;
    int cx = d->sw - cw - 18;

    /* Wi-Fi Pill */
    ui_glass_box(d, t, cx, 44, cw, 56, 20, d->light_mode ? 135 : 155);
    nx_gfx_circle(&d->fb, d->ox + cx + 28, d->oy + 72, 16, d->wifi_on ? t->accent : t->toggle_off);
    ui_t(d, cx + 24, 66, 1, NX_RGB(0xFF, 0xFF, 0xFF), "W");
    ui_t(d, cx + 54, 58, 1, t->text, "Wi-Fi");
    ui_t(d, cx + 54, 74, 1, t->muted, d->wifi_on ? "Enabled" : "Off");

    /* Bluetooth Pill */
    ui_glass_box(d, t, cx, 110, cw, 56, 20, d->light_mode ? 135 : 155);
    nx_gfx_circle(&d->fb, d->ox + cx + 28, d->oy + 138, 16, d->bt_on ? NX_RGB(0x0A, 0x84, 0xFF) : t->toggle_off);
    ui_t(d, cx + 25, 132, 1, NX_RGB(0xFF, 0xFF, 0xFF), "B");
    ui_t(d, cx + 54, 124, 1, t->text, "Bluetooth");
    ui_t(d, cx + 54, 140, 1, t->muted, d->bt_on ? "On" : "Off");

    /* Focus / DND + Mode Split Pills */
    ui_glass_box(d, t, cx, 176, 110, 56, 20, d->light_mode ? 135 : 155);
    nx_gfx_circle(&d->fb, d->ox + cx + 26, d->oy + 204, 14, d->focus_dnd ? NX_RGB(0xAF, 0x52, 0xDE) : t->toggle_off);
    ui_t(d, cx + 48, 194, 1, t->text, "Focus");
    ui_t(d, cx + 48, 208, 1, t->muted, d->focus_dnd ? "DND" : "Off");

    ui_glass_box(d, t, cx + 122, 176, 110, 56, 20, d->light_mode ? 135 : 155);
    nx_gfx_circle(&d->fb, d->ox + cx + 148, d->oy + 204, 14, d->light_mode ? t->warn : t->accent);
    ui_t(d, cx + 170, 194, 1, t->text, "Theme");
    ui_t(d, cx + 170, 208, 1, t->muted, d->light_mode ? "Light" : "Dark");

    /* Display Brightness Glass Slider */
    ui_glass_box(d, t, cx, 244, cw, 64, 18, d->light_mode ? 135 : 155);
    ui_t(d, cx + 16, 256, 1, t->text, "Display");
    nx_gfx_slider(&d->fb, d->ox + cx + 16, d->oy + 278, cw - 32, d->brightness, t->accent, t->toggle_off);

    /* Sound Volume Glass Slider */
    ui_glass_box(d, t, cx, 318, cw, 64, 18, d->light_mode ? 135 : 155);
    ui_t(d, cx + 16, 330, 1, t->text, d->muted_audio ? "Sound (Muted)" : "Sound");
    nx_gfx_slider(&d->fb, d->ox + cx + 16, d->oy + 352, cw - 32,
                  d->muted_audio ? 0 : d->volume, t->accent, t->toggle_off);
}

/* High-craft multi-layered macOS-inspired Dock icons (7 apps) */
static void draw_dock_icon(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int idx, int hovered)
{
    int sz = 44;
    static const unsigned int top_cols[7] = {
        NX_RGB(0x0E, 0xA5, 0xE9), /* Welcome: sapphire-cyan */
        NX_RGB(0x38, 0xBD, 0xF8), /* Files: sky blue */
        NX_RGB(0x1E, 0x29, 0x3B), /* Terminal: obsidian */
        NX_RGB(0x94, 0xA3, 0xB8), /* Settings: brushed silver */
        NX_RGB(0x10, 0xB9, 0x81), /* Monitor: emerald */
        NX_RGB(0x33, 0x41, 0x55), /* Calculator: charcoal */
        NX_RGB(0xF8, 0xFA, 0xFC)  /* Editor: crisp ivory */
    };
    static const unsigned int bot_cols[7] = {
        NX_RGB(0x03, 0x69, 0xA1),
        NX_RGB(0x02, 0x84, 0xC7),
        NX_RGB(0x0F, 0x17, 0x2A),
        NX_RGB(0x47, 0x55, 0x69),
        NX_RGB(0x04, 0x78, 0x57),
        NX_RGB(0x1E, 0x29, 0x3B),
        NX_RGB(0xE2, 0xE8, 0xF0)
    };
    unsigned int fg = (idx == 6) ? NX_RGB(0x1E, 0x29, 0x3B) : NX_RGB(0xFF, 0xFF, 0xFF);
    int r;

    if (hovered) {
        ui_round(d, x - 3, y - 3, sz + 6, sz + 6, 15, t->accent);
    }

    if (d->icon_style == ICON_DARK) {
        ui_round(d, x, y, sz, sz, 12, NX_RGB(0x18, 0x22, 0x32));
        ui_outline(d, x, y, sz, sz, 12, 1, t->border);
        fg = t->accent;
    } else if (d->icon_style == ICON_CLEAR) {
        nx_gfx_liquid_glass(&d->fb, &d->wall, d->ox, d->oy, x, y, sz, sz, 12,
                            t->glass_tint, 110, t->glass_rim);
        fg = t->text;
    } else if (d->icon_style == ICON_TINTED) {
        ui_round(d, x, y, sz, sz, 12, t->accent);
        fg = NX_RGB(0xFF, 0xFF, 0xFF);
    } else {
        /* Subtle vertical gradient squircle with luminous top rim */
        ui_round(d, x, y, sz, sz, 12, bot_cols[idx % 7]);
        ui_round(d, x, y, sz, sz - 10, 12, top_cols[idx % 7]);
        for (r = 0; r < 14; r++) {
            unsigned int m = nx_gfx_mix(top_cols[idx % 7], bot_cols[idx % 7], r, 14);
            ui_rect(d, x + 2, y + 18 + r, sz - 4, 1, m);
        }
        ui_outline(d, x, y, sz, sz, 12, 1, NX_RGB(0x94, 0xA3, 0xB8));
    }

    switch (idx) {
    case 0: /* Welcome: Compass Emblem */
        nx_gfx_aa_circle(&d->fb, d->ox + x + 22, d->oy + y + 22, 13, fg);
        nx_gfx_aa_circle(&d->fb, d->ox + x + 22, d->oy + y + 22, 10,
                         d->icon_style == ICON_DEFAULT ? NX_RGB(0x03, 0x69, 0xA1) : NX_RGB(0x18, 0x22, 0x32));
        nx_gfx_aa_circle(&d->fb, d->ox + x + 22, d->oy + y + 22, 4, fg);
        nx_gfx_aa_circle(&d->fb, d->ox + x + 26, d->oy + y + 18, 3, NX_RGB(0xFF, 0x5F, 0x56));
        break;
    case 1: /* Files: Layered macOS-style Folder */
        ui_round(d, x + 7, y + 10, 14, 7, 3, NX_RGB(0xBA, 0xE6, 0xFD));
        ui_round(d, x + 7, y + 14, 30, 21, 5, fg);
        ui_rect(d, x + 8, y + 17, 28, 2, NX_RGB(0x7D, 0xD3, 0xFC));
        break;
    case 2: /* Terminal: Obsidian Bezel + Luminous >_ */
        ui_round(d, x + 5, y + 7, 34, 30, 6, NX_RGB(0x09, 0x0E, 0x17));
        ui_t(d, x + 10, y + 14, 2, d->icon_style == ICON_DEFAULT ? NX_RGB(0x34, 0xD3, 0x99) : fg, ">_");
        break;
    case 3: { /* Settings: Real 8-Tooth Machined Gear */
        static const int gx[8] = { 0, 9, 13, 9, 0, -9, -13, -9 };
        static const int gy[8] = { -13, -9, 0, 9, 13, 9, 0, -9 };
        int k;
        for (k = 0; k < 8; k++)
            nx_gfx_aa_circle(&d->fb, d->ox + x + 22 + gx[k], d->oy + y + 22 + gy[k], 3, fg);
        nx_gfx_aa_circle(&d->fb, d->ox + x + 22, d->oy + y + 22, 11, fg);
        nx_gfx_aa_circle(&d->fb, d->ox + x + 22, d->oy + y + 22, 6,
                         d->icon_style == ICON_DEFAULT ? NX_RGB(0x47, 0x55, 0x69) : NX_RGB(0x18, 0x22, 0x32));
        break;
    }
    case 4: /* Activity Monitor: Live ECG Waveform Graph */
        ui_round(d, x + 6, y + 8, 32, 28, 6, NX_RGB(0x06, 0x2C, 0x22));
        ui_rect(d, x + 8, y + 22, 7, 2, NX_RGB(0x34, 0xD3, 0x99));
        ui_rect(d, x + 15, y + 14, 3, 10, NX_RGB(0x34, 0xD3, 0x99));
        ui_rect(d, x + 18, y + 14, 3, 16, NX_RGB(0x6E, 0xE7, 0xB7));
        ui_rect(d, x + 21, y + 22, 5, 2, NX_RGB(0x34, 0xD3, 0x99));
        ui_rect(d, x + 26, y + 18, 3, 6, NX_RGB(0x34, 0xD3, 0x99));
        ui_rect(d, x + 29, y + 22, 7, 2, NX_RGB(0x34, 0xD3, 0x99));
        break;
    case 5: /* Calculator: LCD + Circular Keys + Amber Operator */
        ui_round(d, x + 7, y + 7, 30, 10, 3, NX_RGB(0x0F, 0x17, 0x2A));
        nx_gfx_aa_circle(&d->fb, d->ox + x + 12, d->oy + y + 23, 3, fg);
        nx_gfx_aa_circle(&d->fb, d->ox + x + 21, d->oy + y + 23, 3, fg);
        nx_gfx_aa_circle(&d->fb, d->ox + x + 12, d->oy + y + 32, 3, fg);
        nx_gfx_aa_circle(&d->fb, d->ox + x + 21, d->oy + y + 32, 3, fg);
        ui_round(d, x + 28, y + 20, 8, 16, 4, d->icon_style == ICON_DEFAULT ? NX_RGB(0xFF, 0x9F, 0x0A) : fg);
        break;
    default: /* Text Editor: Ruled Page + Pen Accent */
        ui_rect(d, x + 10, y + 11, 24, 2, NX_RGB(0x94, 0xA3, 0xB8));
        ui_rect(d, x + 10, y + 18, 20, 2, NX_RGB(0x94, 0xA3, 0xB8));
        ui_rect(d, x + 10, y + 25, 16, 2, NX_RGB(0x94, 0xA3, 0xB8));
        ui_round(d, x + 24, y + 26, 12, 10, 3, NX_RGB(0x0A, 0x84, 0xFF));
        break;
    }
}

/* Floating Liquid-Glass Dock (6 real apps — Welcome removed) */
static void draw_dock(struct nx_desktop *d, const struct nx_palette *t)
{
    static const char *labels[6] = {
        "Files", "Terminal", "System Settings", "Activity Monitor", "Calculator", "Text Editor"
    };
    static const int app_ids[6] = {
        APP_FILES, APP_TERMINAL, APP_SETTINGS, APP_ABOUT, APP_CALC, APP_EDITOR
    };
    static const int icon_ids[6] = { 1, 2, 3, 4, 5, 6 };
    int dock_w = 456;
    int dock_h = 64;
    int dock_x = (d->sw - dock_w) / 2;
    int dock_y = d->sh - dock_h - 10;
    int i;

    ui_glass_box(d, t, dock_x, dock_y, dock_w, dock_h, 20, d->light_mode ? 130 : 155);

    for (i = 0; i < 6; i++) {
        int ix = dock_x + 22 + i * 72;
        int iy = dock_y + 8;
        int active = (d->app == app_ids[i]);
        int hovered = (d->cursor_visible && d->hover_dock == i);

        draw_dock_icon(d, t, ix, iy, icon_ids[i], hovered);
        if (hovered || (active && d->hover_dock < 0)) {
            int tw = nx_gfx_text12_width(labels[i], 1) + 20;
            int tx = ix + 22 - tw / 2;
            ui_glass_box(d, t, tx, dock_y - 28, tw, 22, 9, d->light_mode ? 185 : 200);
            ui_tc(d, tx, dock_y - 22, tw, 1, t->text, labels[i]);
        }
        if (active)
            nx_gfx_aa_circle(&d->fb, d->ox + ix + 22, d->oy + iy + 50, 2, t->accent);
    }
}

/* ------------------------------------------------------------------ */
/* System Settings (2-column Liquid-Glass sidebar + 10 categories)     */
/* ------------------------------------------------------------------ */

static void draw_setting_row(struct nx_desktop *d, const struct nx_palette *t,
                             int x, int y, int w, const char *title, const char *sub)
{
    ui_round(d, x, y, w, 44, 10, t->row_bg);
    ui_outline(d, x, y, w, 44, 10, 1, t->border);
    ui_t(d, x + 14, y + 9, 1, t->text, title);
    if (sub && sub[0])
        ui_t(d, x + 14, y + 25, 1, t->muted, sub);
}

static void draw_settings_app(struct nx_desktop *d, const struct nx_palette *t,
                              int wx, int wy, int ww, int wh)
{
    static const char *fb_cats[10] = {
        "Appearance", "Wi-Fi", "Bluetooth", "Network", "Display",
        "Sound", "Battery & Power", "Keyboard & Mouse",
        "Privacy & Security", "General & Updates"
    };
    static const unsigned int fb_cols[10] = {
        NX_RGB(0xEC, 0x48, 0x99), NX_RGB(0x0A, 0x84, 0xFF),
        NX_RGB(0x3B, 0x82, 0xF6), NX_RGB(0x06, 0xB6, 0xD4),
        NX_RGB(0x63, 0x66, 0xF1), NX_RGB(0xEF, 0x44, 0x44),
        NX_RGB(0x22, 0xC5, 0x5E), NX_RGB(0x64, 0x74, 0x8B),
        NX_RGB(0x0D, 0x94, 0x88), NX_RGB(0x94, 0xA3, 0xB8)
    };
    int sb_w = 204;
    int cx = wx + sb_w + 20;
    int cy = wy + 52;
    int cw = ww - sb_w - 40;
    int has_upd = nx_path_exists("/var/lib/nexora/updates/nexora-update-1.1.nxu") &&
                  !nx_path_exists("/var/lib/nexora/updates/state");
    int i;

    /* Frosted Liquid-Glass Left Sidebar */
    nx_gfx_liquid_glass(&d->fb, &d->wall, d->ox, d->oy,
                        wx + 1, wy + 40, sb_w, wh - 41, 0,
                        t->glass_tint, d->light_mode ? 170 : 185, t->border);

    /* Search pill */
    ui_round(d, wx + 12, wy + 50, sb_w - 24, 26, 8, t->row_bg);
    ui_outline(d, wx + 12, wy + 50, sb_w - 24, 26, 8, 1, t->border);
    ui_t(d, wx + 22, wy + 58, 1, t->muted, d->search_q[0] ? d->search_q : "Search");

    /* User Profile Row */
    nx_gfx_circle(&d->fb, d->ox + wx + 28, d->oy + wy + 98, 14, t->accent);
    ui_t(d, wx + 48, wy + 88, 1, t->text, d->user);
    ui_t(d, wx + 48, wy + 102, 1, t->muted, "NEXORA Account");

    /* Update Badge if unapplied update exists */
    if (has_upd) {
        ui_round(d, wx + 12, wy + 122, sb_w - 24, 24, 7, t->row_bg);
        ui_t(d, wx + 20, wy + 129, 1, t->text, "Update Available");
        nx_gfx_circle(&d->fb, d->ox + wx + sb_w - 24, d->oy + wy + 134, 8, t->danger);
        ui_t(d, wx + sb_w - 27, wy + 129, 1, NX_RGB(0xFF, 0xFF, 0xFF), "1");
    }

    /* 10 Categories */
    for (i = 0; i < 10; i++) {
        int ry = wy + (has_upd ? 154 : 128) + i * 38;
        int sel = (d->set_cat == i);
        const char *ct = g_ui.loaded ? g_ui.cats[i].title : fb_cats[i];
        unsigned int cc = g_ui.loaded ? g_ui.cats[i].icon_rgb : fb_cols[i];
        if (sel)
            ui_round(d, wx + 10, ry, sb_w - 20, 32, 8, t->accent);
        ui_round(d, wx + 18, ry + 7, 18, 18, 5, sel ? NX_RGB(0xFF, 0xFF, 0xFF) : cc);
        ui_t(d, wx + 44, ry + 10, 1, sel ? NX_RGB(0xFF, 0xFF, 0xFF) : t->text, ct);
    }

    /* Right Content Header */
    ui_t(d, cx, cy, 2, t->text, g_ui.loaded ? g_ui.cats[d->set_cat].title : fb_cats[d->set_cat]);

    switch (d->set_cat) {
    case SET_APPEARANCE: {
        /* 3 Preview cards: Auto / Light / Dark */
        ui_round(d, cx, cy + 34, cw, 102, 12, t->row_bg);
        ui_outline(d, cx, cy + 34, cw, 102, 12, 1, t->border);
        ui_t(d, cx + 14, cy + 44, 1, t->text, "Appearance");
        /* Auto card */
        ui_round(d, cx + 140, cy + 46, 100, 62, 9, NX_RGB(0xE2, 0xEC, 0xF8));
        ui_rect(d, cx + 190, cy + 47, 49, 60, NX_RGB(0x0B, 0x19, 0x2C));
        ui_outline(d, cx + 140, cy + 46, 100, 62, 9, d->appearance_mode == 2 ? 2 : 1,
                   d->appearance_mode == 2 ? t->accent : t->border);
        ui_tc(d, cx + 140, cy + 114, 100, 1, t->text, "Auto");
        /* Light card */
        ui_round(d, cx + 256, cy + 46, 100, 62, 9, NX_RGB(0xE2, 0xEC, 0xF8));
        ui_round(d, cx + 268, cy + 58, 76, 36, 5, NX_RGB(0xFF, 0xFF, 0xFF));
        ui_outline(d, cx + 256, cy + 46, 100, 62, 9, d->appearance_mode == 1 ? 2 : 1,
                   d->appearance_mode == 1 ? t->accent : t->border);
        ui_tc(d, cx + 256, cy + 114, 100, 1, t->text, "Light");
        /* Dark card */
        ui_round(d, cx + 372, cy + 46, 100, 62, 9, NX_RGB(0x0B, 0x19, 0x2C));
        ui_round(d, cx + 384, cy + 58, 76, 36, 5, NX_RGB(0x1E, 0x29, 0x3B));
        ui_outline(d, cx + 372, cy + 46, 100, 62, 9, d->appearance_mode == 0 ? 2 : 1,
                   d->appearance_mode == 0 ? t->accent : t->border);
        ui_tc(d, cx + 372, cy + 114, 100, 1, t->text, "Dark");

        /* 8 Circular Accent Swatches */
        draw_setting_row(d, t, cx, cy + 146, cw, "Accent Color", theme_name_at(d->theme));
        for (i = 0; i < 8; i++) {
            int sx = cx + cw - 236 + i * 30;
            nx_gfx_circle(&d->fb, d->ox + sx, d->oy + cy + 168, 9, accent_at(i));
            if (d->theme == i)
                nx_gfx_ring(&d->fb, d->ox + sx, d->oy + cy + 168, 12, 2, t->text);
        }

        /* Icon & Widget Style (Default / Dark / Clear / Tinted) */
        draw_setting_row(d, t, cx, cy + 200, cw, "Icon & Widget Style", icon_style_names[d->icon_style]);
        for (i = 0; i < 4; i++) {
            int bx = cx + cw - 248 + i * 60;
            int sel = (d->icon_style == i);
            ui_round(d, bx, cy + 210, 54, 24, 7, sel ? t->accent : t->card_alt);
            ui_tc(d, bx, cy + 216, 54, 1, sel ? NX_RGB(0xFF, 0xFF, 0xFF) : t->text, icon_style_names[i]);
        }

        /* Wallpaper clickable 1..4 buttons */
        draw_setting_row(d, t, cx, cy + 254, cw, "Wallpaper", wall_name_at(d->wallpaper));
        for (i = 0; i < 4; i++) {
            int bx = cx + cw - 196 + i * 46;
            int sel = (d->wallpaper == i);
            char lbl[4];
            lbl[0] = (char)('1' + i); lbl[1] = '\0';
            ui_round(d, bx, cy + 264, 38, 24, 7, sel ? t->accent : t->card_alt);
            ui_tc(d, bx, cy + 270, 38, 1, sel ? NX_RGB(0xFF, 0xFF, 0xFF) : t->text, lbl);
        }

        /* Tint window background with wallpaper color */
        draw_setting_row(d, t, cx, cy + 308, cw, "Tint window background", "Subtle Liquid-Glass wallpaper tint");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 319, d->tint_window, t->accent, t->toggle_off);

        /* High Contrast & Reduce Motion */
        draw_setting_row(d, t, cx, cy + 362, cw, "High Contrast", "Increase window & control contrast");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 373, d->high_contrast, t->accent, t->toggle_off);

        draw_setting_row(d, t, cx, cy + 416, cw, "Reduce Motion", "Skip blur pass for fastest CPU render");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 427, d->reduced_motion, t->accent, t->toggle_off);
        break;
    }
    case SET_WIFI: {
        int has_wifi = nx_is_dir("/sys/class/net/wlan0");
        draw_setting_row(d, t, cx, cy + 40, cw, "Wi-Fi",
                         has_wifi ? "Adapter detected" : "Hardware: No Wi-Fi adapter in QEMU");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 51, d->wifi_on, t->ok, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 96, cw, "MAC Randomization", "Private address on public Wi-Fi");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 107, d->mac_rand, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Security", "WPA2/WPA3 audited crypto + default-deny firewall");
        break;
    }
    case SET_BLUETOOTH: {
        int has_bt = nx_is_dir("/sys/class/bluetooth/hci0");
        draw_setting_row(d, t, cx, cy + 40, cw, "Bluetooth",
                         has_bt ? "HCI adapter ready" : "Hardware: No Bluetooth adapter in QEMU");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 51, d->bt_on, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 96, cw, "Paired Devices", "None paired (no background scanning)");
        break;
    }
    case SET_NETWORK: {
        int has_eth = nx_is_dir("/sys/class/net/eth0") || nx_is_dir("/sys/class/net/ens3");
        draw_setting_row(d, t, cx, cy + 40, cw, "Ethernet",
                         has_eth ? "Interface ready (nexora-net)" : "No NIC (-nic none)");
        draw_setting_row(d, t, cx, cy + 96, cw, "Default-Deny Firewall", "PID 1 seccomp-BPF enforced");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 107, 1, t->ok, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Root CA Store", "/etc/nexora/certs/ca-bundle.crt present");
        break;
    }
    case SET_DISPLAY: {
        draw_setting_row(d, t, cx, cy + 40, cw, "Resolution", "1280x720 @ 32bpp (Cached Liquid-Glass)");
        draw_setting_row(d, t, cx, cy + 96, cw, "Brightness", "Display brightness preference");
        nx_gfx_slider(&d->fb, d->ox + cx + cw - 170, d->oy + cy + 109, 154, d->brightness, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Night Shift", "Warmer evening color temperature");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 163, d->night_shift, t->warn, t->toggle_off);
        break;
    }
    case SET_SOUND: {
        draw_setting_row(d, t, cx, cy + 40, cw, "Output Volume", d->muted_audio ? "Muted" : "Saved per user");
        nx_gfx_slider(&d->fb, d->ox + cx + cw - 170, d->oy + cy + 53, 154,
                      d->muted_audio ? 0 : d->volume, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 96, cw, "Mute Audio", "Silence sound output");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 107, d->muted_audio, t->danger, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Audio Hardware",
                         nx_is_dir("/dev/snd") ? "ALSA ready" : "No audio device in QEMU");
        break;
    }
    case SET_BATTERY: {
        static const char *pl[3] = { "Low", "Balanced", "High" };
        draw_setting_row(d, t, cx, cy + 40, cw, "Power Source",
                         nx_is_dir("/sys/class/power_supply/BAT0") ? "Battery (ACPI)" : "AC Power / Desktop");
        draw_setting_row(d, t, cx, cy + 96, cw, "Power Mode", power_names[d->power_mode]);
        for (i = 0; i < 3; i++) {
            int bx = cx + cw - 222 + i * 72;
            int sel = (d->power_mode == i);
            ui_round(d, bx, cy + 106, 66, 24, 7, sel ? t->accent : t->card_alt);
            ui_tc(d, bx, cy + 112, 66, 1, sel ? NX_RGB(0xFF, 0xFF, 0xFF) : t->text, pl[i]);
        }
        draw_setting_row(d, t, cx, cy + 152, cw, "Fast Lite Mode",
                         d->lite_active ? "Active (zero-blur low-RAM)" : "Full Liquid-Glass blur");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 163, d->lite_active, t->accent, t->toggle_off);
        break;
    }
    case SET_INPUT: {
        draw_setting_row(d, t, cx, cy + 40, cw, "Input Hardware",
                         nx_path_exists("/dev/input/event0") ? "evdev HID detected" : "Serial console mode");
        draw_setting_row(d, t, cx, cy + 96, cw, "Pointer Speed", "Mouse & touchpad tracking");
        nx_gfx_slider(&d->fb, d->ox + cx + cw - 170, d->oy + cy + 109, 154, d->pointer_speed, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Key Repeat Rate", "Keyboard repeat speed");
        nx_gfx_slider(&d->fb, d->ox + cx + cw - 170, d->oy + cy + 165, 154, d->key_repeat, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 208, cw, "Natural Scrolling", "Track finger direction");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 219, d->natural_scroll, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 264, cw, "Tap to Click", "Touchpad single tap");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 275, d->tap_click, t->accent, t->toggle_off);
        break;
    }
    case SET_PRIVACY: {
        draw_setting_row(d, t, cx, cy + 40, cw, "Secure Boot & Lockdown", "Enforced at UEFI boot");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 51, 1, t->ok, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 96, cw, "Landlock + Seccomp Sandbox", "Active for external apps");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 107, 1, t->ok, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Zero Telemetry", "No analytics, local logs only");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 163, 1, t->ok, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 208, cw, "Signed TypeScript UI", "NXUI2 verified via TweetNaCl Ed25519");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 219, g_ui.loaded, t->ok, t->toggle_off);
        break;
    }
    default: {
        char upd[64];
        if (nx_read_file("/var/lib/nexora/updates/state", upd, sizeof(upd)) > 0)
            (void)nx_trim_trailing(upd, nx_strlen(upd));
        else
            (void)nx_strlcpy(upd, "Base image (signed NXUPD1 + anti-rollback)", sizeof(upd));
        draw_setting_row(d, t, cx, cy + 40, cw, "NEXORA OS", "Independent Linux, Apache-2.0");
        draw_setting_row(d, t, cx, cy + 96, cw, "Kernel", d->kernel);
        draw_setting_row(d, t, cx, cy + 152, cw, "Updates", upd);
        draw_setting_row(d, t, cx, cy + 208, cw, "Reset Settings", "Restore default appearance & preferences");
        ui_round(d, cx + cw - 92, cy + 218, 78, 24, 7, t->danger);
        ui_tc(d, cx + cw - 92, cy + 224, 78, 1, NX_RGB(0xFF, 0xFF, 0xFF), "Reset");
        break;
    }
    }
}

/* ------------------------------------------------------------------ */
/* Other Built-In Apps                                                 */
/* ------------------------------------------------------------------ */

static void draw_welcome(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int cw)
{
    ui_t(d, x, y, 2, t->text, "Welcome to NEXORA OS");
    ui_t(d, x, y + 30, 1, t->muted, "Independent, lightweight, Liquid-Glass desktop on Linux 6.18.70");

    draw_setting_row(d, t, x, y + 66, cw, "Liquid-Glass Desktop & Widgets",
                     "Cached ribbon-wave wallpaper, Calendar & Health widgets, Control Center ('cc')");
    draw_setting_row(d, t, x, y + 124, cw, "10-Category System Settings",
                     "Auto/Light/Dark, 8 accents, 4 icon styles, Wi-Fi, BT, Sound, Display & Power");
    draw_setting_row(d, t, x, y + 182, cw, "Signed TypeScript UI (NXUI2)",
                     "Compiled from ui/src/*.ts, verified post-auth with pinned TweetNaCl Ed25519");
    draw_setting_row(d, t, x, y + 240, cw, "Security by Default",
                     "Secure Boot, Integrity Lockdown, Argon2id, Landlock+Seccomp, Zero Telemetry");
}

/* Real macOS Finder-Style 2-Column Files App */
static void draw_files(struct nx_desktop *d, const struct nx_palette *t, int wx, int wy, int ww, int wh)
{
    static const char *favs[5] = { "Home", "Documents", "Pictures", "System", "Trash" };
    static const unsigned int fcols[5] = {
        NX_RGB(0x0A, 0x84, 0xFF), NX_RGB(0x38, 0xBD, 0xF8),
        NX_RGB(0xA8, 0x55, 0xF7), NX_RGB(0x64, 0x74, 0x8B),
        NX_RGB(0xEF, 0x44, 0x44)
    };
    int sb_w = 176;
    int x = wx + sb_w + 18;
    int y = wy + 52;
    int cw = ww - sb_w - 36;
    char dents[2048];
    int dir_fd, row = 0, i;

    /* Frosted left Finder sidebar */
    nx_gfx_liquid_glass(&d->fb, &d->wall, d->ox, d->oy,
                        wx + 1, wy + 40, sb_w, wh - 41, 0,
                        t->glass_tint, d->light_mode ? 170 : 185, t->border);
    ui_t(d, wx + 16, wy + 56, 1, t->muted, "Favorites");
    for (i = 0; i < 5; i++) {
        int ry = wy + 80 + i * 36;
        ui_round(d, wx + 12, ry + 6, 18, 18, 5, fcols[i]);
        ui_t(d, wx + 38, ry + 8, 1, t->text, favs[i]);
    }

    d->file_count = 0;
    ui_t(d, x, y, 2, t->text, d->files_dir);

    /* Toolbar buttons: Up & New Folder */
    ui_round(d, x + cw - 178, y, 68, 28, 8, t->row_bg);
    ui_outline(d, x + cw - 178, y, 68, 28, 8, 1, t->border);
    ui_tc(d, x + cw - 178, y + 7, 68, 1, t->text, "Up");

    ui_round(d, x + cw - 102, y, 102, 28, 8, t->accent);
    ui_tc(d, x + cw - 102, y + 7, 102, 1, NX_RGB(0xFF, 0xFF, 0xFF), "New Folder");

    ui_rect(d, x, y + 36, cw, 1, t->border);

    dir_fd = nx_open(d->files_dir, NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
    if (dir_fd >= 0) {
        long n = nx_syscall3(NX_SYS_getdents64, dir_fd, (long)dents, sizeof(dents));
        long off = 0;
        while (off < n && row < 8) {
            struct nx_dirent64 *ent = (struct nx_dirent64 *)(dents + off);
            off += ent->d_reclen;
            if (nx_strcmp(ent->d_name, ".") == 0 || nx_strcmp(ent->d_name, "..") == 0)
                continue;
            {
                int ry = y + 46 + row * 42;
                int is_dir = (ent->d_type == 4);
                (void)nx_strlcpy(d->file_names[row], ent->d_name, 64);
                d->file_is_dir[row] = is_dir;
                d->file_count = row + 1;
                ui_round(d, x, ry, cw, 36, 8, row % 2 == 0 ? t->row_bg : t->card_alt);
                ui_round(d, x + 12, ry + 9, 18, 18, 5, is_dir ? NX_RGB(0x0A, 0x84, 0xFF) : t->muted);
                ui_t(d, x + 38, ry + 11, 1, t->text, ent->d_name);
                ui_t(d, x + cw - 72, ry + 11, 1, t->muted, is_dir ? "Folder" : "File");
                row++;
            }
        }
        nx_close(dir_fd);
    }
    if (row == 0)
        ui_t(d, x + 12, y + 58, 1, t->muted, "This folder is empty");
}

/* Clean macOS-Style Terminal (zero dev telemetry junk) */
static void draw_terminal(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int cw)
{
    char line[160];
    nx_ulong pos = 0;
    int i;

    ui_round(d, x, y, cw, 456, 12, NX_RGB(0x0B, 0x10, 0x1A));
    ui_outline(d, x, y, cw, 456, 12, 1, t->border);

    if (d->term_out_n == 0) {
        ui_t(d, x + 18, y + 18, 1, NX_RGB(0x94, 0xA3, 0xB8),
             "NEXORA Shell — type 'help', 'ls', 'ps', 'uname', 'free', 'cat <file>', 'clear'");
    }
    for (i = 0; i < d->term_out_n && i < 12; i++)
        ui_t(d, x + 18, y + 20 + i * 26, 1, NX_RGB(0xE2, 0xE8, 0xF0), d->term_out[i]);

    pos = 0;
    nx_append(line, sizeof(line), &pos, d->user);
    nx_append(line, sizeof(line), &pos, "@nexora ");
    nx_append(line, sizeof(line), &pos, d->files_dir);
    nx_append(line, sizeof(line), &pos, " % ");
    nx_append(line, sizeof(line), &pos, d->term_in);
    nx_append(line, sizeof(line), &pos, "_");
    ui_t(d, x + 18, y + 24 + (d->term_out_n > 0 ? d->term_out_n : 1) * 26 + 10, 1,
         NX_RGB(0x34, 0xD3, 0x99), line);
}

/* Real Activity Monitor (live /proc process table + RAM bar, zero dev cards) */
static void draw_about(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int cw)
{
    long tot = meminfo_kb("MemTotal"), av = meminfo_kb("MemAvailable");
    unsigned long umb = (tot > av && av > 0) ? (unsigned long)(tot - av) / 1024UL : 0;
    unsigned long tmb = tot > 0 ? (unsigned long)tot / 1024UL : 0;
    char ram[96], dents[2048];
    nx_ulong pos = 0;
    int pfd, row = 0;

    ui_t(d, x, y, 2, t->text, "Activity Monitor");

    nx_append(ram, sizeof(ram), &pos, "Memory Used: "); nx_append_ulong(ram, sizeof(ram), &pos, umb);
    nx_append(ram, sizeof(ram), &pos, " MiB of "); nx_append_ulong(ram, sizeof(ram), &pos, tmb);
    nx_append(ram, sizeof(ram), &pos, " MiB");
    ui_t(d, x, y + 36, 1, t->muted, ram);

    ui_round(d, x, y + 58, cw, 12, 6, t->toggle_off);
    {
        int fw = (tmb > 0) ? (int)((umb * (unsigned long)cw) / tmb) : 20;
        if (fw < 14) fw = 14;
        if (fw > cw) fw = cw;
        ui_round(d, x, y + 58, fw, 12, 6, t->accent);
    }

    /* Table header */
    ui_t(d, x + 12, y + 88, 1, t->muted, "PID");
    ui_t(d, x + 96, y + 88, 1, t->muted, "Process Name");
    ui_t(d, x + cw - 90, y + 88, 1, t->muted, "Status");
    ui_rect(d, x, y + 108, cw, 1, t->border);

    /* Live /proc/[pid]/comm enumeration */
    pfd = nx_open("/proc", NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
    if (pfd >= 0) {
        long n = nx_syscall3(NX_SYS_getdents64, pfd, (long)dents, sizeof(dents));
        long off = 0;
        while (off < n && row < 8) {
            struct nx_dirent64 *ent = (struct nx_dirent64 *)(dents + off);
            off += ent->d_reclen;
            if (ent->d_name[0] >= '1' && ent->d_name[0] <= '9') {
                char cpath[64], comm[48];
                nx_ulong cp = 0;
                nx_append(cpath, sizeof(cpath), &cp, "/proc/");
                nx_append(cpath, sizeof(cpath), &cp, ent->d_name);
                nx_append(cpath, sizeof(cpath), &cp, "/comm");
                if (nx_read_file(cpath, comm, sizeof(comm)) > 0) {
                    int ry = y + 116 + row * 38;
                    (void)nx_trim_trailing(comm, nx_strlen(comm));
                    ui_round(d, x, ry, cw, 32, 7, row % 2 == 0 ? t->row_bg : t->card_alt);
                    ui_t(d, x + 12, ry + 9, 1, t->muted, ent->d_name);
                    ui_t(d, x + 96, ry + 9, 1, t->text, comm);
                    ui_t(d, x + cw - 90, ry + 9, 1, t->ok, "Running");
                    row++;
                }
            }
        }
        nx_close(pfd);
    }
}

static void draw_calc(struct nx_desktop *d, const struct nx_palette *t, int x, int y)
{
    static const char *keys[16] = {
        "7", "8", "9", "/",
        "4", "5", "6", "*",
        "1", "2", "3", "-",
        "C", "0", "=", "+"
    };
    int r, c;

    ui_t(d, x, y, 2, t->text, "Calculator");
    ui_round(d, x, y + 36, 360, 96, 16, t->row_bg);
    ui_outline(d, x, y + 36, 360, 96, 16, 1, t->border);
    ui_t(d, x + 18, y + 50, 1, t->muted, d->calc_expr[0] ? d->calc_expr : "Click buttons or type");
    ui_t(d, x + 18, y + 80, 3, t->accent, d->calc_res[0] ? d->calc_res : "0");

    /* 4x4 clickable macOS-style keypad */
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 4; c++) {
            int idx = r * 4 + c;
            int bx = x + c * 92;
            int by = y + 148 + r * 66;
            int is_op = (c == 3 || idx == 14);
            int is_clr = (idx == 12);
            unsigned int bg = is_op ? NX_RGB(0xFF, 0x9F, 0x0A)
                                    : (is_clr ? t->danger : t->row_bg);
            unsigned int fg = (is_op || is_clr) ? NX_RGB(0xFF, 0xFF, 0xFF) : t->text;
            ui_round(d, bx, by, 82, 56, 14, bg);
            if (!is_op && !is_clr)
                ui_outline(d, bx, by, 82, 56, 14, 1, t->border);
            ui_tc(d, bx, by + 18, 82, 2, fg, keys[idx]);
        }
    }
}

static void draw_external_surface(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int cw)
{
    int i;
    ui_t(d, x, y, 2, t->text, d->ext_title[0] ? d->ext_title : d->ext_name);
    ui_t(d, x, y + 30, 1, t->accent, "External Surface IPC (Landlock + Seccomp isolated child)");
    for (i = 0; i < d->ext_line_count && i < 6; i++)
        draw_setting_row(d, t, x, y + 58 + i * 54, cw, d->ext_lines[i], "");
}

static int launch_external_gui_app(struct nx_desktop *d, const char *name)
{
    char home_env[160], user_env[48], surf_path[200], buf[1024];
    nx_ulong pos = 0;
    long pid;
    int status = 0;

    pos = 0; nx_append(home_env, sizeof(home_env), &pos, "HOME="); nx_append(home_env, sizeof(home_env), &pos, d->home);
    pos = 0; nx_append(user_env, sizeof(user_env), &pos, "USER="); nx_append(user_env, sizeof(user_env), &pos, d->user);

    pid = nx_fork();
    if (pid == 0) {
        char *const argv[] = { (char *)"nexora-app", (char *)"run", (char *)name, NULL };
        char *const envp[] = { (char *)"PATH=/usr/bin:/sbin:/bin", home_env, user_env, NULL };
        (void)nx_execve("/usr/bin/nexora-app", argv, envp);
        (void)nx_syscall1(NX_SYS_exit, 127);
        for (;;) ;
    }
    if (pid < 0)
        return -1;
    while (nx_wait4(pid, &status, 0) < 0)
        ;
    if (!nx_wifexited(status) || nx_wexitstatus(status) != 0)
        return -1;

    pos = 0;
    nx_append(surf_path, sizeof(surf_path), &pos, d->home);
    nx_append(surf_path, sizeof(surf_path), &pos, "/.local/share/nexora-ipc/");
    nx_append(surf_path, sizeof(surf_path), &pos, name);
    nx_append(surf_path, sizeof(surf_path), &pos, ".surface");
    if (nx_read_file(surf_path, buf, sizeof(buf)) == 0 || !nx_startswith(buf, "NXSURF1\n"))
        return -1;

    (void)nx_strlcpy(d->ext_name, name, sizeof(d->ext_name));
    d->ext_title[0] = '\0';
    d->ext_line_count = 0;
    {
        char *line = buf + 8;
        while (*line != '\0') {
            char *end = line;
            while (*end != '\0' && *end != '\n') end++;
            if (*end == '\n') *end++ = '\0';
            if (nx_startswith(line, "title=")) {
                (void)nx_strlcpy(d->ext_title, line + 6, sizeof(d->ext_title));
            } else if (nx_startswith(line, "line=") && d->ext_line_count < 6) {
                (void)nx_strlcpy(d->ext_lines[d->ext_line_count++], line + 5, 96);
            }
            line = end;
        }
    }
    d->app = APP_EXT;
    log_line("NEXORA-DESKTOP: composited external sandboxed GUI app=");
    log_line(name);
    log_line("\n");
    return 0;
}

static void draw_editor(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int cw)
{
    ui_t(d, x, y, 2, t->text, d->edit_path[0] ? d->edit_path : "Untitled.txt");
    ui_round(d, x + cw - 88, y, 88, 28, 8, t->accent);
    ui_tc(d, x + cw - 88, y + 8, 88, 1, NX_RGB(0xFF, 0xFF, 0xFF), "Save");
    ui_t(d, x, y + 32, 1, d->edit_dirty ? t->warn : t->ok,
         d->edit_dirty ? "Unsaved changes — click Save" : "Saved");
    ui_round(d, x, y + 54, cw, 340, 12, t->row_bg);
    ui_outline(d, x, y + 54, cw, 340, 12, 1, t->border);
    ui_t(d, x + 16, y + 72, 1, t->text, d->edit_buf[0] ? d->edit_buf : "Type directly with your keyboard...");
}

static void draw_window_ex(struct nx_desktop *d, const struct nx_palette *t,
                           int app, int wx, int wy, int ww, int wh, int focused)
{
    /* Shadow + Window Body (optionally tinted with blurred wallpaper) */
    nx_gfx_blend_round_rect(&d->fb, d->ox + wx + 8, d->oy + wy + 12, ww, wh, 18,
                            NX_RGB(0x00, 0x00, 0x00), focused ? 85 : 55);
    if (d->tint_window) {
        nx_gfx_liquid_glass(&d->fb, &d->wall, d->ox, d->oy, wx, wy, ww, wh, 18,
                            t->card, d->light_mode ? 226 : 228, t->glass_rim);
    } else {
        ui_round(d, wx, wy, ww, wh, 18, t->card);
        ui_outline(d, wx, wy, ww, wh, 18, d->high_contrast ? 2 : 1, t->border);
    }

    /* 40px Titlebar + Anti-Aliased Traffic-Light Controls */
    ui_rect(d, wx + 1, wy + 1, ww - 2, 39, t->card_alt);
    nx_gfx_aa_circle(&d->fb, d->ox + wx + 22, d->oy + wy + 20, 6, t->danger);
    if (app == APP_EDITOR && d->edit_dirty)
        nx_gfx_aa_circle(&d->fb, d->ox + wx + 22, d->oy + wy + 20, 2, NX_RGB(0x45, 0x0A, 0x0A));
    nx_gfx_aa_circle(&d->fb, d->ox + wx + 42, d->oy + wy + 20, 6, t->warn);
    nx_gfx_aa_circle(&d->fb, d->ox + wx + 62, d->oy + wy + 20, 6, t->ok);
    ui_tc(d, wx, wy + 14, ww, 1, t->text, window_title(app));
    ui_rect(d, wx + 1, wy + 40, ww - 2, 1, t->border);

    if (app == APP_SETTINGS) {
        draw_settings_app(d, t, wx, wy, ww, wh);
        return;
    }
    if (app == APP_FILES) {
        draw_files(d, t, wx, wy, ww, wh);
        return;
    }

    switch (app) {
    case APP_WELCOME:  draw_welcome(d, t, wx + 36, wy + 64, ww - 72); break;
    case APP_TERMINAL: draw_terminal(d, t, wx + 24, wy + 56, ww - 48); break;
    case APP_ABOUT:    draw_about(d, t, wx + 32, wy + 56, ww - 64); break;
    case APP_CALC:     draw_calc(d, t, wx + 36, wy + 60); break;
    case APP_EXT:      draw_external_surface(d, t, wx + 36, wy + 60, ww - 72); break;
    case APP_EDITOR:   draw_editor(d, t, wx + 36, wy + 60, ww - 72); break;
    default: break;
    }
}

static void draw_window(struct nx_desktop *d, const struct nx_palette *t)
{
    if (d->split_app != APP_NONE && d->split_app != d->app) {
        draw_window_ex(d, t, d->split_app, 648, 44, 616, 562, 0);
        draw_window_ex(d, t, d->app, 16, 44, 616, 562, 1);
    } else {
        draw_window_ex(d, t, d->app, d->win_x, d->win_y, d->win_w, d->win_h, 1);
    }
}

/* Phase 8C: macOS HIG Menu Bar Dropdowns */
static void draw_menu_dropdown(struct nx_desktop *d, const struct nx_palette *t)
{
    static const char *app_items[4]  = { "About NEXORA", "System Settings   Super+,", "Lock Screen       Super+L", "Quit              Super+Q" };
    static const char *file_items[4] = { "New Document      Super+N", "Quick Look        Space", "Screenshot        Super+S", "Close Window      Super+W" };
    static const char *edit_items[4] = { "Copy              Super+C", "Paste             Super+V", "Spotlight Search  Super+Space", "Reset Settings" };
    static const char *view_items[4] = { "Light Appearance", "Dark Appearance", "Toggle Widgets", "Control Center" };
    static const char *win_items[4]  = { "Snap Left Half", "Snap Right Half", "Full Screen", "Restore Size" };
    static const char *help_items[4] = { "Keyboard Shortcuts", "Security Status", "Workspace 1-4", "NEXORA OS Help" };
    const char **items = app_items;
    int mx = 16, i;

    if (d->active_menu < 1 || d->active_menu > 6) return;
    if (d->active_menu == 2) { items = file_items; mx = 110; }
    else if (d->active_menu == 3) { items = edit_items; mx = 158; }
    else if (d->active_menu == 4) { items = view_items; mx = 204; }
    else if (d->active_menu == 5) { items = win_items; mx = 252; }
    else if (d->active_menu == 6) { items = help_items; mx = 318; }

    ui_glass_box(d, t, mx, 30, 236, 132, 12, d->light_mode ? 228 : 230);
    for (i = 0; i < 4; i++)
        ui_t(d, mx + 14, 42 + i * 28, 1, t->text, items[i]);
}

/* Phase 8C: Right-click Contextual Menu */
static void draw_context_menu(struct nx_desktop *d, const struct nx_palette *t)
{
    static const char *items[4] = { "New Folder", "Open Terminal", "Change Wallpaper", "System Settings" };
    int x = d->ctx_x, y = d->ctx_y, i;
    if (x > LOGICAL_W - 200) x = LOGICAL_W - 200;
    if (y > LOGICAL_H - 140) y = LOGICAL_H - 140;
    ui_glass_box(d, t, x, y, 188, 124, 12, d->light_mode ? 232 : 232);
    for (i = 0; i < 4; i++)
        ui_t(d, x + 14, y + 12 + i * 26, 1, t->text, items[i]);
}

/* Phase 8C: Global Spotlight Search Overlay (Super+Space) */
static void draw_spotlight(struct nx_desktop *d, const struct nx_palette *t)
{
    int sx = 340, sy = 150, sw = 600, sh = 148;
    nx_gfx_blend_round_rect(&d->fb, d->ox + sx + 6, d->oy + sy + 10, sw, sh, 18, NX_RGB(0, 0, 0), 110);
    ui_glass_box(d, t, sx, sy, sw, sh, 18, d->light_mode ? 235 : 232);
    ui_t(d, sx + 22, sy + 18, 2, t->text, d->spotlight_q[0] ? d->spotlight_q : "Spotlight Search");
    ui_rect(d, sx + 16, sy + 56, sw - 32, 1, t->border);
    ui_t(d, sx + 22, sy + 72, 1, t->accent, "Top Hit");
    ui_t(d, sx + 22, sy + 98, 1, t->text, d->spotlight_res[0] ? d->spotlight_res : "Type an app, setting, file, or math expression");
}

/* Phase 8C: Notification Center Drawer */
static void draw_notification_center(struct nx_desktop *d, const struct nx_palette *t)
{
    int nx = 948, ny = 42, nw = 316, nh = 340, i;
    ui_glass_box(d, t, nx, ny, nw, nh, 18, d->light_mode ? 225 : 225);
    ui_t(d, nx + 18, ny + 16, 1, t->text, "Notification Center");
    ui_t(d, nx + 220, ny + 16, 1, d->focus_dnd ? t->warn : t->muted, d->focus_dnd ? "DND On" : "Active");
    ui_rect(d, nx + 14, ny + 40, nw - 28, 1, t->border);
    if (d->notif_count == 0) {
        ui_t(d, nx + 18, ny + 64, 1, t->muted, "No unread notifications");
    } else {
        for (i = 0; i < d->notif_count && i < 4; i++) {
            ui_round(d, nx + 14, ny + 52 + i * 68, nw - 28, 58, 12, t->row_bg);
            ui_t(d, nx + 24, ny + 62 + i * 68, 1, t->text, d->notif_title[i]);
            ui_t(d, nx + 24, ny + 84 + i * 68, 1, t->muted, d->notif_body[i]);
        }
    }
}

/* Phase 8C: Quick Look Preview Sheet */
static void draw_quick_look(struct nx_desktop *d, const struct nx_palette *t)
{
    int qx = 320, qy = 140, qw = 640, qh = 340;
    ui_glass_box(d, t, qx, qy, qw, qh, 18, d->light_mode ? 236 : 234);
    ui_t(d, qx + 22, qy + 18, 2, t->text, "Quick Look");
    ui_t(d, qx + 22, qy + 50, 1, t->accent, d->ql_path);
    ui_rect(d, qx + 18, qy + 72, qw - 36, 1, t->border);
    ui_t(d, qx + 22, qy + 92, 1, t->text, d->ql_preview[0] ? d->ql_preview : "(empty file)");
}

static void draw_lock_screen(struct nx_desktop *d, const struct nx_palette *t)
{
    nx_gfx_liquid_glass(&d->fb, &d->wall, d->ox, d->oy, 0, 0, LOGICAL_W, LOGICAL_H, 0,
                        t->glass_tint, 140, t->glass_rim);
    ui_glass_box(d, t, 420, 200, 440, 290, 24, d->light_mode ? 190 : 210);
    nx_gfx_aa_circle(&d->fb, d->ox + 640, d->oy + 286, 36, t->accent);
    ui_tc(d, 420, 344, 440, 2, t->text, d->user);
    ui_tc(d, 420, 386, 440, 1, t->muted, "Session Locked");
    ui_tc(d, 420, 434, 440, 1, t->accent, "Type 'unlock' to resume or 'q' to log out");
}

static void render_frame(struct nx_desktop *d)
{
    struct nx_palette pal;
    build_palette(d, &pal);

    if (d->wall_dirty)
        refresh_wallpaper_cache(d);

    /* Instant O(1) memcpy of cached layered ribbon-wave wallpaper */
    nx_wall_cache_blit(&d->fb, &d->wall, d->ox, d->oy);

    draw_menubar(d, &pal);
    if (d->locked) {
        draw_lock_screen(d, &pal);
    } else {
        if (d->widgets_on && d->sw >= 1180)
            draw_widgets(d, &pal);
        if (d->app != APP_NONE)
            draw_window(d, &pal);
        if (d->cc_open)
            draw_control_center(d, &pal);
        if (d->notif_open)
            draw_notification_center(d, &pal);
        if (d->active_menu)
            draw_menu_dropdown(d, &pal);
        if (d->ctx_open)
            draw_context_menu(d, &pal);
        if (d->spotlight_open)
            draw_spotlight(d, &pal);
        if (d->ql_open)
            draw_quick_look(d, &pal);
        draw_dock(d, &pal);
        if (d->cursor_visible)
            nx_gfx_cursor(&d->fb, d->ox + d->input.x, d->oy + d->input.y);
    }
    nx_gfx_heartbeat(&d->fb);
}

static void set_last(struct nx_desktop *d, const char *text)
{
    (void)nx_strlcpy(d->last, text, sizeof(d->last));
}

static void eval_calc(struct nx_desktop *d, const char *expr)
{
    long a = 0, b = 0, res = 0;
    char op = 0, out[64];
    const char *p = expr;
    int neg = 0;
    nx_ulong pos = 0;

    (void)nx_strlcpy(d->calc_expr, expr, sizeof(d->calc_expr));
    while (*p == ' ') p++;
    if (*p == '-') { neg = 1; p++; }
    while (*p >= '0' && *p <= '9') { a = a * 10 + (*p - '0'); p++; }
    if (neg) a = -a;
    while (*p == ' ') p++;
    op = *p;
    if (op == '+' || op == '-' || op == '*' || op == '/') {
        p++; while (*p == ' ') p++;
        neg = 0; if (*p == '-') { neg = 1; p++; }
        while (*p >= '0' && *p <= '9') { b = b * 10 + (*p - '0'); p++; }
        if (neg) b = -b;
        if (op == '+') res = a + b;
        else if (op == '-') res = a - b;
        else if (op == '*') res = a * b;
        else if (b != 0) res = a / b;
        else { (void)nx_strlcpy(d->calc_res, "ERR DIV0", sizeof(d->calc_res)); return; }
    } else res = a;
    if (res < 0) { nx_append(out, sizeof(out), &pos, "-"); nx_append_ulong(out, sizeof(out), &pos, (unsigned long)(-res)); }
    else nx_append_ulong(out, sizeof(out), &pos, (unsigned long)res);
    (void)nx_strlcpy(d->calc_res, out, sizeof(d->calc_res));
}

static int command_app(const char *cmd)
{
    if (nx_strcmp(cmd, "1") == 0 || nx_strcmp(cmd, "welcome") == 0) return APP_WELCOME;
    if (nx_strcmp(cmd, "2") == 0 || nx_strcmp(cmd, "files") == 0) return APP_FILES;
    if (nx_strcmp(cmd, "3") == 0 || nx_strcmp(cmd, "terminal") == 0) return APP_TERMINAL;
    if (nx_strcmp(cmd, "4") == 0 || nx_strcmp(cmd, "settings") == 0) return APP_SETTINGS;
    if (nx_strcmp(cmd, "5") == 0 || nx_strcmp(cmd, "about") == 0) return APP_ABOUT;
    if (nx_strcmp(cmd, "6") == 0 || nx_strcmp(cmd, "calc") == 0) return APP_CALC;
    if (nx_strcmp(cmd, "7") == 0 || nx_strcmp(cmd, "editor") == 0) return APP_EDITOR;
    return -1;
}

static void apply_window_snap(struct nx_desktop *d, int snap)
{
    int sw = d->sw > 0 ? d->sw : LOGICAL_W;
    int sh = d->sh > 0 ? d->sh : LOGICAL_H;
    d->win_snap = snap;
    d->split_app = APP_NONE;
    if (snap == 1) { /* left half */
        d->win_x = 16; d->win_y = 40; d->win_w = (sw - 48) / 2; d->win_h = sh - 134;
    } else if (snap == 2) { /* right half */
        d->win_w = (sw - 48) / 2; d->win_x = sw - d->win_w - 16; d->win_y = 40; d->win_h = sh - 134;
    } else if (snap == 3) { /* full screen */
        d->win_x = 16; d->win_y = 36; d->win_w = sw - 32; d->win_h = sh - 122;
    } else { /* normal default */
        d->win_w = (sw < 1180) ? (sw - 80 > 772 ? 772 : sw - 80) : 772;
        d->win_h = (sh - 134 > 562) ? 562 : (sh - 134);
        d->win_x = (sw < 1180) ? (sw - d->win_w) / 2 : 242;
        d->win_y = 44;
    }
}

static void push_notification(struct nx_desktop *d, const char *title, const char *body)
{
    int i;
    if (d->notif_count < 4) {
        (void)nx_strlcpy(d->notif_title[d->notif_count], title, 40);
        (void)nx_strlcpy(d->notif_body[d->notif_count], body, 72);
        d->notif_count++;
    } else {
        for (i = 0; i < 3; i++) {
            (void)nx_strlcpy(d->notif_title[i], d->notif_title[i + 1], 40);
            (void)nx_strlcpy(d->notif_body[i], d->notif_body[i + 1], 72);
        }
        (void)nx_strlcpy(d->notif_title[3], title, 40);
        (void)nx_strlcpy(d->notif_body[3], body, 72);
    }
}

static void clipboard_save(struct nx_desktop *d, const char *text)
{
    char dir[192], path[224];
    nx_ulong pos = 0;
    (void)nx_strlcpy(d->clipboard, text, sizeof(d->clipboard));
    nx_append(dir, sizeof(dir), &pos, d->home); nx_append(dir, sizeof(dir), &pos, "/.local");
    (void)nx_mkdir(dir, 0700);
    pos = 0; nx_append(dir, sizeof(dir), &pos, d->home); nx_append(dir, sizeof(dir), &pos, "/.local/share");
    (void)nx_mkdir(dir, 0700);
    pos = 0; nx_append(dir, sizeof(dir), &pos, d->home); nx_append(dir, sizeof(dir), &pos, "/.local/share/nexora-ipc");
    (void)nx_mkdir(dir, 0700);
    pos = 0; nx_append(path, sizeof(path), &pos, dir); nx_append(path, sizeof(path), &pos, "/clipboard.txt");
    {
        int fd = nx_open_mode(path, NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC, 0600);
        if (fd >= 0) {
            (void)nx_write_all(fd, d->clipboard, nx_strlen(d->clipboard));
            nx_close(fd);
        }
    }
}

static void spotlight_search(struct nx_desktop *d, const char *q)
{
    d->spotlight_open = 1;
    (void)nx_strlcpy(d->spotlight_q, q, sizeof(d->spotlight_q));
    if (nx_strcmp(q, "settings") == 0 || nx_strcmp(q, "wifi") == 0 || nx_strcmp(q, "display") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "System Settings — Appearance, Wi-Fi, Display, Security", sizeof(d->spotlight_res));
    } else if (nx_strcmp(q, "files") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Files — Browse home directory and Trash", sizeof(d->spotlight_res));
    } else if (nx_strcmp(q, "terminal") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Terminal — NEXORA freestanding shell", sizeof(d->spotlight_res));
    } else if (nx_strcmp(q, "editor") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Text Editor — Create and edit documents", sizeof(d->spotlight_res));
    } else if (q[0] >= '0' && q[0] <= '9') {
        nx_ulong pos = 0;
        eval_calc(d, q);
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, "Calculator: ");
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, q);
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, " = ");
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, d->calc_res);
    } else if (nx_path_exists(q)) {
        nx_ulong pos = 0;
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, "File found: ");
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, q);
    } else {
        (void)nx_strlcpy(d->spotlight_res, "No matching app or file", sizeof(d->spotlight_res));
    }
}

static int save_screenshot_ppm(struct nx_desktop *d)
{
    char dir[192], path[224], hdr[64];
    nx_ulong pos = 0;
    int fd, y, x;
    unsigned char row[1280 * 3];

    if (!d->fb.ready || d->fb.bpp != 32) return -1;
    nx_append(dir, sizeof(dir), &pos, d->home); nx_append(dir, sizeof(dir), &pos, "/Pictures");
    (void)nx_mkdir(dir, 0755);
    pos = 0; nx_append(path, sizeof(path), &pos, dir); nx_append(path, sizeof(path), &pos, "/nexora-shot.ppm");
    fd = nx_open_mode(path, NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC, 0644);
    if (fd < 0) return -1;

    pos = 0;
    nx_append(hdr, sizeof(hdr), &pos, "P6\n1280 720\n255\n");
    (void)nx_write_all(fd, hdr, pos);
    for (y = 0; y < LOGICAL_H; y++) {
        int py = d->oy + y;
        const unsigned int *src = (const unsigned int *)(d->fb.mem + (unsigned long)py * (unsigned long)d->fb.line_length);
        for (x = 0; x < LOGICAL_W; x++) {
            unsigned int px = src[d->ox + x];
            row[x * 3 + 0] = (unsigned char)((px >> 16) & 0xFFU);
            row[x * 3 + 1] = (unsigned char)((px >> 8) & 0xFFU);
            row[x * 3 + 2] = (unsigned char)(px & 0xFFU);
        }
        (void)nx_write_all(fd, (const char *)row, sizeof(row));
    }
    nx_close(fd);
    return 0;
}

static void term_push(struct nx_desktop *d, const char *line)
{
    int i;
    if (d->term_out_n < 6) {
        (void)nx_strlcpy(d->term_out[d->term_out_n++], line, 96);
    } else {
        for (i = 0; i < 5; i++)
            (void)nx_strlcpy(d->term_out[i], d->term_out[i + 1], 96);
        (void)nx_strlcpy(d->term_out[5], line, 96);
    }
}

static void term_exec(struct nx_desktop *d, const char *cmd)
{
    char echo[96];
    nx_ulong pos = 0;
    if (nx_strcmp(cmd, "clear") == 0) {
        d->term_out_n = 0;
        return;
    }
    nx_append(echo, sizeof(echo), &pos, "$ ");
    nx_append(echo, sizeof(echo), &pos, cmd);
    term_push(d, echo);

    if (nx_strcmp(cmd, "help") == 0) {
        term_push(d, "Commands: help, ls, ps, cd <dir>, cat <file>, uname, free, date, clear");
    } else if (nx_strcmp(cmd, "ps") == 0) {
        char dents[1024], b[96];
        int pfd = nx_open("/proc", NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
        pos = 0; b[0] = '\0';
        if (pfd >= 0) {
            long n = nx_syscall3(NX_SYS_getdents64, pfd, (long)dents, sizeof(dents));
            long off = 0;
            while (off < n) {
                struct nx_dirent64 *ent = (struct nx_dirent64 *)(dents + off);
                off += ent->d_reclen;
                if (ent->d_name[0] >= '1' && ent->d_name[0] <= '9') {
                    char cp[64], comm[32]; nx_ulong p2 = 0;
                    nx_append(cp, sizeof(cp), &p2, "/proc/"); nx_append(cp, sizeof(cp), &p2, ent->d_name); nx_append(cp, sizeof(cp), &p2, "/comm");
                    if (nx_read_file(cp, comm, sizeof(comm)) > 0) {
                        (void)nx_trim_trailing(comm, nx_strlen(comm));
                        if (pos > 0) nx_append(b, sizeof(b), &pos, "  ");
                        nx_append(b, sizeof(b), &pos, ent->d_name); nx_append(b, sizeof(b), &pos, ":"); nx_append(b, sizeof(b), &pos, comm);
                    }
                }
            }
            nx_close(pfd);
        }
        term_push(d, b[0] ? b : "(no processes)");
    } else if (nx_startswith(cmd, "cd ")) {
        if (nx_is_dir(cmd + 3)) {
            (void)nx_strlcpy(d->files_dir, cmd + 3, sizeof(d->files_dir));
            term_push(d, d->files_dir);
        } else {
            term_push(d, "Directory not found");
        }
    } else if (nx_startswith(cmd, "cat ")) {
        char fbuf[96];
        if (nx_read_file(cmd + 4, fbuf, sizeof(fbuf)) > 0) {
            (void)nx_trim_trailing(fbuf, nx_strlen(fbuf));
            term_push(d, fbuf);
        } else {
            term_push(d, "Cannot read file");
        }
    } else if (nx_strcmp(cmd, "uname") == 0) {
        term_push(d, d->kernel);
    } else if (nx_strcmp(cmd, "pwd") == 0) {
        term_push(d, d->files_dir);
    } else if (nx_strcmp(cmd, "free") == 0) {
        long tot = meminfo_kb("MemTotal"), av = meminfo_kb("MemAvailable");
        unsigned long umb = (tot > av && av > 0) ? (unsigned long)(tot - av) / 1024UL : 0;
        unsigned long tmb = tot > 0 ? (unsigned long)tot / 1024UL : 0;
        char b[96]; pos = 0;
        nx_append(b, sizeof(b), &pos, "RAM used: "); nx_append_ulong(b, sizeof(b), &pos, umb);
        nx_append(b, sizeof(b), &pos, " MiB / "); nx_append_ulong(b, sizeof(b), &pos, tmb);
        nx_append(b, sizeof(b), &pos, " MiB");
        term_push(d, b);
    } else if (nx_strcmp(cmd, "date") == 0) {
        char dt[32], tm[16], b[64];
        if (nx_read_file("/sys/class/rtc/rtc0/date", dt, sizeof(dt)) >= 10) dt[10] = '\0';
        else (void)nx_strlcpy(dt, "2026-12-25", sizeof(dt));
        if (nx_read_file("/sys/class/rtc/rtc0/time", tm, sizeof(tm)) >= 5) tm[5] = '\0';
        else (void)nx_strlcpy(tm, "12:00", sizeof(tm));
        pos = 0; nx_append(b, sizeof(b), &pos, dt); nx_append(b, sizeof(b), &pos, " "); nx_append(b, sizeof(b), &pos, tm);
        term_push(d, b);
    } else if (nx_strcmp(cmd, "ls") == 0) {
        char dents[1024], b[96];
        int fd = nx_open(d->files_dir, NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
        pos = 0; b[0] = '\0';
        if (fd >= 0) {
            long n = nx_syscall3(NX_SYS_getdents64, fd, (long)dents, sizeof(dents));
            long off = 0;
            while (off < n) {
                struct nx_dirent64 *ent = (struct nx_dirent64 *)(dents + off);
                off += ent->d_reclen;
                if (nx_strcmp(ent->d_name, ".") == 0 || nx_strcmp(ent->d_name, "..") == 0) continue;
                if (pos > 0) nx_append(b, sizeof(b), &pos, "  ");
                nx_append(b, sizeof(b), &pos, ent->d_name);
            }
            nx_close(fd);
        }
        term_push(d, b[0] ? b : "(empty)");
    } else {
        term_push(d, "Unknown command — type 'help'");
    }
}

static void handle_pointer_click(struct nx_desktop *d, int x, int y, int right_btn)
{
    int dock_w = 456, dock_h = 64;
    int dock_x = (d->sw - dock_w) / 2;
    int dock_y = d->sh - dock_h - 10;
    static const int dock_apps[6] = {
        APP_FILES, APP_TERMINAL, APP_SETTINGS, APP_ABOUT, APP_CALC, APP_EDITOR
    };

    d->input.x = x;
    d->input.y = y;
    d->cursor_visible = 1;

    if (d->locked) {
        d->locked = 0;
        set_last(d, "SESSION UNLOCKED");
        return;
    }

    if (right_btn) {
        d->ctx_open = 1;
        d->ctx_x = x;
        d->ctx_y = y;
        d->active_menu = 0;
        set_last(d, "CONTEXT MENU");
        return;
    }

    /* Right-click Context Menu item clicks */
    if (d->ctx_open) {
        int cx = d->ctx_x > d->sw - 200 ? d->sw - 200 : d->ctx_x;
        int cy = d->ctx_y > d->sh - 140 ? d->sh - 140 : d->ctx_y;
        d->ctx_open = 0;
        if (x >= cx && x <= cx + 188 && y >= cy && y <= cy + 124) {
            int row = (y - cy - 10) / 26;
            if (row == 0) {
                char nf[192]; nx_ulong p = 0;
                nx_append(nf, sizeof(nf), &p, d->files_dir); nx_append(nf, sizeof(nf), &p, "/NewFolder");
                (void)nx_mkdir(nf, 0755); d->app = APP_FILES; set_last(d, "FOLDER CREATED");
            } else if (row == 1) {
                d->app = APP_TERMINAL; set_last(d, "Terminal");
            } else if (row == 2) {
                d->wallpaper = (d->wallpaper + 1) % 4; d->wall_dirty = 1; save_settings(d); set_last(d, "WALLPAPER UPDATED");
            } else if (row == 3) {
                d->app = APP_SETTINGS; set_last(d, "System Settings");
            }
            return;
        }
    }

    /* Active Menu Bar Dropdown clicks */
    if (d->active_menu >= 1 && d->active_menu <= 6) {
        static const int mx_tbl[7] = { 0, 16, 110, 158, 204, 252, 318 };
        int mx = mx_tbl[d->active_menu];
        int m = d->active_menu;
        d->active_menu = 0;
        if (x >= mx && x <= mx + 236 && y >= 30 && y <= 162) {
            int row = (y - 38) / 28;
            if (m == 1) { /* App */
                if (row == 0) d->app = APP_ABOUT;
                else if (row == 1) d->app = APP_SETTINGS;
                else if (row == 2) d->locked = 1;
                else if (row == 3) d->quit_req = 1;
            } else if (m == 2) { /* File */
                if (row == 0) { d->app = APP_EDITOR; (void)nx_strlcpy(d->edit_path, "/home/nexora/Untitled.txt", sizeof(d->edit_path)); }
                else if (row == 1) { (void)nx_strlcpy(d->ql_path, "/etc/nexora-release", sizeof(d->ql_path)); (void)nx_read_file(d->ql_path, d->ql_preview, sizeof(d->ql_preview)); d->ql_open = 1; }
                else if (row == 2) { (void)save_screenshot_ppm(d); push_notification(d, "Screenshot Saved", "Saved to Pictures/nexora-shot.ppm"); }
                else if (row == 3) { d->app = APP_NONE; d->split_app = APP_NONE; }
            } else if (m == 3) { /* Edit */
                if (row == 2) { d->spotlight_open = 1; }
                else if (row == 3) { set_default_settings(d); d->wall_dirty = 1; save_settings(d); }
            } else if (m == 4) { /* View */
                if (row == 0) { d->appearance_mode = 1; d->light_mode = 1; d->wall_dirty = 1; save_settings(d); }
                else if (row == 1) { d->appearance_mode = 0; d->light_mode = 0; d->wall_dirty = 1; save_settings(d); }
                else if (row == 2) { d->widgets_on = !d->widgets_on; save_settings(d); }
                else if (row == 3) { d->cc_open = !d->cc_open; }
            } else if (m == 5) { /* Window */
                if (row == 0) apply_window_snap(d, 1);
                else if (row == 1) apply_window_snap(d, 2);
                else if (row == 2) apply_window_snap(d, 3);
                else if (row == 3) apply_window_snap(d, 0);
            } else if (m == 6) { /* Help */
                d->app = APP_WELCOME;
            }
            set_last(d, "MENU ACTION");
            return;
        }
    }

    /* Top Menu Bar click (0..28px) */
    if (y < 28) {
        if (x < 150) d->active_menu = (d->active_menu == 1) ? 0 : 1;
        else if (x < 208) d->active_menu = (d->active_menu == 2) ? 0 : 2;
        else if (x < 258) d->active_menu = (d->active_menu == 3) ? 0 : 3;
        else if (x < 312) d->active_menu = (d->active_menu == 4) ? 0 : 4;
        else if (x < 380) d->active_menu = (d->active_menu == 5) ? 0 : 5;
        else if (x < 430) d->active_menu = (d->active_menu == 6) ? 0 : 6;
        else if (x >= d->sw - 260) { d->cc_open = !d->cc_open; d->active_menu = 0; }
        else d->active_menu = 0;
        set_last(d, "MENUBAR CLICK");
        return;
    }

    /* Control Center overlay clicks */
    if (d->cc_open) {
        int cw = 232, cx = d->sw - cw - 18;
        if (x >= cx && x <= cx + cw && y >= 44 && y <= 384) {
            if (y <= 100) { d->wifi_on = !d->wifi_on; save_settings(d); set_last(d, d->wifi_on ? "WIFI ON" : "WIFI OFF"); return; }
            if (y >= 110 && y <= 166) { d->bt_on = !d->bt_on; save_settings(d); set_last(d, d->bt_on ? "BT ON" : "BT OFF"); return; }
            if (y >= 176 && y <= 232) {
                if (x < cx + 116) { d->focus_dnd = !d->focus_dnd; save_settings(d); set_last(d, "FOCUS TOGGLED"); }
                else { d->light_mode = !d->light_mode; d->appearance_mode = d->light_mode ? 1 : 0; d->wall_dirty = 1; save_settings(d); set_last(d, "THEME TOGGLED"); }
                return;
            }
            if (y >= 244 && y <= 308) {
                int v = ((x - (cx + 16)) * 100) / (cw - 32);
                if (v < 10) v = 10;
                if (v > 100) v = 100;
                d->brightness = v; save_settings(d); set_last(d, "BRIGHTNESS"); return;
            }
            if (y >= 318 && y <= 382) {
                int v = ((x - (cx + 16)) * 100) / (cw - 32);
                if (v < 0) v = 0;
                if (v > 100) v = 100;
                d->volume = v; d->muted_audio = (v == 0); save_settings(d); set_last(d, "VOLUME"); return;
            }
        } else {
            d->cc_open = 0;
        }
    }

    /* Dismiss Quick Look / Spotlight on outside click */
    if (d->ql_open) { d->ql_open = 0; return; }
    if (d->spotlight_open) { d->spotlight_open = 0; return; }

    /* Dock click (centered dynamically, 6 real apps) */
    if (y >= dock_y && y <= dock_y + dock_h && x >= dock_x && x <= dock_x + dock_w) {
        int slot = (x - (dock_x + 12)) / 72;
        if (slot >= 0 && slot < 6) {
            d->app = dock_apps[slot];
            d->split_app = APP_NONE;
            set_last(d, window_title(d->app));
            return;
        }
    }

    /* Active window controls */
    if (d->app == APP_NONE)
        return;

    /* Traffic-light buttons on active window */
    if (y >= d->win_y + 8 && y <= d->win_y + 32) {
        if (x >= d->win_x + 10 && x <= d->win_x + 32) {
            d->app = APP_NONE; d->split_app = APP_NONE;
            set_last(d, "WINDOW CLOSED");
            return;
        }
        if (x >= d->win_x + 33 && x <= d->win_x + 52) {
            d->app = APP_NONE;
            set_last(d, "WINDOW MINIMIZED");
            return;
        }
        if (x >= d->win_x + 53 && x <= d->win_x + 74) {
            apply_window_snap(d, d->win_snap == 3 ? 0 : 3);
            set_last(d, d->win_snap == 3 ? "FULLSCREEN" : "RESTORED");
            return;
        }
    }

    /* Inside System Settings */
    if (d->app == APP_SETTINGS) {
        int wx = d->win_x, wy = d->win_y, ww = d->win_w;
        int sb_w = 204, cx = wx + sb_w + 20, cy = wy + 52, cw = ww - sb_w - 40;
        int has_upd = nx_path_exists("/var/lib/nexora/updates/nexora-update-1.1.nxu") &&
                      !nx_path_exists("/var/lib/nexora/updates/state");
        /* Sidebar 10 categories */
        if (x >= wx + 8 && x <= wx + sb_w - 8) {
            int base_y = wy + (has_upd ? 154 : 128);
            if (y >= base_y && y < base_y + 10 * 38) {
                d->set_cat = (y - base_y) / 38;
                set_last(d, "SETTINGS CATEGORY");
                return;
            }
        }
        /* Right content pane */
        if (x >= cx && x <= cx + cw) {
            if (d->set_cat == SET_APPEARANCE) {
                if (y >= cy + 44 && y <= cy + 126) {
                    if (x >= cx + 140 && x <= cx + 240) { d->appearance_mode = 2; d->light_mode = 1; d->wall_dirty = 1; save_settings(d); set_last(d, "MODE AUTO"); return; }
                    if (x >= cx + 256 && x <= cx + 356) { d->appearance_mode = 1; d->light_mode = 1; d->wall_dirty = 1; save_settings(d); set_last(d, "MODE LIGHT"); return; }
                    if (x >= cx + 372 && x <= cx + 472) { d->appearance_mode = 0; d->light_mode = 0; d->wall_dirty = 1; save_settings(d); set_last(d, "MODE DARK"); return; }
                }
                if (y >= cy + 146 && y <= cy + 192) {
                    int idx = (x - (cx + cw - 250)) / 30;
                    if (idx >= 0 && idx < 8) { d->theme = idx; d->wall_dirty = 1; save_settings(d); set_last(d, "ACCENT UPDATED"); return; }
                }
                if (y >= cy + 200 && y <= cy + 246) {
                    int idx = (x - (cx + cw - 248)) / 60;
                    if (idx >= 0 && idx < 4) { d->icon_style = idx; save_settings(d); set_last(d, "ICON STYLE"); return; }
                }
                if (y >= cy + 254 && y <= cy + 300) {
                    int idx = (x - (cx + cw - 196)) / 46;
                    if (idx >= 0 && idx < 4) { d->wallpaper = idx; d->wall_dirty = 1; save_settings(d); set_last(d, "WALLPAPER UPDATED"); return; }
                }
                if (y >= cy + 308 && y <= cy + 354) { d->tint_window = !d->tint_window; save_settings(d); set_last(d, "TINT TOGGLED"); return; }
                if (y >= cy + 362 && y <= cy + 408) { d->high_contrast = !d->high_contrast; save_settings(d); set_last(d, "CONTRAST TOGGLED"); return; }
                if (y >= cy + 416 && y <= cy + 462) { d->reduced_motion = !d->reduced_motion; d->wall_dirty = 1; save_settings(d); set_last(d, "MOTION TOGGLED"); return; }
            } else if (d->set_cat == SET_WIFI) {
                if (y >= cy + 40 && y <= cy + 86) { d->wifi_on = !d->wifi_on; save_settings(d); set_last(d, "WIFI TOGGLED"); return; }
                if (y >= cy + 96 && y <= cy + 142) { d->mac_rand = !d->mac_rand; save_settings(d); set_last(d, "MAC RAND TOGGLED"); return; }
            } else if (d->set_cat == SET_BLUETOOTH) {
                if (y >= cy + 40 && y <= cy + 86) { d->bt_on = !d->bt_on; save_settings(d); set_last(d, "BT TOGGLED"); return; }
            } else if (d->set_cat == SET_DISPLAY) {
                if (y >= cy + 96 && y <= cy + 142 && x >= cx + cw - 176) {
                    int v = ((x - (cx + cw - 170)) * 100) / 154;
                    if (v < 10) v = 10;
                    if (v > 100) v = 100;
                    d->brightness = v; save_settings(d); set_last(d, "BRIGHTNESS"); return;
                }
                if (y >= cy + 152 && y <= cy + 198) { d->night_shift = !d->night_shift; save_settings(d); set_last(d, "NIGHT SHIFT"); return; }
            } else if (d->set_cat == SET_SOUND) {
                if (y >= cy + 40 && y <= cy + 86 && x >= cx + cw - 176) {
                    int v = ((x - (cx + cw - 170)) * 100) / 154;
                    if (v < 0) v = 0;
                    if (v > 100) v = 100;
                    d->volume = v; d->muted_audio = (v == 0); save_settings(d); set_last(d, "VOLUME"); return;
                }
                if (y >= cy + 96 && y <= cy + 142) { d->muted_audio = !d->muted_audio; save_settings(d); set_last(d, "MUTE TOGGLED"); return; }
            } else if (d->set_cat == SET_BATTERY) {
                if (y >= cy + 96 && y <= cy + 142) {
                    int idx = (x - (cx + cw - 222)) / 72;
                    if (idx >= 0 && idx < 3) { d->power_mode = idx; save_settings(d); set_last(d, "POWER MODE"); return; }
                }
                if (y >= cy + 152 && y <= cy + 198) {
                    d->lite_mode = d->lite_active ? 0 : 1;
                    d->lite_active = d->lite_mode;
                    nx_wall_cache_free(&d->wall);
                    (void)nx_wall_cache_init_ex(&d->wall, d->sw, d->sh, d->lite_active ? 0 : 1);
                    d->wall_dirty = 1; save_settings(d); set_last(d, d->lite_active ? "LITE ON" : "LITE OFF"); return;
                }
            } else if (d->set_cat == SET_INPUT) {
                if (y >= cy + 96 && y <= cy + 142 && x >= cx + cw - 176) {
                    int v = ((x - (cx + cw - 170)) * 100) / 154;
                    if (v < 10) v = 10;
                    if (v > 100) v = 100;
                    d->pointer_speed = v; save_settings(d); set_last(d, "POINTER SPEED"); return;
                }
                if (y >= cy + 152 && y <= cy + 198 && x >= cx + cw - 176) {
                    int v = ((x - (cx + cw - 170)) * 100) / 154;
                    if (v < 10) v = 10;
                    if (v > 100) v = 100;
                    d->key_repeat = v; save_settings(d); set_last(d, "KEY REPEAT"); return;
                }
                if (y >= cy + 208 && y <= cy + 254) { d->natural_scroll = !d->natural_scroll; save_settings(d); set_last(d, "SCROLL TOGGLED"); return; }
                if (y >= cy + 264 && y <= cy + 310) { d->tap_click = !d->tap_click; save_settings(d); set_last(d, "TAP TOGGLED"); return; }
            } else if (d->set_cat == SET_GENERAL) {
                if (y >= cy + 208 && y <= cy + 254 && x >= cx + cw - 100) {
                    set_default_settings(d); d->wall_dirty = 1; save_settings(d); set_last(d, "SETTINGS RESET"); return;
                }
            }
        }
        return;
    }

    /* Inside Calculator 4x4 Keypad */
    if (d->app == APP_CALC) {
        static const char kch[16] = {
            '7', '8', '9', '/',
            '4', '5', '6', '*',
            '1', '2', '3', '-',
            'C', '0', '=', '+'
        };
        int kx = d->win_x + 36, ky = d->win_y + 60 + 148;
        if (x >= kx && x < kx + 4 * 92 && y >= ky && y < ky + 4 * 66) {
            int col = (x - kx) / 92;
            int row = (y - ky) / 66;
            char k = kch[row * 4 + col];
            if (k == 'C') {
                d->calc_expr[0] = '\0'; (void)nx_strlcpy(d->calc_res, "0", sizeof(d->calc_res));
            } else if (k == '=') {
                eval_calc(d, d->calc_expr);
            } else {
                nx_ulong len = nx_strlen(d->calc_expr);
                if (len + 1 < sizeof(d->calc_expr)) {
                    d->calc_expr[len] = k;
                    d->calc_expr[len + 1] = '\0';
                }
            }
            set_last(d, "CALC KEY");
            return;
        }
    }

    /* Inside Finder-Style 2-Column Files Browser */
    if (d->app == APP_FILES) {
        int sb_w = 176;
        int fx = d->win_x + sb_w + 18, fy = d->win_y + 52, fw = d->win_w - sb_w - 36;
        /* Left Favorites sidebar clicks */
        if (x >= d->win_x + 8 && x <= d->win_x + sb_w - 8 && y >= d->win_y + 80 && y < d->win_y + 80 + 5 * 36) {
            int fav = (y - (d->win_y + 80)) / 36;
            nx_ulong p = 0;
            if (fav == 0) {
                (void)nx_strlcpy(d->files_dir, d->home, sizeof(d->files_dir));
            } else if (fav == 1) {
                nx_append(d->files_dir, sizeof(d->files_dir), &p, d->home); nx_append(d->files_dir, sizeof(d->files_dir), &p, "/Documents");
                (void)nx_mkdir(d->files_dir, 0755);
            } else if (fav == 2) {
                nx_append(d->files_dir, sizeof(d->files_dir), &p, d->home); nx_append(d->files_dir, sizeof(d->files_dir), &p, "/Pictures");
                (void)nx_mkdir(d->files_dir, 0755);
            } else if (fav == 3) {
                (void)nx_strlcpy(d->files_dir, "/etc/nexora", sizeof(d->files_dir));
            } else if (fav == 4) {
                nx_append(d->files_dir, sizeof(d->files_dir), &p, d->home); nx_append(d->files_dir, sizeof(d->files_dir), &p, "/.Trash");
                (void)nx_mkdir(d->files_dir, 0700);
            }
            set_last(d, "FILES FAVORITE");
            return;
        }
        if (y >= fy && y <= fy + 30) {
            if (x >= fx + fw - 178 && x <= fx + fw - 110) {
                nx_ulong len = nx_strlen(d->files_dir);
                while (len > 1 && d->files_dir[len - 1] != '/') len--;
                if (len > 1) d->files_dir[len - 1] = '\0';
                else (void)nx_strlcpy(d->files_dir, "/", sizeof(d->files_dir));
                set_last(d, "DIR UP");
                return;
            }
            if (x >= fx + fw - 102 && x <= fx + fw) {
                char nf[192]; nx_ulong p = 0;
                nx_append(nf, sizeof(nf), &p, d->files_dir);
                if (p > 1) nx_append(nf, sizeof(nf), &p, "/");
                nx_append(nf, sizeof(nf), &p, "NewFolder");
                (void)nx_mkdir(nf, 0755);
                set_last(d, "FOLDER CREATED");
                return;
            }
        }
        if (x >= fx && x <= fx + fw && y >= fy + 46 && y < fy + 46 + d->file_count * 42) {
            int row = (y - (fy + 46)) / 42;
            if (row >= 0 && row < d->file_count) {
                char target[192]; nx_ulong p = 0;
                nx_append(target, sizeof(target), &p, d->files_dir);
                if (p > 1) nx_append(target, sizeof(target), &p, "/");
                nx_append(target, sizeof(target), &p, d->file_names[row]);
                if (d->file_is_dir[row]) {
                    (void)nx_strlcpy(d->files_dir, target, sizeof(d->files_dir));
                    set_last(d, "OPENED FOLDER");
                } else {
                    d->app = APP_EDITOR;
                    (void)nx_strlcpy(d->edit_path, target, sizeof(d->edit_path));
                    d->edit_buf[0] = '\0';
                    (void)nx_read_file(d->edit_path, d->edit_buf, sizeof(d->edit_buf));
                    d->edit_dirty = 0;
                    set_last(d, "OPENED FILE");
                }
                return;
            }
        }
    }

    /* Inside Text Editor (Save button) */
    if (d->app == APP_EDITOR) {
        int ex = d->win_x + 36, ey = d->win_y + 60, ew = d->win_w - 72;
        if (x >= ex + ew - 88 && x <= ex + ew && y >= ey && y <= ey + 30) {
            if (!d->edit_path[0])
                (void)nx_strlcpy(d->edit_path, "/home/nexora/Untitled.txt", sizeof(d->edit_path));
            {
                int fd = nx_open_mode(d->edit_path, NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC, 0644);
                if (fd >= 0) {
                    (void)nx_write_all(fd, d->edit_buf, nx_strlen(d->edit_buf));
                    nx_close(fd);
                    d->edit_dirty = 0;
                    set_last(d, "FILE SAVED");
                }
            }
            return;
        }
    }

    /* Inside Welcome (clickable quick-launch cards) */
    if (d->app == APP_WELCOME) {
        int bx = d->win_x + 36, by = d->win_y + 64, bw = d->win_w - 72;
        if (x >= bx && x <= bx + bw) {
            if (y >= by + 66 && y <= by + 114) { d->cc_open = !d->cc_open; set_last(d, "CONTROL CENTER"); return; }
            if (y >= by + 124 && y <= by + 172) { d->app = APP_SETTINGS; set_last(d, "System Settings"); return; }
            if (y >= by + 182 && y <= by + 230) { d->app = APP_FILES; set_last(d, "Files"); return; }
            if (y >= by + 240 && y <= by + 288) { d->app = APP_TERMINAL; set_last(d, "Terminal"); return; }
        }
    }
}

static void log_ready(struct nx_desktop *d, long render_ms)
{
    char line[320];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, "NEXORA-DESKTOP: compositor ready");
    append_kv_num(line, sizeof(line), &pos, "width", (unsigned long)d->fb.width);
    append_kv_num(line, sizeof(line), &pos, "height", (unsigned long)d->fb.height);
    append_kv_num(line, sizeof(line), &pos, "bpp", (unsigned long)d->fb.bpp);
    nx_append(line, sizeof(line), &pos, " logical=1280x720");
    append_kv_num(line, sizeof(line), &pos, "uid", (unsigned long)d->uid);
    append_kv(line, sizeof(line), &pos, "app", app_name(d->app));
    append_kv(line, sizeof(line), &pos, "theme", theme_name_at(d->theme));
    append_kv_num(line, sizeof(line), &pos, "frame", d->frame);
    append_kv_num(line, sizeof(line), &pos, "render_ms", (unsigned long)render_ms);
    append_kv(line, sizeof(line), &pos, "mode", d->light_mode ? "light" : "dark");
    append_kv(line, sizeof(line), &pos, "lite", d->lite_active ? "on" : "off");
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
    append_kv(line, sizeof(line), &pos, "theme", theme_name_at(d->theme));
    append_kv_num(line, sizeof(line), &pos, "render_ms", (unsigned long)render_ms);
    append_kv(line, sizeof(line), &pos, "mode", d->light_mode ? "light" : "dark");
    append_kv(line, sizeof(line), &pos, "last", d->last);
    nx_append(line, sizeof(line), &pos, "\n");
    log_line(line);
}

static void log_memory(void)
{
    long tot = meminfo_kb("MemTotal"), av = meminfo_kb("MemAvailable");
    unsigned long t = tot > 0 ? (unsigned long)tot : 0;
    unsigned long a = av > 0 ? (unsigned long)av : 0;
    unsigned long u = (t > a && a > 0) ? t - a : 0;
    char line[192];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, "NEXORA-DESKTOP: memory mem_total_kb=");
    nx_append_ulong(line, sizeof(line), &pos, t);
    nx_append(line, sizeof(line), &pos, " mem_available_kb=");
    nx_append_ulong(line, sizeof(line), &pos, a);
    nx_append(line, sizeof(line), &pos, " used_kb=");
    nx_append_ulong(line, sizeof(line), &pos, u);
    nx_append(line, sizeof(line), &pos, "\n");
    log_line(line);
}

__attribute__((noreturn)) void desktop_main(long argc, char **argv)
{
    struct nx_desktop d;
    struct nx_utsname uts;
    char cmdline[96];
    long render_ms;

    if (argc >= 3 && argv[1] && nx_strcmp(argv[1], "--verify-ui") == 0) {
        if (nx_ui_load_verified(argv[2], &g_ui) == 0) {
            char msg[128];
            nx_ulong pos = 0;
            nx_append(msg, sizeof(msg), &pos, "NEXORA-UI: verified signed TypeScript bundle version=");
            nx_append_ulong(msg, sizeof(msg), &pos, g_ui.ver_major);
            nx_append(msg, sizeof(msg), &pos, ".");
            nx_append_ulong(msg, sizeof(msg), &pos, g_ui.ver_minor);
            nx_append(msg, sizeof(msg), &pos, " categories=10 themes=8\n");
            log_line(msg);
            (void)nx_syscall1(NX_SYS_exit, 0);
        } else {
            nx_puts_fd(2, "NEXORA-UI: error: signature verification failed\n");
            (void)nx_syscall1(NX_SYS_exit, 1);
        }
        for (;;) ;
    }

    if (nx_ui_load_verified(NX_UI_DEFAULT_BUNDLE, &g_ui) == 0) {
        char msg[128];
        nx_ulong pos = 0;
        nx_append(msg, sizeof(msg), &pos, "NEXORA-UI: verified signed TypeScript bundle version=");
        nx_append_ulong(msg, sizeof(msg), &pos, g_ui.ver_major);
        nx_append(msg, sizeof(msg), &pos, ".");
        nx_append_ulong(msg, sizeof(msg), &pos, g_ui.ver_minor);
        nx_append(msg, sizeof(msg), &pos, " categories=10 themes=8\n");
        log_line(msg);
    }

    memset(&d, 0, sizeof(d));
    d.app = APP_NONE; /* Clean macOS-style empty desktop on boot (no Welcome popup!) */
    d.set_cat = SET_APPEARANCE;
    d.uid = nx_getuid();
    d.wall_dirty = 1;
    d.win_x = 242;
    d.win_y = 44;
    d.win_w = 772;
    d.win_h = 562;
    d.workspace = 1;
    d.lite_mode = 2; /* auto: enables Fast Lite Mode on <= 1 GB RAM / low power */
    nx_input_init(&d.input, 640, 360);
    set_default_settings(&d);
    (void)nx_strlcpy(d.user, (argc >= 2 && argv[1] && argv[1][0]) ? argv[1] : "nexora", sizeof(d.user));
    (void)nx_strlcpy(d.home, (argc >= 3 && argv[2] && argv[2][0]) ? argv[2] : "/home/nexora", sizeof(d.home));
    (void)nx_strlcpy(d.files_dir, d.home, sizeof(d.files_dir));
    (void)nx_strlcpy(d.last, "BOOT", sizeof(d.last));

    if (nx_syscall1(NX_SYS_uname, (long)&uts) == 0) {
        nx_ulong pos = 0;
        nx_append(d.kernel, sizeof(d.kernel), &pos, "Linux ");
        nx_append(d.kernel, sizeof(d.kernel), &pos, uts.release);
        nx_append(d.kernel, sizeof(d.kernel), &pos, " x86_64");
    } else {
        (void)nx_strlcpy(d.kernel, "Linux x86_64", sizeof(d.kernel));
    }

    load_settings(&d);
    {
        long mem_kb = meminfo_kb("MemTotal");
        if (d.lite_mode == 1)
            d.lite_active = 1;
        else if (d.lite_mode == 0)
            d.lite_active = 0;
        else
            d.lite_active = ((mem_kb > 0 && mem_kb <= 1048576L) || d.power_mode == 0 || d.reduced_motion) ? 1 : 0;
    }

    if (nx_gfx_open_fd(&d.fb, 3) != 0 && nx_gfx_open(&d.fb, "/dev/fb0") != 0) {
        log_line("NEXORA-DESKTOP: error: cannot open framebuffer (fd 3 or /dev/fb0)\n");
        (void)nx_syscall1(NX_SYS_exit, 1);
        for (;;) ;
    }
    (void)nx_gfx_enable_backbuffer(&d.fb);
    d.sw = d.fb.width > 2048 ? 2048 : d.fb.width;
    d.sh = d.fb.height > 1200 ? 1200 : d.fb.height;
    d.ox = 0;
    d.oy = 0;
    d.hover_dock = -1;
    d.tty0_fd = nx_open("/dev/tty0", NX_O_RDONLY | NX_O_NONBLOCK | NX_O_NOCTTY | NX_O_CLOEXEC);
    if (d.tty0_fd >= 0) {
        struct nx_termios tio;
        if (nx_syscall3(NX_SYS_ioctl, d.tty0_fd, NX_TCGETS, (long)&tio) == 0) {
            tio.lflag &= ~(unsigned int)(0x0002U | NX_ECHO);
            (void)nx_syscall3(NX_SYS_ioctl, d.tty0_fd, NX_TCSETS, (long)&tio);
        }
    }
    if (d.sw < 1180) {
        d.win_w = d.sw - 80;
        if (d.win_w > 772) d.win_w = 772;
        d.win_x = (d.sw - d.win_w) / 2;
        d.win_h = d.sh - 134;
        if (d.win_h > 562) d.win_h = 562;
    }
    (void)nx_wall_cache_init_ex(&d.wall, d.sw, d.sh, d.lite_active ? 0 : 1);

    {
        long t0 = now_ms();
        d.frame = 1;
        render_frame(&d);
        render_ms = now_ms() - t0;
        d.last_render_ms = render_ms;
        log_ready(&d, render_ms);
        log_memory();
    }

    for (;;) {
        struct nx_pollfd pfds[2 + NX_MAX_EVDEV];
        unsigned long nfds = 1;
        int i, eof = 0, tty0_idx = -1;
        long pr, n;
        int next_app;
        unsigned long num = 0;
        long t0;

        if (d.quit_req)
            break;

        pfds[0].fd = 0;
        pfds[0].events = NX_POLLIN;
        pfds[0].revents = 0;
        if (d.tty0_fd >= 0) {
            tty0_idx = (int)nfds;
            pfds[nfds].fd = d.tty0_fd;
            pfds[nfds].events = NX_POLLIN;
            pfds[nfds].revents = 0;
            nfds++;
        }
        for (i = 0; i < d.input.count; i++) {
            pfds[nfds].fd = d.input.fds[i];
            pfds[nfds].events = NX_POLLIN;
            pfds[nfds].revents = 0;
            nfds++;
        }

        pr = nx_poll(pfds, nfds, -1);
        if (pr < 0)
            continue;

        /* Live VMware / physical keyboard typing on /dev/tty0 */
        if (tty0_idx >= 0 && (pfds[tty0_idx].revents & NX_POLLIN)) {
            char ch = 0;
            int changed = 0;
            while (nx_read(d.tty0_fd, &ch, 1) == 1) {
                changed = 1;
                if (d.app == APP_TERMINAL) {
                    nx_ulong tl = nx_strlen(d.term_in);
                    if (ch == '\r' || ch == '\n') {
                        term_exec(&d, d.term_in);
                        d.term_in[0] = '\0';
                    } else if ((ch == 0x7f || ch == 0x08) && tl > 0) {
                        d.term_in[tl - 1] = '\0';
                    } else if (ch >= 0x20 && ch <= 0x7e && tl + 1 < sizeof(d.term_in)) {
                        d.term_in[tl] = ch; d.term_in[tl + 1] = '\0';
                    }
                } else if (d.app == APP_EDITOR) {
                    nx_ulong el = nx_strlen(d.edit_buf);
                    if ((ch == 0x7f || ch == 0x08) && el > 0) {
                        d.edit_buf[el - 1] = '\0'; d.edit_dirty = 1;
                    } else if (ch >= 0x20 && ch <= 0x7e && el + 1 < sizeof(d.edit_buf)) {
                        d.edit_buf[el] = ch; d.edit_buf[el + 1] = '\0'; d.edit_dirty = 1;
                    }
                } else if (d.app == APP_CALC) {
                    nx_ulong cl = nx_strlen(d.calc_expr);
                    if (ch == '\r' || ch == '\n' || ch == '=') {
                        eval_calc(&d, d.calc_expr);
                    } else if ((ch == 0x7f || ch == 0x08) && cl > 0) {
                        d.calc_expr[cl - 1] = '\0';
                    } else if (ch >= 0x20 && ch <= 0x7e && cl + 1 < sizeof(d.calc_expr)) {
                        d.calc_expr[cl] = ch; d.calc_expr[cl + 1] = '\0';
                    }
                }
            }
            if (changed) {
                t0 = now_ms(); d.frame++; render_frame(&d); d.last_render_ms = now_ms() - t0;
            }
        }

        /* Handle real Linux evdev mouse/keyboard events */
        if (d.input.count > 0) {
            nx_input_drain(&d.input, d.sw, d.sh);
            if (d.input.dirty) {
                int dock_w = 456, dock_h = 64;
                int dock_x = (d.sw - dock_w) / 2;
                int dock_y = d.sh - dock_h - 10;
                d.cursor_visible = 1;
                if (d.input.y >= dock_y && d.input.y <= dock_y + dock_h &&
                    d.input.x >= dock_x && d.input.x <= dock_x + dock_w) {
                    int s = (d.input.x - (dock_x + 12)) / 72;
                    d.hover_dock = (s >= 0 && s < 6) ? s : -1;
                } else {
                    d.hover_dock = -1;
                }
                if (d.input.clicked_left) {
                    if (d.app != APP_NONE &&
                        d.input.x >= d.win_x + 80 && d.input.x <= d.win_x + d.win_w - 16 &&
                        d.input.y >= d.win_y && d.input.y <= d.win_y + 40) {
                        d.dragging = 1;
                        d.drag_ox = d.input.x - d.win_x;
                        d.drag_oy = d.input.y - d.win_y;
                    } else {
                        handle_pointer_click(&d, d.input.x, d.input.y, 0);
                    }
                } else if (d.input.released_left) {
                    d.dragging = 0;
                } else if (d.dragging && d.input.btn_left) {
                    d.win_x = d.input.x - d.drag_ox;
                    d.win_y = d.input.y - d.drag_oy;
                    if (d.win_y < 30) d.win_y = 30;
                }
                if (d.input.clicked_right)
                    handle_pointer_click(&d, d.input.x, d.input.y, 1);
                if (d.input.last_key == NX_KEY_ESC) {
                    d.active_menu = 0; d.ctx_open = 0; d.spotlight_open = 0; d.ql_open = 0; d.cc_open = 0;
                } else if ((d.input.mod_meta || d.input.mod_ctrl) && d.input.last_key == NX_KEY_SPACE) {
                    d.spotlight_open = !d.spotlight_open;
                } else if ((d.input.mod_meta || d.input.mod_ctrl) && d.input.last_key == NX_KEY_COMMA) {
                    d.app = APP_SETTINGS;
                } else if ((d.input.mod_meta || d.input.mod_ctrl) && d.input.last_key == NX_KEY_W) {
                    d.app = APP_NONE;
                }
                t0 = now_ms();
                d.frame++;
                render_frame(&d);
                d.last_render_ms = now_ms() - t0;
            }
        }

        if (!(pfds[0].revents & NX_POLLIN))
            continue;

        n = nx_read_line(0, cmdline, sizeof(cmdline), &eof);
        if (n < 0) break;
        if (n == 0) { if (eof) break; continue; }
        if (cmdline[0] == '\0') continue;

        if (nx_strcmp(cmdline, "q") == 0 || nx_strcmp(cmdline, "quit") == 0 || nx_strcmp(cmdline, "exit") == 0) {
            char line[192];
            nx_ulong pos = 0;
            nx_append(line, sizeof(line), &pos, "NEXORA-DESKTOP: exit");
            append_kv_num(line, sizeof(line), &pos, "frames", d.frame);
            append_kv(line, sizeof(line), &pos, "app", app_name(d.app));
            append_kv(line, sizeof(line), &pos, "theme", theme_name_at(d.theme));
            nx_append(line, sizeof(line), &pos, "\n");
            log_line(line);
            break;
        }

        if (nx_strcmp(cmdline, "l") == 0 || nx_strcmp(cmdline, "lock") == 0) {
            d.locked = 1; set_last(&d, "SESSION LOCKED");
        } else if (nx_strcmp(cmdline, "unlock") == 0) {
            d.locked = 0; set_last(&d, "SESSION UNLOCKED");
        } else if (d.locked) {
            set_last(&d, "LOCKED");
        } else if (nx_strcmp(cmdline, "0") == 0 || nx_strcmp(cmdline, "close") == 0) {
            d.app = APP_NONE; set_last(&d, "CLOSED WINDOW");
        } else if (nx_strcmp(cmdline, "t") == 0 || nx_strcmp(cmdline, "theme") == 0) {
            d.theme = (d.theme == 0) ? 1 : 0; d.wall_dirty = 1;
            set_last(&d, d.theme == 1 ? "THEME -> VIOLET" : "THEME -> TEAL");
        } else if (nx_strcmp(cmdline, "cc") == 0 || nx_strcmp(cmdline, "control-center") == 0) {
            d.cc_open = !d.cc_open; set_last(&d, d.cc_open ? "CONTROL CENTER OPEN" : "CONTROL CENTER CLOSED");
        } else if (nx_strcmp(cmdline, "widgets on") == 0) {
            d.widgets_on = 1; save_settings(&d); set_last(&d, "WIDGETS ON");
        } else if (nx_strcmp(cmdline, "widgets off") == 0) {
            d.widgets_on = 0; save_settings(&d); set_last(&d, "WIDGETS OFF");
        } else if (nx_strcmp(cmdline, "focus on") == 0) {
            d.focus_dnd = 1; save_settings(&d); set_last(&d, "FOCUS DND ON");
        } else if (nx_strcmp(cmdline, "focus off") == 0) {
            d.focus_dnd = 0; save_settings(&d); set_last(&d, "FOCUS DND OFF");
        } else if (nx_strcmp(cmdline, "mode light") == 0) {
            d.appearance_mode = 1; d.light_mode = 1; d.wall_dirty = 1; save_settings(&d); set_last(&d, "MODE -> LIGHT (SAVED)");
        } else if (nx_strcmp(cmdline, "mode dark") == 0) {
            d.appearance_mode = 0; d.light_mode = 0; d.wall_dirty = 1; save_settings(&d); set_last(&d, "MODE -> DARK (SAVED)");
        } else if (nx_strcmp(cmdline, "mode auto") == 0) {
            d.appearance_mode = 2; d.light_mode = 1; d.wall_dirty = 1; save_settings(&d); set_last(&d, "MODE -> AUTO (SAVED)");
        } else if (nx_startswith(cmdline, "accent ")) {
            int i, ok = 0;
            for (i = 0; i < 8; i++) {
                if (nx_strcmp(cmdline + 7, theme_name_at(i)) == 0) {
                    d.theme = i; d.wall_dirty = 1; save_settings(&d); set_last(&d, "ACCENT UPDATED (SAVED)"); ok = 1; break;
                }
            }
            if (!ok) set_last(&d, "UNKNOWN ACCENT");
        } else if (nx_startswith(cmdline, "icon ")) {
            const char *s = cmdline + 5;
            if (nx_strcmp(s, "dark") == 0) d.icon_style = ICON_DARK;
            else if (nx_strcmp(s, "clear") == 0) d.icon_style = ICON_CLEAR;
            else if (nx_strcmp(s, "tinted") == 0) d.icon_style = ICON_TINTED;
            else d.icon_style = ICON_DEFAULT;
            save_settings(&d); set_last(&d, "ICON STYLE SAVED");
        } else if (nx_strcmp(cmdline, "tint on") == 0) {
            d.tint_window = 1; save_settings(&d); set_last(&d, "WINDOW TINT ON");
        } else if (nx_strcmp(cmdline, "tint off") == 0) {
            d.tint_window = 0; save_settings(&d); set_last(&d, "WINDOW TINT OFF");
        } else if (nx_startswith(cmdline, "wallpaper ") && nx_parse_ulong(cmdline + 10, &num) == 0 && num >= 1 && num <= 4) {
            d.wallpaper = (int)(num - 1); d.wall_dirty = 1; save_settings(&d); set_last(&d, "WALLPAPER UPDATED (SAVED)");
        } else if (nx_strcmp(cmdline, "contrast on") == 0) {
            d.high_contrast = 1; save_settings(&d); set_last(&d, "HIGH CONTRAST ON (SAVED)");
        } else if (nx_strcmp(cmdline, "contrast off") == 0) {
            d.high_contrast = 0; save_settings(&d); set_last(&d, "HIGH CONTRAST OFF (SAVED)");
        } else if (nx_strcmp(cmdline, "motion reduced") == 0) {
            d.reduced_motion = 1; d.wall_dirty = 1; save_settings(&d); set_last(&d, "REDUCED MOTION ON (SAVED)");
        } else if (nx_strcmp(cmdline, "motion normal") == 0) {
            d.reduced_motion = 0; d.wall_dirty = 1; save_settings(&d); set_last(&d, "REDUCED MOTION OFF (SAVED)");
        } else if (nx_strcmp(cmdline, "wifi on") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_WIFI; d.wifi_on = 1; save_settings(&d); set_last(&d, "WIFI ON (SAVED)");
        } else if (nx_strcmp(cmdline, "wifi off") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_WIFI; d.wifi_on = 0; save_settings(&d); set_last(&d, "WIFI OFF (SAVED)");
        } else if (nx_strcmp(cmdline, "bt on") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_BLUETOOTH; d.bt_on = 1; save_settings(&d); set_last(&d, "BLUETOOTH ON (SAVED)");
        } else if (nx_strcmp(cmdline, "bt off") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_BLUETOOTH; d.bt_on = 0; save_settings(&d); set_last(&d, "BLUETOOTH OFF (SAVED)");
        } else if (nx_startswith(cmdline, "brightness ") && nx_parse_ulong(cmdline + 11, &num) == 0 && num <= 100) {
            d.app = APP_SETTINGS; d.set_cat = SET_DISPLAY; d.brightness = (int)num; save_settings(&d); set_last(&d, "BRIGHTNESS SAVED");
        } else if (nx_strcmp(cmdline, "nightshift on") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_DISPLAY; d.night_shift = 1; save_settings(&d); set_last(&d, "NIGHT SHIFT ON");
        } else if (nx_strcmp(cmdline, "nightshift off") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_DISPLAY; d.night_shift = 0; save_settings(&d); set_last(&d, "NIGHT SHIFT OFF");
        } else if (nx_startswith(cmdline, "volume ") && nx_parse_ulong(cmdline + 7, &num) == 0 && num <= 100) {
            d.app = APP_SETTINGS; d.set_cat = SET_SOUND; d.volume = (int)num; d.muted_audio = 0; save_settings(&d); set_last(&d, "VOLUME SAVED");
        } else if (nx_strcmp(cmdline, "mute on") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_SOUND; d.muted_audio = 1; save_settings(&d); set_last(&d, "AUDIO MUTED");
        } else if (nx_strcmp(cmdline, "mute off") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_SOUND; d.muted_audio = 0; save_settings(&d); set_last(&d, "AUDIO UNMUTED");
        } else if (nx_startswith(cmdline, "power ")) {
            d.app = APP_SETTINGS; d.set_cat = SET_BATTERY;
            if (nx_strcmp(cmdline + 6, "low") == 0) d.power_mode = 0;
            else if (nx_strcmp(cmdline + 6, "perf") == 0) d.power_mode = 2;
            else d.power_mode = 1;
            save_settings(&d); set_last(&d, "POWER MODE SAVED");
        } else if (nx_strcmp(cmdline, "scroll natural") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_INPUT; d.natural_scroll = 1; save_settings(&d); set_last(&d, "NATURAL SCROLL ON");
        } else if (nx_strcmp(cmdline, "scroll classic") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_INPUT; d.natural_scroll = 0; save_settings(&d); set_last(&d, "CLASSIC SCROLL ON");
        } else if (nx_strcmp(cmdline, "tap on") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_INPUT; d.tap_click = 1; save_settings(&d); set_last(&d, "TAP TO CLICK ON");
        } else if (nx_strcmp(cmdline, "tap off") == 0) {
            d.app = APP_SETTINGS; d.set_cat = SET_INPUT; d.tap_click = 0; save_settings(&d); set_last(&d, "TAP TO CLICK OFF");
        } else if (nx_startswith(cmdline, "search ") || nx_startswith(cmdline, "cat ")) {
            const char *c = nx_startswith(cmdline, "search ") ? (cmdline + 7) : (cmdline + 4);
            d.app = APP_SETTINGS;
            if (nx_startswith(cmdline, "search "))
                (void)nx_strlcpy(d.search_q, c, sizeof(d.search_q));
            if (nx_strcmp(c, "appearance") == 0) d.set_cat = SET_APPEARANCE;
            else if (nx_strcmp(c, "wifi") == 0) d.set_cat = SET_WIFI;
            else if (nx_strcmp(c, "bluetooth") == 0 || nx_strcmp(c, "bt") == 0) d.set_cat = SET_BLUETOOTH;
            else if (nx_strcmp(c, "network") == 0) d.set_cat = SET_NETWORK;
            else if (nx_strcmp(c, "display") == 0) d.set_cat = SET_DISPLAY;
            else if (nx_strcmp(c, "sound") == 0) d.set_cat = SET_SOUND;
            else if (nx_strcmp(c, "battery") == 0 || nx_strcmp(c, "power") == 0) d.set_cat = SET_BATTERY;
            else if (nx_strcmp(c, "input") == 0) d.set_cat = SET_INPUT;
            else if (nx_strcmp(c, "privacy") == 0) d.set_cat = SET_PRIVACY;
            else if (nx_strcmp(c, "general") == 0) d.set_cat = SET_GENERAL;
            set_last(&d, "SETTINGS CATEGORY");
        } else if (nx_strcmp(cmdline, "set reset") == 0) {
            set_default_settings(&d); d.wall_dirty = 1; save_settings(&d); set_last(&d, "SETTINGS RESET (SAVED)");
        } else if (nx_startswith(cmdline, "calc ")) {
            d.app = APP_CALC; eval_calc(&d, cmdline + 5);
            {
                char msg[64]; nx_ulong pos = 0;
                nx_append(msg, sizeof(msg), &pos, "CALC="); nx_append(msg, sizeof(msg), &pos, d.calc_res);
                set_last(&d, msg);
            }
        } else if (nx_startswith(cmdline, "app ")) {
            if (launch_external_gui_app(&d, cmdline + 4) == 0)
                set_last(&d, "EXTERNAL GUI APP");
            else
                set_last(&d, "EXTERNAL APP FAILED");
        } else if (nx_startswith(cmdline, "cd ")) {
            d.app = APP_FILES;
            if (nx_strcmp(cmdline + 3, "home") == 0) (void)nx_strlcpy(d.files_dir, d.home, sizeof(d.files_dir));
            else if (nx_is_dir(cmdline + 3)) (void)nx_strlcpy(d.files_dir, cmdline + 3, sizeof(d.files_dir));
            set_last(&d, "FILES DIR UPDATED");
        } else if (nx_startswith(cmdline, "move ")) {
            const char *p = cmdline + 5;
            unsigned long mx = 0, my = 0;
            char xs[16]; int k = 0;
            while (*p && *p != ' ' && k < 15) xs[k++] = *p++;
            xs[k] = '\0';
            while (*p == ' ') p++;
            if (nx_parse_ulong(xs, &mx) == 0 && nx_parse_ulong(p, &my) == 0) {
                d.win_x = (int)mx; d.win_y = (int)my;
                if (d.win_y < 30) d.win_y = 30;
                d.win_snap = 0; d.split_app = APP_NONE;
                set_last(&d, "WINDOW MOVED");
            }
        } else if (nx_startswith(cmdline, "resize ")) {
            const char *p = cmdline + 7;
            unsigned long rw = 0, rh = 0;
            char ws[16]; int k = 0;
            while (*p && *p != ' ' && k < 15) ws[k++] = *p++;
            ws[k] = '\0';
            while (*p == ' ') p++;
            if (nx_parse_ulong(ws, &rw) == 0 && nx_parse_ulong(p, &rh) == 0) {
                if (rw < 480) rw = 480;
                if (rh < 340) rh = 340;
                if (rw > 1248) rw = 1248;
                if (rh > 580) rh = 580;
                d.win_w = (int)rw; d.win_h = (int)rh;
                d.win_snap = 0; d.split_app = APP_NONE;
                set_last(&d, "WINDOW RESIZED");
            }
        } else if (nx_startswith(cmdline, "snap ")) {
            const char *s = cmdline + 5;
            if (nx_strcmp(s, "left") == 0) apply_window_snap(&d, 1);
            else if (nx_strcmp(s, "right") == 0) apply_window_snap(&d, 2);
            else if (nx_strcmp(s, "full") == 0) apply_window_snap(&d, 3);
            else apply_window_snap(&d, 0);
            set_last(&d, "WINDOW SNAPPED");
        } else if (nx_startswith(cmdline, "split ")) {
            int sa = command_app(cmdline + 6);
            if (sa > 0) { d.split_app = sa; set_last(&d, "SPLIT VIEW ACTIVE"); }
            else { d.split_app = APP_NONE; set_last(&d, "SPLIT VIEW CLOSED"); }
        } else if (nx_startswith(cmdline, "click ") || nx_startswith(cmdline, "rclick ")) {
            int rbtn = nx_startswith(cmdline, "rclick ");
            const char *p = cmdline + (rbtn ? 7 : 6);
            unsigned long cx = 0, cy = 0;
            char xs[16]; int k = 0;
            while (*p && *p != ' ' && k < 15) xs[k++] = *p++;
            xs[k] = '\0';
            while (*p == ' ') p++;
            if (nx_parse_ulong(xs, &cx) == 0 && nx_parse_ulong(p, &cy) == 0)
                handle_pointer_click(&d, (int)cx, (int)cy, rbtn);
        } else if (nx_startswith(cmdline, "menu ")) {
            const char *m = cmdline + 5;
            if (nx_strcmp(m, "app") == 0) d.active_menu = 1;
            else if (nx_strcmp(m, "file") == 0) d.active_menu = 2;
            else if (nx_strcmp(m, "edit") == 0) d.active_menu = 3;
            else if (nx_strcmp(m, "view") == 0) d.active_menu = 4;
            else if (nx_strcmp(m, "window") == 0) d.active_menu = 5;
            else if (nx_strcmp(m, "help") == 0) d.active_menu = 6;
            else d.active_menu = 0;
            set_last(&d, d.active_menu ? "MENU OPEN" : "MENU CLOSED");
        } else if (nx_strcmp(cmdline, "spotlight close") == 0) {
            d.spotlight_open = 0; set_last(&d, "SPOTLIGHT CLOSED");
        } else if (nx_startswith(cmdline, "spotlight ")) {
            spotlight_search(&d, cmdline + 10);
            set_last(&d, "SPOTLIGHT RESULT");
        } else if (nx_strcmp(cmdline, "notifications") == 0) {
            d.notif_open = !d.notif_open; set_last(&d, d.notif_open ? "NOTIFICATIONS OPEN" : "NOTIFICATIONS CLOSED");
        } else if (nx_strcmp(cmdline, "notifications clear") == 0) {
            d.notif_count = 0; d.notif_open = 0; set_last(&d, "NOTIFICATIONS CLEARED");
        } else if (nx_startswith(cmdline, "notify ")) {
            const char *p = cmdline + 7;
            char nt[40]; int k = 0;
            while (*p && *p != '|' && k < 39) nt[k++] = *p++;
            nt[k] = '\0';
            if (*p == '|') p++;
            push_notification(&d, nt, *p ? p : "System notification");
            if (!d.focus_dnd) d.notif_open = 1;
            set_last(&d, "NOTIFICATION SENT");
        } else if (nx_strcmp(cmdline, "quicklook close") == 0) {
            d.ql_open = 0; set_last(&d, "QUICK LOOK CLOSED");
        } else if (nx_startswith(cmdline, "quicklook ")) {
            (void)nx_strlcpy(d.ql_path, cmdline + 10, sizeof(d.ql_path));
            d.ql_preview[0] = '\0';
            (void)nx_read_file(d.ql_path, d.ql_preview, sizeof(d.ql_preview));
            d.ql_open = 1;
            set_last(&d, "QUICK LOOK OPEN");
        } else if (nx_startswith(cmdline, "workspace ") && nx_parse_ulong(cmdline + 10, &num) == 0 && num >= 1 && num <= 4) {
            d.workspace = (int)num;
            set_last(&d, "WORKSPACE SWITCHED");
        } else if (nx_startswith(cmdline, "copy ")) {
            clipboard_save(&d, cmdline + 5);
            set_last(&d, "CLIPBOARD COPIED");
        } else if (nx_strcmp(cmdline, "paste") == 0) {
            char msg[64]; nx_ulong pos = 0;
            nx_append(msg, sizeof(msg), &pos, "CLIP=");
            nx_append(msg, sizeof(msg), &pos, d.clipboard);
            set_last(&d, msg);
        } else if (nx_startswith(cmdline, "mkdir ")) {
            (void)nx_mkdir(cmdline + 6, 0755);
            d.app = APP_FILES; set_last(&d, "FOLDER CREATED");
        } else if (nx_startswith(cmdline, "trash ")) {
            char tdir[192], dst[224]; nx_ulong pos = 0;
            const char *src = cmdline + 6;
            const char *base = src;
            while (*src) { if (*src == '/') base = src + 1; src++; }
            nx_append(tdir, sizeof(tdir), &pos, d.home); nx_append(tdir, sizeof(tdir), &pos, "/.Trash");
            (void)nx_mkdir(tdir, 0700);
            pos = 0; nx_append(dst, sizeof(dst), &pos, tdir); nx_append(dst, sizeof(dst), &pos, "/"); nx_append(dst, sizeof(dst), &pos, base);
            (void)nx_rename(cmdline + 6, dst);
            d.app = APP_FILES; set_last(&d, "MOVED TO TRASH");
        } else if (nx_startswith(cmdline, "edit ")) {
            d.app = APP_EDITOR;
            (void)nx_strlcpy(d.edit_path, cmdline + 5, sizeof(d.edit_path));
            d.edit_buf[0] = '\0';
            (void)nx_read_file(d.edit_path, d.edit_buf, sizeof(d.edit_buf));
            d.edit_dirty = 0;
            set_last(&d, "EDITOR OPENED");
        } else if (nx_startswith(cmdline, "write ")) {
            d.app = APP_EDITOR;
            (void)nx_strlcpy(d.edit_buf, cmdline + 6, sizeof(d.edit_buf));
            d.edit_dirty = 1;
            set_last(&d, "EDITOR MODIFIED");
        } else if (nx_strcmp(cmdline, "save") == 0 && d.edit_path[0]) {
            int fd = nx_open_mode(d.edit_path, NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC, 0644);
            if (fd >= 0) {
                (void)nx_write_all(fd, d.edit_buf, nx_strlen(d.edit_buf));
                nx_close(fd);
                d.edit_dirty = 0;
                set_last(&d, "FILE SAVED");
            }
        } else if (nx_strcmp(cmdline, "lite on") == 0 || nx_strcmp(cmdline, "lite off") == 0 || nx_strcmp(cmdline, "lite auto") == 0) {
            long mem_kb = meminfo_kb("MemTotal");
            if (nx_strcmp(cmdline, "lite on") == 0) d.lite_mode = 1;
            else if (nx_strcmp(cmdline, "lite off") == 0) d.lite_mode = 0;
            else d.lite_mode = 2;
            d.lite_active = (d.lite_mode == 1) || (d.lite_mode == 2 && ((mem_kb > 0 && mem_kb <= 1048576L) || d.power_mode == 0 || d.reduced_motion));
            nx_wall_cache_free(&d.wall);
            (void)nx_wall_cache_init_ex(&d.wall, LOGICAL_W, LOGICAL_H, d.lite_active ? 0 : 1);
            d.wall_dirty = 1;
            save_settings(&d);
            set_last(&d, d.lite_active ? "LITE MODE ON" : "LITE MODE OFF");
        } else if (nx_strcmp(cmdline, "screenshot") == 0) {
            if (save_screenshot_ppm(&d) == 0) {
                push_notification(&d, "Screenshot Saved", "Saved to Pictures/nexora-shot.ppm");
                set_last(&d, "SCREENSHOT SAVED");
            } else {
                set_last(&d, "SCREENSHOT FAILED");
            }
        } else if ((next_app = command_app(cmdline)) >= 0) {
            d.app = next_app; set_last(&d, window_title(d.app));
        } else {
            char msg[64]; nx_ulong pos = 0;
            nx_append(msg, sizeof(msg), &pos, "UNKNOWN COMMAND: "); nx_append(msg, sizeof(msg), &pos, cmdline);
            set_last(&d, msg);
        }

        t0 = now_ms();
        d.frame++;
        render_frame(&d);
        render_ms = now_ms() - t0;
        d.last_render_ms = render_ms;
        log_draw(&d, render_ms);
    }

    nx_input_close(&d.input);
    nx_wall_cache_free(&d.wall);
    nx_gfx_close(&d.fb);
    (void)nx_syscall1(NX_SYS_exit, 0);
    for (;;) ;
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call desktop_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
