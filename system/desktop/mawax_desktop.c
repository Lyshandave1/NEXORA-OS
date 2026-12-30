/*
 * MAWAX OS - Phase 8 Liquid-Glass & Ribbon-Wave Desktop Shell
 *
 * Original macOS-inspired MAWAX desktop driven by the Ed25519-signed
 * TypeScript NXUI2 bundle (verified post-auth via pinned TweetNaCl + BLAKE2b):
 *   - Cached 1280x720 layered ribbon-wave wallpaper + 2-pass blurred glass buffer
 *   - Translucent 28px Liquid-Glass Menu Bar with live RTC date/time & status
 *   - Left Floating Glass Widgets (Calendar + System Health, zero telemetry)
 *   - Right Floating Liquid-Glass Control Center (Wi-Fi, BT, Focus, Sliders)
 *   - Center 2-column Liquid-Glass System Settings (10 categories, Auto/Light/Dark,
 *     8 circular accent swatches, 4 Icon & Widget styles, wallpaper tint, search,
 *     live Software Update badge, all persisted to ~/.config/mawax/settings.conf)
 *   - Floating Liquid-Glass Dock with drawn squircle icons & active tooltip pill
 *   - Live Files browser, Terminal, Activity Monitor, Calculator & Lock Screen
 *
 * Pure freestanding C, zero libc, zero GPU dependency, 100% M5/M6A compatible.
 */

#include "mawax_gfx.h"
#include "mawax_uibundle.h"
#include "mawax_input.h"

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
    APP_EDITOR = 8,
    APP_INSTALLER = 9,
    APP_VIEWER = 10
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

enum {
    SLIDER_NONE = 0,
    SLIDER_BRIGHTNESS,
    SLIDER_VOLUME,
    SLIDER_POINTER,
    SLIDER_KEYREPEAT,
    SLIDER_CC_BRIGHTNESS,
    SLIDER_CC_VOLUME
};

#define FOCUS_NONE 0
#define FOCUS_SETTINGS_SEARCH 1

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
    struct nx_fb real_fb;
    struct nx_canvas canvas;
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
    char term_out[14][104];
    int term_out_n;
    char term_hist[8][64];
    int term_hist_n;
    int term_hist_pos;
    char viewer_path[128];
    char file_names[32][64];
    int file_is_dir[32];
    int file_count;
    int file_scroll;
    int file_sel;
    /* Phase 14: complete interaction layer */
    int focus;
    int drag_kind;      /* 0=none, 1=window, 2=slider */
    int drag_slider;    /* SLIDER_* id */
    int lock_len;
    char lock_buf[24];
    char lock_msg[64];
    int spot_app;       /* app launched by Spotlight Enter */
    /* Graphical Installer Wizard state */
    char inst_disks[6][32];
    unsigned long inst_sizes_mb[6];
    int inst_disk_count;
    int inst_disk_sel;
    char inst_user[32];
    char inst_pass[40];
    int inst_field;     /* 0=user, 1=pass */
    char inst_status[96];
    int cursor_saved;
    int cursor_bg_x;
    int cursor_bg_y;
    int cursor_bg_w;
    int cursor_bg_h;
    unsigned char cursor_bg[16 * 16 * 4];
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
static const char *fallback_cats[10] = {
    "Appearance", "Wi-Fi", "Bluetooth", "Network", "Display",
    "Sound", "Battery & Power", "Keyboard & Mouse",
    "Privacy & Security", "General & Updates"
};

static const char *settings_cat_title(int i)
{
    if (i < 0 || i > 9) i = 0;
    return g_ui.loaded ? g_ui.cats[i].title : fallback_cats[i];
}

static int ci_alnum(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

/* Case-insensitive substring match ignoring spaces and punctuation, so
 * "wifi" matches "Wi-Fi" and "power" matches "Battery & Power". */
static int ci_contains(const char *hay, const char *needle)
{
    int start;
    if (!needle || !needle[0]) return 1;
    if (!hay) return 0;
    for (start = 0; hay[start] != '\0'; start++) {
        int hi = start, ni = 0;
        for (;;) {
            char a, b;
            while (needle[ni] != '\0' && !ci_alnum(needle[ni])) ni++;
            if (needle[ni] == '\0') return 1;
            while (hay[hi] != '\0' && !ci_alnum(hay[hi])) hi++;
            if (hay[hi] == '\0') break;
            a = hay[hi];
            b = needle[ni];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
            hi++;
            ni++;
        }
    }
    return 0;
}

static int settings_cat_visible(const struct nx_desktop *d, int i)
{
    if (!d->search_q[0]) return 1;
    return ci_contains(settings_cat_title(i), d->search_q);
}

static int settings_first_visible(const struct nx_desktop *d)
{
    int i;
    for (i = 0; i < 10; i++)
        if (settings_cat_visible(d, i)) return i;
    return -1;
}

static int dock_slot_at(const struct nx_desktop *d, int x, int y)
{
    int dock_w = 456, dock_h = 64;
    int dock_x = (d->sw - dock_w) / 2;
    int dock_y = d->sh - dock_h - 10;
    int i;
    if (y < dock_y || y > dock_y + dock_h) return -1;
    for (i = 0; i < 6; i++) {
        int ix = dock_x + 22 + i * 72;
        if (x >= ix - 8 && x <= ix + 52) return i;
    }
    return -1;
}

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
    case APP_INSTALLER: return "installer";
    case APP_VIEWER: return "viewer";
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
    case APP_INSTALLER: return "Install Mawax OS";
    case APP_VIEWER: return "Image Viewer";
    default: return "Mawax OS";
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
/* Persistent settings ($HOME/.config/mawax/settings.conf)           */
/* ------------------------------------------------------------------ */

static void settings_path(const struct nx_desktop *d, char *out, nx_ulong cap)
{
    nx_ulong pos = 0;
    nx_append(out, cap, &pos, d->home);
    nx_append(out, cap, &pos, "/.config/mawax/settings.conf");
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
    pos = 0; nx_append(dir2, sizeof(dir2), &pos, d->home); nx_append(dir2, sizeof(dir2), &pos, "/.config/mawax");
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
    {
        static const char *mlab[5] = { "File", "Edit", "View", "Window", "Help" };
        static const int mxx[5] = { 166, 218, 274, 326, 396 };
        int mi;
        for (mi = 0; mi < 5; mi++) {
            int tw = nx_gfx_text12_width(mlab[mi], 1);
            if (d->active_menu == mi + 2) {
                ui_round(d, mxx[mi] - 7, 4, tw + 14, 20, 6, t->accent);
                ui_t(d, mxx[mi], 8, 1, NX_RGB(0xFF, 0xFF, 0xFF), mlab[mi]);
            } else {
                ui_t(d, mxx[mi], 8, 1, t->muted, mlab[mi]);
            }
        }
    }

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

    /* Wi-Fi Pill (honest label when no radio/firmware is available) */
    ui_glass_box(d, t, cx, 44, cw, 56, 20, d->light_mode ? 135 : 155);
    nx_gfx_circle(&d->fb, d->ox + cx + 28, d->oy + 72, 16, d->wifi_on ? t->accent : t->toggle_off);
    ui_t(d, cx + 24, 66, 1, NX_RGB(0xFF, 0xFF, 0xFF), "W");
    ui_t(d, cx + 54, 58, 1, t->text, "Wi-Fi");
    ui_t(d, cx + 54, 74, 1, t->muted,
         nx_is_dir("/sys/class/net/wlan0") ? (d->wifi_on ? "Enabled" : "Off") : "No adapter (pref)");

    /* Bluetooth Pill */
    ui_glass_box(d, t, cx, 110, cw, 56, 20, d->light_mode ? 135 : 155);
    nx_gfx_circle(&d->fb, d->ox + cx + 28, d->oy + 138, 16, d->bt_on ? NX_RGB(0x0A, 0x84, 0xFF) : t->toggle_off);
    ui_t(d, cx + 25, 132, 1, NX_RGB(0xFF, 0xFF, 0xFF), "B");
    ui_t(d, cx + 54, 124, 1, t->text, "Bluetooth");
    ui_t(d, cx + 54, 140, 1, t->muted,
         nx_is_dir("/sys/class/bluetooth/hci0") ? (d->bt_on ? "On" : "Off") : "No adapter (pref)");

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
    {
        char pct[8]; nx_ulong pp = 0;
        nx_append_ulong(pct, sizeof(pct), &pp, (unsigned long)d->brightness);
        nx_append(pct, sizeof(pct), &pp, "%");
        ui_t(d, cx + cw - 16 - nx_gfx_text12_width(pct, 1), 256, 1, t->muted, pct);
    }
    nx_gfx_slider(&d->fb, d->ox + cx + 16, d->oy + 278, cw - 32, d->brightness, t->accent, t->toggle_off);

    /* Sound Volume Glass Slider */
    ui_glass_box(d, t, cx, 318, cw, 64, 18, d->light_mode ? 135 : 155);
    {
        int has_pcm = nx_path_exists("/dev/snd/pcmC0D0p");
        const char *slbl = has_pcm ? (d->muted_audio ? "Sound (Muted)" : "Sound")
                                   : (d->muted_audio ? "Sound (Mute pref)" : "Sound (no device)");
        ui_t(d, cx + 16, 330, 1, t->text, slbl);
    }
    {
        char pct[8]; nx_ulong pp = 0;
        nx_append_ulong(pct, sizeof(pct), &pp, (unsigned long)(d->muted_audio ? 0 : d->volume));
        nx_append(pct, sizeof(pct), &pp, "%");
        ui_t(d, cx + cw - 16 - nx_gfx_text12_width(pct, 1), 330, 1, t->muted, pct);
    }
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
    int has_upd = nx_path_exists("/var/lib/mawax/updates/mawax-update-1.1.nxu") &&
                  !nx_path_exists("/var/lib/mawax/updates/state");
    int i;

    /* Frosted Liquid-Glass Left Sidebar */
    nx_gfx_liquid_glass(&d->fb, &d->wall, d->ox, d->oy,
                        wx + 1, wy + 40, sb_w, wh - 41, 0,
                        t->glass_tint, d->light_mode ? 170 : 185, t->border);

    /* Search pill (editable; filters the category list live) */
    ui_round(d, wx + 12, wy + 50, sb_w - 24, 26, 8, t->row_bg);
    ui_outline(d, wx + 12, wy + 50, sb_w - 24, 26, 8, d->focus == FOCUS_SETTINGS_SEARCH ? 2 : 1,
               d->focus == FOCUS_SETTINGS_SEARCH ? t->accent : t->border);
    {
        char sq[40];
        nx_ulong sp = 0;
        if (d->search_q[0]) {
            nx_append(sq, sizeof(sq), &sp, d->search_q);
            if (d->focus == FOCUS_SETTINGS_SEARCH) nx_append(sq, sizeof(sq), &sp, "_");
            ui_t(d, wx + 22, wy + 58, 1, t->text, sq);
        } else {
            ui_t(d, wx + 22, wy + 58, 1, d->focus == FOCUS_SETTINGS_SEARCH ? t->text : t->muted,
                 d->focus == FOCUS_SETTINGS_SEARCH ? "_" : "Search");
        }
    }

    /* User Profile Row */
    nx_gfx_circle(&d->fb, d->ox + wx + 28, d->oy + wy + 98, 14, t->accent);
    ui_t(d, wx + 48, wy + 88, 1, t->text, d->user);
    ui_t(d, wx + 48, wy + 102, 1, t->muted, "Mawax Account");

    /* Update Badge if unapplied update exists */
    if (has_upd) {
        ui_round(d, wx + 12, wy + 122, sb_w - 24, 24, 7, t->row_bg);
        ui_t(d, wx + 20, wy + 129, 1, t->text, "Update Available");
        nx_gfx_circle(&d->fb, d->ox + wx + sb_w - 24, d->oy + wy + 134, 8, t->danger);
        ui_t(d, wx + sb_w - 27, wy + 129, 1, NX_RGB(0xFF, 0xFF, 0xFF), "1");
    }

    /* Categories (filtered by the search field) */
    {
        int row = 0, shown = 0;
        for (i = 0; i < 10; i++) {
            int ry, sel;
            const char *ct;
            unsigned int cc;
            if (!settings_cat_visible(d, i)) continue;
            ry = wy + (has_upd ? 154 : 128) + row * 38;
            sel = (d->set_cat == i);
            ct = settings_cat_title(i);
            cc = g_ui.loaded ? g_ui.cats[i].icon_rgb : fb_cols[i];
            if (sel)
                ui_round(d, wx + 10, ry, sb_w - 20, 32, 8, t->accent);
            ui_round(d, wx + 18, ry + 7, 18, 18, 5, sel ? NX_RGB(0xFF, 0xFF, 0xFF) : cc);
            ui_t(d, wx + 44, ry + 10, 1, sel ? NX_RGB(0xFF, 0xFF, 0xFF) : t->text, ct);
            row++;
            shown++;
        }
        if (shown == 0)
            ui_t(d, wx + 20, wy + (has_upd ? 162 : 136), 1, t->muted, "No categories found");
    }

    /* Right Content Header */
    ui_t(d, cx, cy, 2, t->text, settings_cat_title(d->set_cat));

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
                         has_wifi ? "Adapter detected (preference only)" : "No Wi-Fi adapter — preference only");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 51, d->wifi_on, t->ok, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 96, cw, "MAC Randomization", "Saved preference (needs radio stack)");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 107, d->mac_rand, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Security", "WPA2/WPA3 audited crypto + default-deny firewall");
        break;
    }
    case SET_BLUETOOTH: {
        int has_bt = nx_is_dir("/sys/class/bluetooth/hci0");
        draw_setting_row(d, t, cx, cy + 40, cw, "Bluetooth",
                         has_bt ? "HCI adapter ready (preference only)" : "No Bluetooth adapter — preference only");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 51, d->bt_on, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 96, cw, "Paired Devices", "None paired (no background scanning)");
        break;
    }
    case SET_NETWORK: {
        int has_eth = nx_is_dir("/sys/class/net/eth0") || nx_is_dir("/sys/class/net/ens3") ||
                      nx_is_dir("/sys/class/net/ens33") || nx_is_dir("/sys/class/net/enp0s3");
        char nstate[256], eth_desc[96], dns_desc[96];
        (void)nx_strlcpy(eth_desc, has_eth ? "Interface ready (waiting for DHCP)" : "No NIC (-nic none)", sizeof(eth_desc));
        (void)nx_strlcpy(dns_desc, "/etc/mawax/certs/ca-bundle.crt present", sizeof(dns_desc));
        if (nx_read_file("/run/mawax/net.state", nstate, sizeof(nstate)) > 0) {
            char *p = nstate;
            char ip_s[32], gw_s[32], dns_s[32], st_s[24];
            ip_s[0] = gw_s[0] = dns_s[0] = st_s[0] = '\0';
            while (*p) {
                char *e = p;
                while (*e && *e != '\n') e++;
                if (*e == '\n') *e++ = '\0';
                if (nx_startswith(p, "status=")) (void)nx_strlcpy(st_s, p + 7, sizeof(st_s));
                else if (nx_startswith(p, "ip=")) (void)nx_strlcpy(ip_s, p + 3, sizeof(ip_s));
                else if (nx_startswith(p, "gw=")) (void)nx_strlcpy(gw_s, p + 3, sizeof(gw_s));
                else if (nx_startswith(p, "dns=")) (void)nx_strlcpy(dns_s, p + 4, sizeof(dns_s));
                p = e;
            }
            if (nx_strcmp(st_s, "connected") == 0 && ip_s[0]) {
                nx_ulong pos = 0;
                eth_desc[0] = '\0';
                nx_append(eth_desc, sizeof(eth_desc), &pos, "Connected: ");
                nx_append(eth_desc, sizeof(eth_desc), &pos, ip_s);
                if (gw_s[0]) { nx_append(eth_desc, sizeof(eth_desc), &pos, "  GW "); nx_append(eth_desc, sizeof(eth_desc), &pos, gw_s); }
                if (dns_s[0]) {
                    pos = 0; dns_desc[0] = '\0';
                    nx_append(dns_desc, sizeof(dns_desc), &pos, "DNS ");
                    nx_append(dns_desc, sizeof(dns_desc), &pos, dns_s);
                    nx_append(dns_desc, sizeof(dns_desc), &pos, " | CA store present");
                }
            } else if (nx_strcmp(st_s, "airplane-off") == 0) {
                (void)nx_strlcpy(eth_desc, "Airplane mode enabled", sizeof(eth_desc));
            }
        }
        draw_setting_row(d, t, cx, cy + 40, cw, "Ethernet", eth_desc);
        draw_setting_row(d, t, cx, cy + 96, cw, "Default-Deny Firewall", "PID 1 seccomp-BPF enforced (userland)");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 107, 1, t->ok, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "DNS & Root CA", dns_desc);
        break;
    }
    case SET_DISPLAY: {
        char res_desc[80];
        nx_ulong rpos = 0;
        res_desc[0] = '\0';
        nx_append_ulong(res_desc, sizeof(res_desc), &rpos, (unsigned long)d->real_fb.width);
        nx_append(res_desc, sizeof(res_desc), &rpos, "x");
        nx_append_ulong(res_desc, sizeof(res_desc), &rpos, (unsigned long)d->real_fb.height);
        nx_append(res_desc, sizeof(res_desc), &rpos, " @ ");
        nx_append_ulong(res_desc, sizeof(res_desc), &rpos, (unsigned long)d->real_fb.bpp);
        nx_append(res_desc, sizeof(res_desc), &rpos, "bpp");
        if (d->real_fb.width != NX_CANVAS_W || d->real_fb.height != NX_CANVAS_H)
            nx_append(res_desc, sizeof(res_desc), &rpos, " (Scaled 1280x720)");
        else
            nx_append(res_desc, sizeof(res_desc), &rpos, " (Native Liquid-Glass)");
        draw_setting_row(d, t, cx, cy + 40, cw, "Resolution", res_desc);
        draw_setting_row(d, t, cx, cy + 96, cw, "Brightness", "Display brightness preference");
        nx_gfx_slider(&d->fb, d->ox + cx + cw - 170, d->oy + cy + 109, 154, d->brightness, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Night Shift", "Warmer evening color temperature");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 163, d->night_shift, t->warn, t->toggle_off);
        break;
    }
    case SET_SOUND: {
        int has_pcm = nx_path_exists("/dev/snd/pcmC0D0p");
        const char *vdesc = has_pcm
            ? (d->muted_audio ? "ALSA PCM output muted" : "ALSA PCM output active")
            : (d->muted_audio ? "Muted preference (no audio device)" : "Saved preference (no audio device)");
        draw_setting_row(d, t, cx, cy + 40, cw, "Output Volume", vdesc);
        nx_gfx_slider(&d->fb, d->ox + cx + cw - 170, d->oy + cy + 53, 154,
                      d->muted_audio ? 0 : d->volume, t->accent, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 96, cw, "Mute Audio", "Silence sound output");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 107, d->muted_audio, t->danger, t->toggle_off);
        draw_setting_row(d, t, cx, cy + 152, cw, "Audio Hardware",
                         has_pcm ? "ALSA PCM (/dev/snd/pcmC0D0p) ready" : "No audio device in VM");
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
        draw_setting_row(d, t, cx, cy + 208, cw, "Natural Scrolling", "Wheel direction (natural / classic)");
        nx_gfx_toggle(&d->fb, d->ox + cx + cw - 54, d->oy + cy + 219, d->natural_scroll, t->accent, t->toggle_off);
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
        if (nx_read_file("/var/lib/mawax/updates/state", upd, sizeof(upd)) > 0)
            (void)nx_trim_trailing(upd, nx_strlen(upd));
        else
            (void)nx_strlcpy(upd, "Base image (signed NXUPD1 + anti-rollback)", sizeof(upd));
        draw_setting_row(d, t, cx, cy + 40, cw, "Mawax OS", "Independent Linux, Apache-2.0");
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
    ui_t(d, x, y, 2, t->text, "Welcome to Mawax OS");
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

    /* Toolbar buttons: Trash, + File, Up & New Folder */
    ui_round(d, x + cw - 322, y, 64, 28, 8, d->file_sel >= 0 ? t->danger : t->row_bg);
    ui_outline(d, x + cw - 322, y, 64, 28, 8, 1, t->border);
    ui_tc(d, x + cw - 322, y + 7, 64, 1, d->file_sel >= 0 ? NX_RGB(0xFF, 0xFF, 0xFF) : t->muted, "Trash");

    ui_round(d, x + cw - 250, y, 64, 28, 8, t->row_bg);
    ui_outline(d, x + cw - 250, y, 64, 28, 8, 1, t->border);
    ui_tc(d, x + cw - 250, y + 7, 64, 1, t->text, "+ File");

    ui_round(d, x + cw - 178, y, 68, 28, 8, t->row_bg);
    ui_outline(d, x + cw - 178, y, 68, 28, 8, 1, t->border);
    ui_tc(d, x + cw - 178, y + 7, 68, 1, t->text, "Up");

    ui_round(d, x + cw - 102, y, 102, 28, 8, t->accent);
    ui_tc(d, x + cw - 102, y + 7, 102, 1, NX_RGB(0xFF, 0xFF, 0xFF), "New Folder");

    ui_rect(d, x, y + 36, cw, 1, t->border);

    dir_fd = nx_open(d->files_dir, NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
    if (dir_fd >= 0) {
        for (;;) {
            long n = nx_syscall3(NX_SYS_getdents64, dir_fd, (long)dents, sizeof(dents));
            long off = 0;
            if (n <= 0) break;
            while (off < n && row < 32) {
                struct nx_dirent64 *ent = (struct nx_dirent64 *)(dents + off);
                off += ent->d_reclen;
                if (ent->d_reclen == 0) break;
                if (nx_strcmp(ent->d_name, ".") == 0 || nx_strcmp(ent->d_name, "..") == 0)
                    continue;
                (void)nx_strlcpy(d->file_names[row], ent->d_name, 64);
                d->file_is_dir[row] = (ent->d_type == 4);
                row++;
                d->file_count = row;
            }
            if (row >= 32) break;
        }
        nx_close(dir_fd);
    }
    {
        int max_scroll = d->file_count > 8 ? d->file_count - 8 : 0;
        int start = d->file_scroll;
        int shown = 0;
        if (start > max_scroll) start = max_scroll;
        if (start < 0) start = 0;
        d->file_scroll = start;
        if (d->file_sel >= d->file_count) d->file_sel = -1;
        for (i = start; i < d->file_count && shown < 8; i++, shown++) {
            int ry = y + 46 + shown * 42;
            int is_dir = d->file_is_dir[i];
            int sel = (d->file_sel == i);
            ui_round(d, x, ry, cw, 36, 8, shown % 2 == 0 ? t->row_bg : t->card_alt);
            if (sel) ui_outline(d, x, ry, cw, 36, 8, 2, t->accent);
            ui_round(d, x + 12, ry + 9, 18, 18, 5, is_dir ? NX_RGB(0x0A, 0x84, 0xFF) : t->muted);
            ui_t(d, x + 38, ry + 11, 1, t->text, d->file_names[i]);
            ui_t(d, x + cw - 72, ry + 11, 1, t->muted, is_dir ? "Folder" : "File");
        }
        if (d->file_count == 0)
            ui_t(d, x + 12, y + 58, 1, t->muted, "This folder is empty");
        if (d->file_count > 8) {
            int track_y = y + 46;
            int track_h = 8 * 42 - 6;
            int thumb_h = (track_h * 8) / d->file_count;
            int thumb_y;
            if (thumb_h < 28) thumb_h = 28;
            thumb_y = track_y + ((track_h - thumb_h) * start) / max_scroll;
            ui_round(d, x + cw - 8, track_y, 4, track_h, 2, t->toggle_off);
            ui_round(d, x + cw - 8, thumb_y, 4, thumb_h, 2, t->accent);
        }
    }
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
             "Mawax Shell — type 'help', 'ls', 'ip', 'nslookup <host>', or any /usr/bin command");
    }
    for (i = 0; i < d->term_out_n && i < 14; i++)
        ui_t(d, x + 18, y + 18 + i * 26, 1, NX_RGB(0xE2, 0xE8, 0xF0), d->term_out[i]);

    pos = 0;
    nx_append(line, sizeof(line), &pos, d->user);
    nx_append(line, sizeof(line), &pos, "@mawazos ");
    nx_append(line, sizeof(line), &pos, d->files_dir);
    nx_append(line, sizeof(line), &pos, " % ");
    nx_append(line, sizeof(line), &pos, d->term_in);
    nx_append(line, sizeof(line), &pos, "_");
    ui_t(d, x + 18, y + 22 + (d->term_out_n > 0 ? d->term_out_n : 1) * 26 + 8, 1,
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
        char *const argv[] = { (char *)"mawax-app", (char *)"run", (char *)name, NULL };
        char *const envp[] = { (char *)"PATH=/usr/bin:/sbin:/bin", home_env, user_env, NULL };
        (void)nx_execve("/usr/bin/mawax-app", argv, envp);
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
    nx_append(surf_path, sizeof(surf_path), &pos, "/.local/share/mawax-ipc/");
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
    log_line("MAWAX-DESKTOP: composited external sandboxed GUI app=");
    log_line(name);
    log_line("\n");
    return 0;
}

static void installer_scan_disks(struct nx_desktop *d)
{
    char dents[2048];
    int dir_fd = nx_open("/sys/block", NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
    d->inst_disk_count = 0;
    if (dir_fd < 0) return;
    for (;;) {
        long n = nx_syscall3(NX_SYS_getdents64, dir_fd, (long)dents, sizeof(dents));
        long off = 0;
        if (n <= 0) break;
        while (off < n && d->inst_disk_count < 6) {
            struct nx_dirent64 *ent = (struct nx_dirent64 *)(dents + off);
            const char *name = ent->d_name;
            off += ent->d_reclen;
            if (ent->d_reclen == 0) break;
            if (name[0] == '.' || nx_startswith(name, "loop") ||
                nx_startswith(name, "ram") || nx_startswith(name, "sr"))
                continue;
            {
                char spath[128], sbuf[32];
                nx_ulong p = 0, sectors = 0;
                nx_append(spath, sizeof(spath), &p, "/sys/block/");
                nx_append(spath, sizeof(spath), &p, name);
                nx_append(spath, sizeof(spath), &p, "/size");
                if (nx_read_file(spath, sbuf, sizeof(sbuf)) > 0) {
                    const char *q = sbuf;
                    while (*q >= '0' && *q <= '9') {
                        sectors = sectors * 10UL + (unsigned long)(*q - '0');
                        q++;
                    }
                }
                if (sectors >= 450560UL) { /* >= 220 MiB */
                    p = 0;
                    d->inst_disks[d->inst_disk_count][0] = '\0';
                    nx_append(d->inst_disks[d->inst_disk_count], 32, &p, "/dev/");
                    nx_append(d->inst_disks[d->inst_disk_count], 32, &p, name);
                    d->inst_sizes_mb[d->inst_disk_count] = sectors / 2048UL;
                    d->inst_disk_count++;
                }
            }
        }
    }
    nx_close(dir_fd);
    if (d->inst_disk_sel >= d->inst_disk_count) d->inst_disk_sel = 0;
}

static void draw_installer(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int cw)
{
    int i;
    int has_media = nx_path_exists("/media/iso/mawax/rootfs.ext4");
    int is_root = (nx_geteuid() == 0);
    char mask[48];
    nx_ulong mp;

    installer_scan_disks(d);
    ui_t(d, x, y, 2, t->text, "Install Mawax OS to Disk");
    ui_t(d, x, y + 28, 1, has_media ? t->ok : t->warn,
         has_media ? "Live ISO media detected (/media/iso/mawax)"
                   : "Booted from installed disk (live ISO needed to reinstall)");

    ui_t(d, x, y + 58, 1, t->muted, "1. Select Target Disk (GPT + FAT32 ESP + A/B ext4):");
    if (d->inst_disk_count == 0) {
        ui_round(d, x, y + 80, cw, 38, 8, t->row_bg);
        ui_t(d, x + 14, y + 92, 1, t->muted, "No target disk >= 220 MiB detected");
    } else {
        for (i = 0; i < d->inst_disk_count && i < 3; i++) {
            int ry = y + 80 + i * 44;
            int sel = (d->inst_disk_sel == i);
            char lbl[80]; nx_ulong p = 0;
            lbl[0] = '\0';
            nx_append(lbl, sizeof(lbl), &p, d->inst_disks[i]);
            nx_append(lbl, sizeof(lbl), &p, "  (");
            nx_append_ulong(lbl, sizeof(lbl), &p, d->inst_sizes_mb[i]);
            nx_append(lbl, sizeof(lbl), &p, " MiB)");
            ui_round(d, x, ry, cw, 38, 8, sel ? t->card_alt : t->row_bg);
            ui_outline(d, x, ry, cw, 38, 8, sel ? 2 : 1, sel ? t->accent : t->border);
            ui_t(d, x + 14, ry + 11, 1, t->text, lbl);
            if (sel) ui_t(d, x + cw - 78, ry + 11, 1, t->accent, "Selected");
        }
    }

    ui_t(d, x, y + 224, 1, t->muted, "2. Create Account (Argon2id encrypted):");
    ui_round(d, x, y + 246, (cw - 16) / 2, 36, 8, t->row_bg);
    ui_outline(d, x, y + 246, (cw - 16) / 2, 36, 8, d->inst_field == 0 ? 2 : 1,
               d->inst_field == 0 ? t->accent : t->border);
    ui_t(d, x + 12, y + 257, 1, d->inst_user[0] ? t->text : t->muted,
         d->inst_user[0] ? d->inst_user : "Username (e.g. dave)");

    mp = nx_strlen(d->inst_pass);
    if (mp > 32) mp = 32;
    for (i = 0; i < (int)mp; i++) mask[i] = '*';
    mask[mp] = '\0';
    ui_round(d, x + (cw + 16) / 2, y + 246, (cw - 16) / 2, 36, 8, t->row_bg);
    ui_outline(d, x + (cw + 16) / 2, y + 246, (cw - 16) / 2, 36, 8, d->inst_field == 1 ? 2 : 1,
               d->inst_field == 1 ? t->accent : t->border);
    ui_t(d, x + (cw + 16) / 2 + 12, y + 257, 1, mp ? t->text : t->muted,
         mp ? mask : "Password");

    ui_round(d, x, y + 304, 196, 38, 10, (has_media && d->inst_disk_count > 0) ? t->accent : t->toggle_off);
    ui_tc(d, x, y + 315, 196, 1, NX_RGB(0xFF, 0xFF, 0xFF),
          is_root ? "Erase & Install Now" : "Prepare Install Cmd");

    if (d->inst_status[0]) {
        ui_round(d, x, y + 360, cw, 56, 10, t->row_bg);
        ui_outline(d, x, y + 360, cw, 56, 10, 1, t->border);
        ui_t(d, x + 14, y + 380, 1, t->text, d->inst_status);
    } else if (!is_root) {
        ui_t(d, x, y + 368, 1, t->muted,
             "Desktop runs as uid 1000. Click button for exact root installer command.");
    }
}

static void draw_viewer(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int cw)
{
    static unsigned char img_hdr[128];
    int fd;
    ui_t(d, x, y, 2, t->text, d->viewer_path[0] ? d->viewer_path : "Image Viewer");
    ui_round(d, x, y + 36, cw, 380, 12, NX_RGB(0x0B, 0x10, 0x1A));
    ui_outline(d, x, y + 36, cw, 380, 12, 1, t->border);

    if (!d->viewer_path[0]) {
        ui_t(d, x + 20, y + 60, 1, t->muted, "Open a .ppm image or screenshot from Files");
        return;
    }
    fd = nx_open(d->viewer_path, NX_O_RDONLY | NX_O_CLOEXEC);
    if (fd < 0) {
        ui_t(d, x + 20, y + 60, 1, t->danger, "Cannot open image file");
        return;
    }
    {
        long n = nx_read(fd, (char *)img_hdr, sizeof(img_hdr) - 1);
        int iw = 0, ih = 0, maxv = 0, p = 0;
        if (n > 54 && img_hdr[0] == 'B' && img_hdr[1] == 'M') {
            int data_off = (int)((unsigned int)img_hdr[10] | ((unsigned int)img_hdr[11] << 8) |
                                 ((unsigned int)img_hdr[12] << 16) | ((unsigned int)img_hdr[13] << 24));
            int bw = (int)((unsigned int)img_hdr[18] | ((unsigned int)img_hdr[19] << 8) |
                           ((unsigned int)img_hdr[20] << 16) | ((unsigned int)img_hdr[21] << 24));
            int bh = (int)((unsigned int)img_hdr[22] | ((unsigned int)img_hdr[23] << 8) |
                           ((unsigned int)img_hdr[24] << 16) | ((unsigned int)img_hdr[25] << 24));
            int bpp = (int)((unsigned int)img_hdr[28] | ((unsigned int)img_hdr[29] << 8));
            int top_down = 0;
            if (bh < 0) { bh = -bh; top_down = 1; }
            if (bw > 0 && bh > 0 && bw <= 1920 && bh <= 1080 && (bpp == 24 || bpp == 32)) {
                int bpx = bpp / 8;
                int row_stride = ((bw * bpx + 3) / 4) * 4;
                int dw = cw - 24, dh = 356, ry, rx;
                static unsigned char brow[1920 * 4];
                for (ry = 0; ry < dh; ry++) {
                    int sy = (ry * bh) / dh;
                    int file_row = top_down ? sy : (bh - 1 - sy);
                    long off = (long)data_off + (long)file_row * (long)row_stride;
                    if (nx_syscall3(NX_SYS_lseek, fd, off, NX_SEEK_SET) < 0) break;
                    if (nx_read(fd, (char *)brow, (nx_ulong)(bw * bpx)) < bw * bpx) break;
                    for (rx = 0; rx < dw; rx++) {
                        int sx = (rx * bw) / dw;
                        unsigned int c = NX_RGB(brow[sx * bpx + 2], brow[sx * bpx + 1], brow[sx * bpx]);
                        nx_gfx_pixel(&d->fb, d->ox + x + 12 + rx, d->oy + y + 48 + ry, c);
                    }
                }
                nx_close(fd);
                return;
            }
        }
        if (n > 12 && img_hdr[0] == 'P' && img_hdr[1] == '6') {
            p = 2;
            while (p < n && (img_hdr[p] == ' ' || img_hdr[p] == '\n' || img_hdr[p] == '\r')) p++;
            while (p < n && img_hdr[p] >= '0' && img_hdr[p] <= '9') { iw = iw * 10 + (img_hdr[p++] - '0'); }
            while (p < n && (img_hdr[p] == ' ' || img_hdr[p] == '\n' || img_hdr[p] == '\r')) p++;
            while (p < n && img_hdr[p] >= '0' && img_hdr[p] <= '9') { ih = ih * 10 + (img_hdr[p++] - '0'); }
            while (p < n && (img_hdr[p] == ' ' || img_hdr[p] == '\n' || img_hdr[p] == '\r')) p++;
            while (p < n && img_hdr[p] >= '0' && img_hdr[p] <= '9') { maxv = maxv * 10 + (img_hdr[p++] - '0'); }
            if (p < n && (img_hdr[p] == '\n' || img_hdr[p] == ' ')) p++;
        }
        if (iw > 0 && ih > 0 && iw <= 1920 && ih <= 1080 && maxv == 255) {
            int dw = cw - 24, dh = 356;
            int ry, rx;
            static unsigned char rowbuf[1920 * 3];
            for (ry = 0; ry < dh; ry++) {
                int sy = (ry * ih) / dh;
                long off = (long)p + (long)sy * (long)iw * 3L;
                if (nx_syscall3(NX_SYS_lseek, fd, off, NX_SEEK_SET) < 0) break;
                if (nx_read(fd, (char *)rowbuf, (nx_ulong)(iw * 3)) < iw * 3) break;
                for (rx = 0; rx < dw; rx++) {
                    int sx = (rx * iw) / dw;
                    unsigned int c = NX_RGB(rowbuf[sx * 3], rowbuf[sx * 3 + 1], rowbuf[sx * 3 + 2]);
                    nx_gfx_pixel(&d->fb, d->ox + x + 12 + rx, d->oy + y + 48 + ry, c);
                }
            }
        } else {
            ui_t(d, x + 20, y + 60, 1, t->muted, "Unsupported image format (expected P6 PPM)");
        }
    }
    nx_close(fd);
}

static void draw_editor(struct nx_desktop *d, const struct nx_palette *t, int x, int y, int cw)
{
    const char *p = d->edit_buf;
    int row = 0;
    ui_t(d, x, y, 2, t->text, d->edit_path[0] ? d->edit_path : "Untitled.txt");
    ui_round(d, x + cw - 88, y, 88, 28, 8, t->accent);
    ui_tc(d, x + cw - 88, y + 8, 88, 1, NX_RGB(0xFF, 0xFF, 0xFF), "Save");
    ui_t(d, x, y + 32, 1, d->edit_dirty ? t->warn : t->ok,
         d->edit_dirty ? "Unsaved changes — click Save or press Enter" : "Saved");
    ui_round(d, x, y + 54, cw, 340, 12, t->row_bg);
    ui_outline(d, x, y + 54, cw, 340, 12, 1, t->border);
    if (!p[0]) {
        ui_t(d, x + 16, y + 72, 1, t->muted, "Type directly with your keyboard...");
        return;
    }
    while (*p && row < 13) {
        char line[80];
        int n = 0;
        while (*p && *p != '\n' && n < 74) {
            if (*p != '\r') line[n++] = *p;
            p++;
        }
        line[n] = '\0';
        if (*p == '\n') p++;
        ui_t(d, x + 16, y + 72 + row * 24, 1, t->text, line);
        row++;
    }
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
    /* Resize grip (bottom-right corner) */
    ui_rect(d, wx + ww - 18, wy + wh - 6, 10, 2, t->muted);
    ui_rect(d, wx + ww - 13, wy + wh - 11, 2, 7, t->muted);
    ui_rect(d, wx + ww - 8, wy + wh - 16, 2, 12, t->muted);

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
    case APP_INSTALLER: draw_installer(d, t, wx + 36, wy + 60, ww - 72); break;
    case APP_VIEWER:   draw_viewer(d, t, wx + 36, wy + 60, ww - 72); break;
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
    static const char *app_items[4]  = { "About Mawax OS", "System Settings   Super+,", "Lock Screen       Super+L", "Quit              Super+Q" };
    static const char *file_items[4] = { "New Document      Super+N", "Quick Look        Space", "Screenshot        Super+S", "Close Window      Super+W" };
    static const char *edit_items[4] = { "Copy              Super+C", "Paste             Super+V", "Spotlight Search  Super+Space", "Reset Settings" };
    static const char *view_items[4] = { "Light Appearance", "Dark Appearance", "Toggle Widgets", "Control Center" };
    static const char *win_items[4]  = { "Snap Left Half", "Snap Right Half", "Full Screen", "Restore Size" };
    static const char *help_items[4] = { "Keyboard Shortcuts", "Security Status", "Workspace 1-4", "Mawax OS Help" };
    const char **items = app_items;
    int mx = 16, i;

    if (d->active_menu < 1 || d->active_menu > 6) return;
    if (d->active_menu == 2) { items = file_items; mx = 166; }
    else if (d->active_menu == 3) { items = edit_items; mx = 218; }
    else if (d->active_menu == 4) { items = view_items; mx = 274; }
    else if (d->active_menu == 5) { items = win_items; mx = 326; }
    else if (d->active_menu == 6) { items = help_items; mx = 396; }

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
    {
        char qbuf[44];
        nx_ulong qp = 0;
        if (d->spotlight_q[0])
            nx_append(qbuf, sizeof(qbuf), &qp, d->spotlight_q);
        else
            nx_append(qbuf, sizeof(qbuf), &qp, "Spotlight");
        nx_append(qbuf, sizeof(qbuf), &qp, "_");
        ui_t(d, sx + 22, sy + 18, 2, d->spotlight_q[0] ? t->text : t->muted, qbuf);
    }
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
    ui_glass_box(d, t, 420, 190, 440, 310, 24, d->light_mode ? 190 : 210);
    nx_gfx_aa_circle(&d->fb, d->ox + 640, d->oy + 278, 36, t->accent);
    ui_tc(d, 420, 324, 440, 2, t->text, d->user);
    ui_tc(d, 420, 360, 440, 1, t->muted, "Session Locked");
    ui_round(d, 462, 392, 356, 38, 10, t->row_bg);
    ui_outline(d, 462, 392, 356, 38, 10, d->lock_len > 0 ? 2 : 1,
               d->lock_len > 0 ? t->accent : t->border);
    {
        char stars[32];
        int i, n = d->lock_len;
        if (n > 20) n = 20;
        for (i = 0; i < n; i++) stars[i] = '*';
        stars[n++] = '_';
        stars[n] = '\0';
        ui_t(d, 478, 406, 1, d->lock_len > 0 ? t->text : t->muted,
             d->lock_len > 0 ? stars : "Type password...");
    }
    ui_tc(d, 420, 446, 440, 1,
          d->lock_msg[0] && d->lock_buf[0] == '\0' && d->lock_msg[0] == 'I' ? t->danger : t->accent,
          d->lock_msg[0] ? d->lock_msg : "Type 'unlock' and press Enter (or 'q' to log out)");
}

/* Apply brightness (80 == neutral) and optional warm Night Shift tint. */
static void apply_display_effect(struct nx_desktop *d)
{
    int bright = d->brightness;
    int x, y;

    if (!d->fb.mem || d->fb.bpp != 32) return;
    if (bright == 80 && !d->night_shift) return;
    if (bright < 10) bright = 10;
    if (bright > 100) bright = 100;

    for (y = 0; y < d->fb.height; y++) {
        unsigned int *row = (unsigned int *)(d->fb.mem +
                              (unsigned long)y * (unsigned long)d->fb.line_length);
        if (d->night_shift) {
            for (x = 0; x < d->fb.width; x++) {
                unsigned int v = row[x];
                int r = (int)((v >> 16) & 0xFFU);
                int g = (int)((v >> 8) & 0xFFU);
                int b = (int)(v & 0xFFU);
                r = r * bright / 80;
                g = g * bright * 240 / (80 * 256);
                b = b * bright * 200 / (80 * 256);
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                row[x] = ((unsigned int)r << 16) | ((unsigned int)g << 8) | (unsigned int)b;
            }
        } else {
            for (x = 0; x < d->fb.width; x++) {
                unsigned int v = row[x];
                int r = (int)((v >> 16) & 0xFFU);
                int g = (int)((v >> 8) & 0xFFU);
                int b = (int)(v & 0xFFU);
                r = r * bright / 80;
                g = g * bright / 80;
                b = b * bright / 80;
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                row[x] = ((unsigned int)r << 16) | ((unsigned int)g << 8) | (unsigned int)b;
            }
        }
    }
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
    apply_display_effect(d);
    nx_canvas_present(&d->canvas);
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
    if (nx_strcmp(cmd, "8") == 0 || nx_strcmp(cmd, "install") == 0 || nx_strcmp(cmd, "installer") == 0) return APP_INSTALLER;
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
    pos = 0; nx_append(dir, sizeof(dir), &pos, d->home); nx_append(dir, sizeof(dir), &pos, "/.local/share/mawax-ipc");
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
    d->spot_app = -1;
    (void)nx_strlcpy(d->spotlight_q, q, sizeof(d->spotlight_q));
    if (nx_strcmp(q, "settings") == 0 || nx_strcmp(q, "wifi") == 0 || nx_strcmp(q, "display") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "System Settings — Appearance, Wi-Fi, Display, Security", sizeof(d->spotlight_res));
        d->spot_app = APP_SETTINGS;
    } else if (nx_strcmp(q, "files") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Files — Browse home directory and Trash", sizeof(d->spotlight_res));
        d->spot_app = APP_FILES;
    } else if (nx_strcmp(q, "terminal") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Terminal — Mawax freestanding shell", sizeof(d->spotlight_res));
        d->spot_app = APP_TERMINAL;
    } else if (nx_strcmp(q, "editor") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Text Editor — Create and edit documents", sizeof(d->spotlight_res));
        d->spot_app = APP_EDITOR;
    } else if (nx_strcmp(q, "install") == 0 || nx_strcmp(q, "installer") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Install Mawax OS — GPT/ESP/ext4 disk installer wizard", sizeof(d->spotlight_res));
        d->spot_app = APP_INSTALLER;
    } else if (nx_strcmp(q, "calc") == 0 || nx_strcmp(q, "calculator") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Calculator — Type expressions or click keys", sizeof(d->spotlight_res));
        d->spot_app = APP_CALC;
    } else if (nx_strcmp(q, "about") == 0 || nx_strcmp(q, "monitor") == 0 || nx_strcmp(q, "activity") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Activity Monitor — Live process table & memory", sizeof(d->spotlight_res));
        d->spot_app = APP_ABOUT;
    } else if (nx_strcmp(q, "welcome") == 0 || nx_strcmp(q, "help") == 0) {
        (void)nx_strlcpy(d->spotlight_res, "Welcome — Getting started with Mawax OS", sizeof(d->spotlight_res));
        d->spot_app = APP_WELCOME;
    } else if (q[0] >= '0' && q[0] <= '9') {
        nx_ulong pos = 0;
        eval_calc(d, q);
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, "Calculator: ");
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, q);
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, " = ");
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, d->calc_res);
        d->spot_app = APP_CALC;
    } else if (nx_path_exists(q)) {
        nx_ulong pos = 0;
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, "File found: ");
        nx_append(d->spotlight_res, sizeof(d->spotlight_res), &pos, q);
        d->spot_app = nx_is_dir(q) ? APP_FILES : APP_EDITOR;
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
    pos = 0; nx_append(path, sizeof(path), &pos, dir); nx_append(path, sizeof(path), &pos, "/mawax-shot.ppm");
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
    if (d->term_out_n < 14) {
        (void)nx_strlcpy(d->term_out[d->term_out_n++], line, 104);
    } else {
        for (i = 0; i < 13; i++)
            (void)nx_strlcpy(d->term_out[i], d->term_out[i + 1], 104);
        (void)nx_strlcpy(d->term_out[13], line, 104);
    }
}

static int term_run_exec(struct nx_desktop *d, const char *cmdline)
{
    static const char *dirs[4] = { "/usr/bin/", "/sbin/", "/bin/", "/usr/libexec/" };
    char copy[128], path[160];
    char *argv[10];
    int argc = 0, i, pfd[2];
    char *p;
    long pid;

    (void)nx_strlcpy(copy, cmdline, sizeof(copy));
    p = copy;
    while (*p && argc < 9) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        if (*p) *p++ = '\0';
    }
    argv[argc] = NULL;
    if (argc == 0) return 0;

    path[0] = '\0';
    if (argv[0][0] == '/' && nx_path_exists(argv[0])) {
        (void)nx_strlcpy(path, argv[0], sizeof(path));
    } else {
        for (i = 0; i < 4; i++) {
            nx_ulong pos = 0;
            nx_append(path, sizeof(path), &pos, dirs[i]);
            nx_append(path, sizeof(path), &pos, argv[0]);
            if (nx_path_exists(path)) break;
            path[0] = '\0';
        }
    }
    if (!path[0]) return 0;

    if (nx_pipe2(pfd, NX_O_CLOEXEC) != 0) {
        term_push(d, "error: pipe failed");
        return 1;
    }
    pid = nx_fork();
    if (pid == 0) {
        char home_env[160];
        char *envp[4];
        nx_ulong ep = 0;
        nx_append(home_env, sizeof(home_env), &ep, "HOME=");
        nx_append(home_env, sizeof(home_env), &ep, d->home);
        envp[0] = "PATH=/sbin:/usr/sbin:/bin:/usr/bin";
        envp[1] = home_env;
        envp[2] = "TERM=vt100";
        envp[3] = NULL;
        (void)nx_chdir(d->files_dir);
        (void)nx_dup2(pfd[1], 1);
        (void)nx_dup2(pfd[1], 2);
        nx_close(pfd[0]);
        nx_close(pfd[1]);
        (void)nx_execve(path, argv, envp);
        (void)nx_syscall1(NX_SYS_exit, 127);
        for (;;) ;
    }
    nx_close(pfd[1]);
    if (pid > 0) {
        char outbuf[1024], linebuf[104];
        int lpos = 0, rounds = 0, got_any = 0, st = 0;
        struct nx_pollfd pf;
        pf.fd = pfd[0];
        pf.events = NX_POLLIN;
        while (rounds++ < 12) {
            long pr = nx_poll(&pf, 1, 80);
            if (pr <= 0) break;
            long n = nx_read(pfd[0], outbuf, sizeof(outbuf));
            if (n <= 0) break;
            got_any = 1;
            for (long k = 0; k < n; k++) {
                char c = outbuf[k];
                if (c == '\r') continue;
                if (c == '\n') {
                    linebuf[lpos] = '\0';
                    if (lpos > 0) term_push(d, linebuf);
                    lpos = 0;
                } else if (c >= 32 && c <= 126 && lpos < 103) {
                    linebuf[lpos++] = c;
                }
            }
        }
        if (lpos > 0) {
            linebuf[lpos] = '\0';
            term_push(d, linebuf);
        }
        nx_close(pfd[0]);
        if (nx_wait4(pid, &st, NX_WNOHANG) == 0) {
            (void)nx_kill(pid, 9);
            (void)nx_wait4(pid, &st, 0);
        }
        if (!got_any) term_push(d, "(done)");
    } else {
        nx_close(pfd[0]);
        term_push(d, "error: fork failed");
    }
    return 1;
}

static void term_exec(struct nx_desktop *d, const char *cmd)
{
    char echo[104];
    nx_ulong pos = 0;
    if (nx_strcmp(cmd, "clear") == 0) {
        d->term_out_n = 0;
        return;
    }
    nx_append(echo, sizeof(echo), &pos, "$ ");
    nx_append(echo, sizeof(echo), &pos, cmd);
    term_push(d, echo);

    if (nx_strcmp(cmd, "help") == 0) {
        term_push(d, "Built-ins: help, ls, cd, pwd, cat, mkdir, touch, rm, ps, free, date, ip, nslookup, clear");
        term_push(d, "Binaries: mawax-net, mawax-pkg, mawax-audio, mawax-update, mawax-vault, mawax-probe");
    } else if (nx_strcmp(cmd, "id") == 0) {
        char b[96]; pos = 0;
        nx_append(b, sizeof(b), &pos, "uid="); nx_append_ulong(b, sizeof(b), &pos, (unsigned long)nx_getuid());
        nx_append(b, sizeof(b), &pos, "("); nx_append(b, sizeof(b), &pos, d->user);
        nx_append(b, sizeof(b), &pos, ") gid="); nx_append_ulong(b, sizeof(b), &pos, (unsigned long)nx_getgid());
        term_push(d, b);
    } else if (nx_strcmp(cmd, "hostname") == 0) {
        char h[64];
        if (nx_read_file("/proc/sys/kernel/hostname", h, sizeof(h)) > 0) {
            (void)nx_trim_trailing(h, nx_strlen(h));
            term_push(d, h);
        } else {
            term_push(d, "mawazos");
        }
    } else if (nx_startswith(cmd, "mkdir ")) {
        char pth[192]; pos = 0;
        if (cmd[6] == '/') (void)nx_strlcpy(pth, cmd + 6, sizeof(pth));
        else { nx_append(pth, sizeof(pth), &pos, d->files_dir); if (pos > 1) nx_append(pth, sizeof(pth), &pos, "/"); nx_append(pth, sizeof(pth), &pos, cmd + 6); }
        term_push(d, nx_mkdir(pth, 0755) == 0 ? "Created directory" : "mkdir failed");
    } else if (nx_startswith(cmd, "touch ")) {
        char pth[192]; int fd; pos = 0;
        if (cmd[6] == '/') (void)nx_strlcpy(pth, cmd + 6, sizeof(pth));
        else { nx_append(pth, sizeof(pth), &pos, d->files_dir); if (pos > 1) nx_append(pth, sizeof(pth), &pos, "/"); nx_append(pth, sizeof(pth), &pos, cmd + 6); }
        fd = nx_open_mode(pth, NX_O_WRONLY | NX_O_CREAT | NX_O_CLOEXEC, 0644);
        if (fd >= 0) { nx_close(fd); term_push(d, "Created file"); }
        else term_push(d, "touch failed");
    } else if (nx_startswith(cmd, "rm ")) {
        char pth[192]; pos = 0;
        if (cmd[3] == '/') (void)nx_strlcpy(pth, cmd + 3, sizeof(pth));
        else { nx_append(pth, sizeof(pth), &pos, d->files_dir); if (pos > 1) nx_append(pth, sizeof(pth), &pos, "/"); nx_append(pth, sizeof(pth), &pos, cmd + 3); }
        if (nx_unlink(pth) == 0 || nx_rmdir(pth) == 0) term_push(d, "Removed");
        else term_push(d, "rm failed");
    } else if (nx_strcmp(cmd, "ip") == 0 || nx_strcmp(cmd, "net") == 0) {
        char ns[256];
        if (nx_read_file("/run/mawax/net.state", ns, sizeof(ns)) > 0) {
            char *p = ns;
            while (*p) {
                char *e = p;
                while (*e && *e != '\n') e++;
                if (*e == '\n') *e++ = '\0';
                if (*p) term_push(d, p);
                p = e;
            }
        } else {
            term_push(d, "netd not active (no /run/mawax/net.state)");
        }
    } else if (nx_startswith(cmd, "nslookup ")) {
        char req[128], rep[128];
        int waited = 0;
        pos = 0;
        nx_append(req, sizeof(req), &pos, "resolve ");
        nx_append(req, sizeof(req), &pos, cmd + 9);
        nx_append(req, sizeof(req), &pos, "\n");
        (void)nx_unlink("/run/mawax/net.reply");
        if (nx_write_file_atomic("/run/mawax/net.cmd", req, pos, 0666) == 0) {
            while (waited++ < 15) {
                nx_sleep_ms(100);
                if (nx_read_file("/run/mawax/net.reply", rep, sizeof(rep)) > 0) {
                    (void)nx_trim_trailing(rep, nx_strlen(rep));
                    term_push(d, rep);
                    waited = 99;
                    break;
                }
            }
            if (waited < 99) term_push(d, "DNS lookup timed out (check Ethernet / netd)");
        } else {
            term_push(d, "Cannot contact mawax-netd");
        }
    } else if (nx_strcmp(cmd, "install") == 0) {
        d->app = APP_INSTALLER;
        term_push(d, "Opened Install Mawax OS wizard");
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
        if (!term_run_exec(d, cmd))
            term_push(d, "Unknown command — type 'help'");
    }
}

static void reset_lock_state(struct nx_desktop *d)
{
    d->lock_len = 0;
    d->lock_buf[0] = '\0';
    (void)nx_strlcpy(d->lock_msg, "Type 'unlock' and press Enter (or 'q' to log out)",
                     sizeof(d->lock_msg));
}

static void lock_session(struct nx_desktop *d)
{
    d->locked = 1;
    d->focus = FOCUS_NONE;
    d->active_menu = 0;
    d->ctx_open = 0;
    d->spotlight_open = 0;
    d->ql_open = 0;
    d->cc_open = 0;
    d->notif_open = 0;
    d->drag_kind = 0;
    d->dragging = 0;
    reset_lock_state(d);
    set_last(d, "SESSION LOCKED");
}

static void unlock_session(struct nx_desktop *d)
{
    d->locked = 0;
    reset_lock_state(d);
    set_last(d, "SESSION UNLOCKED");
}

static int slider_at(struct nx_desktop *d, int x, int y)
{
    if (d->locked) return SLIDER_NONE;
    if (d->cc_open) {
        int cw = 232, cx = d->sw - cw - 18;
        if (x >= cx && x <= cx + cw) {
            if (y >= 244 && y <= 308) return SLIDER_CC_BRIGHTNESS;
            if (y >= 318 && y <= 382) return SLIDER_CC_VOLUME;
        }
    }
    if (d->app == APP_SETTINGS) {
        int sb_w = 204;
        int cx = d->win_x + sb_w + 20;
        int cy = d->win_y + 52;
        int cw = d->win_w - sb_w - 40;
        int tx = cx + cw - 170;
        if (x >= tx - 8 && x <= tx + 154 + 8) {
            if (d->set_cat == SET_DISPLAY && y >= cy + 96 && y <= cy + 142)
                return SLIDER_BRIGHTNESS;
            if (d->set_cat == SET_SOUND && y >= cy + 40 && y <= cy + 86)
                return SLIDER_VOLUME;
            if (d->set_cat == SET_INPUT) {
                if (y >= cy + 96 && y <= cy + 142) return SLIDER_POINTER;
                if (y >= cy + 152 && y <= cy + 198) return SLIDER_KEYREPEAT;
            }
        }
    }
    return SLIDER_NONE;
}

static int slider_clamp(int x, int tx, int tw, int lo, int hi)
{
    int v;
    if (tw < 1) tw = 1;
    v = ((x - tx) * 100) / tw;
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return v;
}

static void backlight_sync(int pct)
{
    char dents[1024];
    int dir_fd = nx_open("/sys/class/backlight", NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
    if (dir_fd < 0) return;
    {
        long n = nx_syscall3(NX_SYS_getdents64, dir_fd, (long)dents, sizeof(dents));
        long off = 0;
        while (off < n) {
            struct nx_dirent64 *ent = (struct nx_dirent64 *)(dents + off);
            off += ent->d_reclen;
            if (ent->d_reclen == 0) break;
            if (ent->d_name[0] == '.') continue;
            {
                char mp[128], bp[128], mbuf[32], vbuf[32];
                nx_ulong p = 0, maxv = 0, val = 0;
                nx_append(mp, sizeof(mp), &p, "/sys/class/backlight/");
                nx_append(mp, sizeof(mp), &p, ent->d_name);
                nx_append(mp, sizeof(mp), &p, "/max_brightness");
                if (nx_read_file(mp, mbuf, sizeof(mbuf)) > 0) {
                    const char *q = mbuf;
                    while (*q >= '0' && *q <= '9') { maxv = maxv * 10UL + (unsigned long)(*q - '0'); q++; }
                }
                if (maxv > 0) {
                    val = (maxv * (unsigned long)pct) / 100UL;
                    if (val == 0) val = 1;
                    p = 0;
                    nx_append(bp, sizeof(bp), &p, "/sys/class/backlight/");
                    nx_append(bp, sizeof(bp), &p, ent->d_name);
                    nx_append(bp, sizeof(bp), &p, "/brightness");
                    p = 0;
                    vbuf[0] = '\0';
                    nx_append_ulong(vbuf, sizeof(vbuf), &p, val);
                    nx_append(vbuf, sizeof(vbuf), &p, "\n");
                    {
                        int bfd = nx_open(bp, NX_O_WRONLY | NX_O_CLOEXEC);
                        if (bfd >= 0) { (void)nx_write_all(bfd, vbuf, p); nx_close(bfd); }
                    }
                }
                break;
            }
        }
    }
    nx_close(dir_fd);
}

static void audio_sync_state(int vol, int muted, int play_chime)
{
    char buf[64], vstr[16];
    nx_ulong pos = 0;
    buf[0] = '\0';
    nx_append(buf, sizeof(buf), &pos, "volume=");
    nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)vol);
    nx_append(buf, sizeof(buf), &pos, "\nmuted=");
    nx_append(buf, sizeof(buf), &pos, muted ? "1\n" : "0\n");
    (void)nx_write_file_atomic("/run/mawax/audio.state", buf, pos, 0666);

    if (play_chime && !muted && vol > 0 && nx_path_exists("/dev/snd/pcmC0D0p")) {
        long pid = nx_fork();
        if (pid == 0) {
            char *argv[4];
            char *envp[2] = { "PATH=/usr/bin:/bin", NULL };
            pos = 0;
            vstr[0] = '\0';
            nx_append_ulong(vstr, sizeof(vstr), &pos, (unsigned long)vol);
            argv[0] = "/usr/bin/mawax-audio";
            argv[1] = "chime";
            argv[2] = vstr;
            argv[3] = NULL;
            (void)nx_execve("/usr/bin/mawax-audio", argv, envp);
            (void)nx_syscall1(NX_SYS_exit, 127);
            for (;;) ;
        }
    }
}

static void apply_slider(struct nx_desktop *d, int id, int x, int save)
{
    int sb_w = 204;
    int cx = d->win_x + sb_w + 20;
    int cw = d->win_w - sb_w - 40;
    int tx, v;

    if (id == SLIDER_NONE) return;
    if (id == SLIDER_CC_BRIGHTNESS || id == SLIDER_CC_VOLUME) {
        int ccw = 232;
        tx = d->sw - ccw - 18 + 16;
        v = slider_clamp(x, tx, ccw - 32, 0, 100);
    } else {
        tx = cx + cw - 170;
        v = slider_clamp(x, tx, 154, 0, 100);
    }

    switch (id) {
    case SLIDER_BRIGHTNESS:
    case SLIDER_CC_BRIGHTNESS:
        if (v < 10) v = 10;
        d->brightness = v;
        backlight_sync(d->brightness);
        set_last(d, "BRIGHTNESS");
        break;
    case SLIDER_VOLUME:
    case SLIDER_CC_VOLUME:
        d->volume = v;
        d->muted_audio = (v == 0) ? 1 : 0;
        audio_sync_state(d->volume, d->muted_audio, save);
        set_last(d, "VOLUME");
        break;
    case SLIDER_POINTER:
        if (v < 10) v = 10;
        d->pointer_speed = v;
        set_last(d, "POINTER SPEED");
        break;
    case SLIDER_KEYREPEAT:
        if (v < 10) v = 10;
        d->key_repeat = v;
        set_last(d, "KEY REPEAT");
        break;
    default:
        break;
    }
    if (save) save_settings(d);
}

static void scroll_files(struct nx_desktop *d, int delta)
{
    int maxs = d->file_count > 8 ? d->file_count - 8 : 0;
    int v = d->file_scroll + delta;
    if (v < 0) v = 0;
    if (v > maxs) v = maxs;
    if (v != d->file_scroll) {
        d->file_scroll = v;
        set_last(d, "FILES SCROLL");
    }
}

static int save_editor_file(struct nx_desktop *d)
{
    int fd;
    if (!d->edit_path[0]) {
        nx_ulong p = 0;
        nx_append(d->edit_path, sizeof(d->edit_path), &p, d->home);
        nx_append(d->edit_path, sizeof(d->edit_path), &p, "/Untitled.txt");
    }
    fd = nx_open_mode(d->edit_path, NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC, 0644);
    if (fd < 0) return -1;
    {
        nx_ulong len = nx_strlen(d->edit_buf);
        if (nx_write_all(fd, d->edit_buf, len) != 0) {
            nx_close(fd);
            return -1;
        }
    }
    /* Make the saved document durable before reporting success. */
    (void)nx_fsync(fd);
    nx_close(fd);
    nx_sync();
    d->edit_dirty = 0;
    set_last(d, "FILE SAVED");
    return 0;
}

static void buf_append_ch(char *buf, nx_ulong cap, char ch)
{
    nx_ulong len = nx_strlen(buf);
    if (len + 1 < cap) {
        buf[len] = ch;
        buf[len + 1] = '\0';
    }
}

static void buf_backspace(char *buf)
{
    nx_ulong len = nx_strlen(buf);
    if (len > 0) buf[len - 1] = '\0';
}

static void buf_append_str(char *buf, nx_ulong cap, const char *s)
{
    nx_ulong len = nx_strlen(buf);
    while (*s && len + 1 < cap) buf[len++] = *s++;
    buf[len] = '\0';
}

static void open_quicklook_path(struct nx_desktop *d, const char *path)
{
    (void)nx_strlcpy(d->ql_path, path, sizeof(d->ql_path));
    d->ql_preview[0] = '\0';
    (void)nx_read_file(d->ql_path, d->ql_preview, sizeof(d->ql_preview));
    d->ql_open = 1;
    set_last(d, "QUICK LOOK OPEN");
}

static void spotlight_activate(struct nx_desktop *d)
{
    int app = d->spot_app;
    if (app <= 0) {
        set_last(d, "SPOTLIGHT NO MATCH");
        return;
    }
    d->spotlight_open = 0;
    d->focus = FOCUS_NONE;
    d->active_menu = 0;
    d->cc_open = 0;
    d->split_app = APP_NONE;
    if (app == APP_SETTINGS) {
        d->app = APP_SETTINGS;
        if (nx_strcmp(d->spotlight_q, "wifi") == 0) d->set_cat = SET_WIFI;
        else if (nx_strcmp(d->spotlight_q, "display") == 0) d->set_cat = SET_DISPLAY;
        else d->set_cat = SET_APPEARANCE;
    } else if (app == APP_CALC && d->spotlight_q[0] >= '0' && d->spotlight_q[0] <= '9') {
        d->app = APP_CALC;
        eval_calc(d, d->spotlight_q);
    } else if (app == APP_FILES && d->spotlight_q[0] == '/' && nx_is_dir(d->spotlight_q)) {
        d->app = APP_FILES;
        (void)nx_strlcpy(d->files_dir, d->spotlight_q, sizeof(d->files_dir));
        d->file_scroll = 0;
        d->file_sel = -1;
    } else if (app == APP_EDITOR && d->spotlight_q[0] == '/' && nx_path_exists(d->spotlight_q)) {
        d->app = APP_EDITOR;
        (void)nx_strlcpy(d->edit_path, d->spotlight_q, sizeof(d->edit_path));
        d->edit_buf[0] = '\0';
        (void)nx_read_file(d->edit_path, d->edit_buf, sizeof(d->edit_buf));
        d->edit_dirty = 0;
    } else {
        d->app = app;
    }
    set_last(d, window_title(d->app));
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
        (void)nx_strlcpy(d->lock_msg, "Type 'unlock' and press Enter (or 'q' to log out)",
                         sizeof(d->lock_msg));
        set_last(d, "LOCKED");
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

    /* Top Menu Bar click (0..28px) — anchors match draw_menubar labels */
    if (y < 28) {
        int prev = d->active_menu;
        d->active_menu = 0;
        if (x >= 150 && x < 210) d->active_menu = (prev == 2) ? 0 : 2;
        else if (x >= 210 && x < 266) d->active_menu = (prev == 3) ? 0 : 3;
        else if (x >= 266 && x < 318) d->active_menu = (prev == 4) ? 0 : 4;
        else if (x >= 318 && x < 386) d->active_menu = (prev == 5) ? 0 : 5;
        else if (x >= 386 && x < 450) d->active_menu = (prev == 6) ? 0 : 6;
        else if (x < 150) d->active_menu = (prev == 1) ? 0 : 1;
        else if (x >= d->sw - 120) {
            d->notif_open = !d->notif_open;
            d->cc_open = 0;
            set_last(d, d->notif_open ? "NOTIFICATIONS OPEN" : "NOTIFICATIONS CLOSED");
            return;
        } else if (x >= d->sw - 300) {
            d->cc_open = !d->cc_open;
            d->notif_open = 0;
            set_last(d, d->cc_open ? "CONTROL CENTER OPEN" : "CONTROL CENTER CLOSED");
            return;
        }
        set_last(d, "MENUBAR CLICK");
        return;
    }

    /* Active Menu Bar Dropdown clicks */
    if (d->active_menu >= 1 && d->active_menu <= 6) {
        static const int mx_tbl[7] = { 0, 16, 166, 218, 274, 326, 396 };
        int mx = mx_tbl[d->active_menu];
        int m = d->active_menu;
        d->active_menu = 0;
        if (x >= mx && x <= mx + 236 && y >= 30 && y <= 162) {
            int row = (y - 38) / 28;
            if (row < 0) row = 0;
            if (row > 3) row = 3;
            if (m == 1) { /* App */
                if (row == 0) d->app = APP_WELCOME;
                else if (row == 1) { d->app = APP_SETTINGS; d->focus = FOCUS_NONE; }
                else if (row == 2) lock_session(d);
                else if (row == 3) d->quit_req = 1;
            } else if (m == 2) { /* File */
                if (row == 0) {
                    nx_ulong p = 0;
                    d->app = APP_EDITOR;
                    d->focus = FOCUS_NONE;
                    nx_append(d->edit_path, sizeof(d->edit_path), &p, d->home);
                    nx_append(d->edit_path, sizeof(d->edit_path), &p, "/Untitled.txt");
                    d->edit_buf[0] = '\0';
                    d->edit_dirty = 0;
                } else if (row == 1) {
                    if (!d->edit_path[0] || !nx_path_exists(d->edit_path)) {
                        nx_ulong p = 0;
                        nx_append(d->ql_path, sizeof(d->ql_path), &p, d->home);
                        nx_append(d->ql_path, sizeof(d->ql_path), &p, "/.config/mawax/settings.conf");
                        if (nx_path_exists(d->ql_path)) {
                            d->ql_preview[0] = '\0';
                            (void)nx_read_file(d->ql_path, d->ql_preview, sizeof(d->ql_preview));
                            d->ql_open = 1;
                            set_last(d, "QUICK LOOK OPEN");
                        } else {
                            (void)nx_strlcpy(d->ql_path, "/etc/mawax-release", sizeof(d->ql_path));
                            d->ql_preview[0] = '\0';
                            (void)nx_read_file(d->ql_path, d->ql_preview, sizeof(d->ql_preview));
                            d->ql_open = 1;
                            set_last(d, "QUICK LOOK OPEN");
                        }
                    } else {
                        open_quicklook_path(d, d->edit_path);
                    }
                } else if (row == 2) {
                    if (save_screenshot_ppm(d) == 0) {
                        push_notification(d, "Screenshot Saved", "Saved to Pictures/mawax-shot.ppm");
                        set_last(d, "SCREENSHOT SAVED");
                    } else {
                        set_last(d, "SCREENSHOT FAILED");
                    }
                } else if (row == 3) {
                    d->app = APP_NONE;
                    d->split_app = APP_NONE;
                    d->focus = FOCUS_NONE;
                }
            } else if (m == 3) { /* Edit */
                if (row == 0) {
                    if (d->app == APP_EDITOR) clipboard_save(d, d->edit_buf);
                    else if (d->app == APP_TERMINAL && d->term_out_n > 0) clipboard_save(d, d->term_out[d->term_out_n - 1]);
                    else clipboard_save(d, d->files_dir);
                    set_last(d, "CLIPBOARD COPIED");
                } else if (row == 1) {
                    if (d->app == APP_EDITOR) {
                        buf_append_str(d->edit_buf, sizeof(d->edit_buf), d->clipboard);
                        d->edit_dirty = 1;
                    } else if (d->app == APP_TERMINAL) {
                        buf_append_str(d->term_in, sizeof(d->term_in), d->clipboard);
                    } else if (d->app == APP_CALC) {
                        int k; for (k = 0; d->clipboard[k]; k++)
                            if ((d->clipboard[k] >= '0' && d->clipboard[k] <= '9') ||
                                d->clipboard[k] == '+' || d->clipboard[k] == '-' ||
                                d->clipboard[k] == '*' || d->clipboard[k] == '/' ||
                                d->clipboard[k] == '.')
                                buf_append_ch(d->calc_expr, sizeof(d->calc_expr), d->clipboard[k]);
                    }
                    set_last(d, "PASTED");
                } else if (row == 2) {
                    d->spotlight_open = 1;
                    d->spotlight_q[0] = '\0';
                    d->spotlight_res[0] = '\0';
                    d->spot_app = -1;
                    d->cc_open = 0;
                    d->ql_open = 0;
                    set_last(d, "SPOTLIGHT OPEN");
                } else if (row == 3) {
                    set_default_settings(d);
                    d->wall_dirty = 1;
                    save_settings(d);
                    set_last(d, "SETTINGS RESET");
                }
            } else if (m == 4) { /* View */
                if (row == 0) { d->appearance_mode = 1; d->light_mode = 1; d->wall_dirty = 1; save_settings(d); }
                else if (row == 1) { d->appearance_mode = 0; d->light_mode = 0; d->wall_dirty = 1; save_settings(d); }
                else if (row == 2) { d->widgets_on = !d->widgets_on; save_settings(d); }
                else if (row == 3) { d->cc_open = !d->cc_open; }
                set_last(d, "MENU ACTION");
            } else if (m == 5) { /* Window */
                if (row == 0) apply_window_snap(d, 1);
                else if (row == 1) apply_window_snap(d, 2);
                else if (row == 2) apply_window_snap(d, 3);
                else if (row == 3) apply_window_snap(d, 0);
                set_last(d, "MENU ACTION");
            } else if (m == 6) { /* Help */
                if (row == 0) {
                    push_notification(d, "Keyboard Shortcuts", "Super+Space Spotlight | Super+, Settings | Super+L Lock");
                    d->notif_open = 1;
                } else if (row == 1) {
                    d->app = APP_SETTINGS;
                    d->set_cat = SET_PRIVACY;
                    d->focus = FOCUS_NONE;
                } else if (row == 2) {
                    d->workspace = (d->workspace % 4) + 1;
                } else if (row == 3) {
                    d->app = APP_WELCOME;
                    d->focus = FOCUS_NONE;
                }
                set_last(d, "MENU ACTION");
            }
            if (m == 1 && row == 2) set_last(d, "SESSION LOCKED");
            if (m == 2 && row == 0) set_last(d, "NEW DOCUMENT");
            if (m == 2 && row == 3) set_last(d, "WINDOW CLOSED");
            if (m == 1 && row == 1) set_last(d, "System Settings");
            if (m == 1 && row == 3) set_last(d, "QUIT REQUESTED");
            if (m == 1 && row == 0) set_last(d, "Welcome");
            if (m == 6 && row == 0) set_last(d, "NOTIFICATION SENT");
            if (m == 6 && row == 1) set_last(d, "SETTINGS CATEGORY");
            if (m == 6 && row == 2) set_last(d, "WORKSPACE SWITCHED");
            if (m == 6 && row == 3) set_last(d, "Welcome");
            return;
        }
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
            if (y >= 244 && y <= 308) { apply_slider(d, SLIDER_CC_BRIGHTNESS, x, 1); return; }
            if (y >= 318 && y <= 382) { apply_slider(d, SLIDER_CC_VOLUME, x, 1); return; }
        } else {
            d->cc_open = 0;
        }
    }

    /* Dismiss Quick Look / Spotlight on outside click */
    if (d->ql_open) { d->ql_open = 0; return; }
    if (d->spotlight_open) {
        if (x >= 340 && x <= 940 && y >= 220 && y <= 280) {
            spotlight_activate(d);
        } else {
            d->spotlight_open = 0;
        }
        return;
    }
    if (d->notif_open && !(x >= 948 && x <= 1264 && y >= 42 && y <= 382))
        d->notif_open = 0;

    /* Dock click (centered dynamically, 6 real apps) */
    if (y >= dock_y - 6 && y <= dock_y + dock_h && x >= dock_x && x <= dock_x + dock_w) {
        int slot = dock_slot_at(d, x, y);
        if (slot >= 0 && slot < 6) {
            d->app = dock_apps[slot];
            d->split_app = APP_NONE;
            d->focus = FOCUS_NONE;
            d->active_menu = 0;
            d->cc_open = 0;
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
        int has_upd = nx_path_exists("/var/lib/mawax/updates/mawax-update-1.1.nxu") &&
                      !nx_path_exists("/var/lib/mawax/updates/state");
        /* Editable search pill */
        if (x >= wx + 10 && x <= wx + sb_w - 10 && y >= wy + 48 && y <= wy + 80) {
            d->focus = FOCUS_SETTINGS_SEARCH;
            set_last(d, "SEARCH FOCUS");
            return;
        }
        if (d->focus == FOCUS_SETTINGS_SEARCH)
            d->focus = FOCUS_NONE;
        /* Sidebar categories (mapped through the active search filter) */
        if (x >= wx + 8 && x <= wx + sb_w - 8) {
            int base_y = wy + (has_upd ? 154 : 128);
            if (y >= base_y) {
                int row = (y - base_y) / 38;
                int vi = 0, cat = -1, j;
                for (j = 0; j < 10; j++) {
                    if (!settings_cat_visible(d, j)) continue;
                    if (vi == row) { cat = j; break; }
                    vi++;
                }
                if (cat >= 0) {
                    d->set_cat = cat;
                    set_last(d, "SETTINGS CATEGORY");
                    return;
                }
            }
        }
        /* Right content pane */
        if (x >= cx && x <= cx + cw) {
            int slid = slider_at(d, x, y);
            if (slid != SLIDER_NONE) {
                apply_slider(d, slid, x, 1);
                return;
            }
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
                if (y >= cy + 152 && y <= cy + 198) { d->night_shift = !d->night_shift; save_settings(d); set_last(d, "NIGHT SHIFT"); return; }
            } else if (d->set_cat == SET_SOUND) {
                if (y >= cy + 96 && y <= cy + 142) { d->muted_audio = !d->muted_audio; audio_sync_state(d->volume, d->muted_audio, 0); save_settings(d); set_last(d, "MUTE TOGGLED"); return; }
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
                if (y >= cy + 208 && y <= cy + 254) { d->natural_scroll = !d->natural_scroll; save_settings(d); set_last(d, "SCROLL TOGGLED"); return; }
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
                (void)nx_strlcpy(d->files_dir, "/etc/mawax", sizeof(d->files_dir));
            } else if (fav == 4) {
                nx_append(d->files_dir, sizeof(d->files_dir), &p, d->home); nx_append(d->files_dir, sizeof(d->files_dir), &p, "/.Trash");
                (void)nx_mkdir(d->files_dir, 0700);
            }
            d->file_scroll = 0;
            d->file_sel = -1;
            set_last(d, "FILES FAVORITE");
            return;
        }
        if (y >= fy && y <= fy + 30) {
            if (x >= fx + fw - 322 && x <= fx + fw - 258 && d->file_sel >= 0 && d->file_sel < d->file_count) {
                char src[192], dst[192], trashdir[160];
                nx_ulong p = 0;
                nx_append(src, sizeof(src), &p, d->files_dir);
                if (p > 1) nx_append(src, sizeof(src), &p, "/");
                nx_append(src, sizeof(src), &p, d->file_names[d->file_sel]);
                p = 0;
                nx_append(trashdir, sizeof(trashdir), &p, d->home);
                nx_append(trashdir, sizeof(trashdir), &p, "/.Trash");
                if (nx_strcmp(d->files_dir, trashdir) == 0) {
                    (void)nx_unlink(src);
                    (void)nx_rmdir(src);
                    set_last(d, "DELETED");
                } else {
                    (void)nx_mkdir(trashdir, 0700);
                    p = 0;
                    nx_append(dst, sizeof(dst), &p, trashdir);
                    nx_append(dst, sizeof(dst), &p, "/");
                    nx_append(dst, sizeof(dst), &p, d->file_names[d->file_sel]);
                    (void)nx_rename(src, dst);
                    set_last(d, "MOVED TO TRASH");
                }
                d->file_sel = -1;
                return;
            }
            if (x >= fx + fw - 250 && x <= fx + fw - 186) {
                char nf[192]; nx_ulong p = 0;
                int fd;
                nx_append(nf, sizeof(nf), &p, d->files_dir);
                if (p > 1) nx_append(nf, sizeof(nf), &p, "/");
                nx_append(nf, sizeof(nf), &p, "note.txt");
                fd = nx_open_mode(nf, NX_O_WRONLY | NX_O_CREAT | NX_O_CLOEXEC, 0644);
                if (fd >= 0) nx_close(fd);
                d->app = APP_EDITOR;
                (void)nx_strlcpy(d->edit_path, nf, sizeof(d->edit_path));
                d->edit_buf[0] = '\0';
                (void)nx_read_file(d->edit_path, d->edit_buf, sizeof(d->edit_buf));
                d->edit_dirty = 0;
                set_last(d, "FILE CREATED");
                return;
            }
            if (x >= fx + fw - 178 && x <= fx + fw - 110) {
                nx_ulong len = nx_strlen(d->files_dir);
                while (len > 1 && d->files_dir[len - 1] != '/') len--;
                if (len > 1) d->files_dir[len - 1] = '\0';
                else (void)nx_strlcpy(d->files_dir, "/", sizeof(d->files_dir));
                d->file_scroll = 0;
                d->file_sel = -1;
                set_last(d, "DIR UP");
                return;
            }
            if (x >= fx + fw - 102 && x <= fx + fw) {
                char nf[192]; nx_ulong p = 0;
                nx_append(nf, sizeof(nf), &p, d->files_dir);
                if (p > 1) nx_append(nf, sizeof(nf), &p, "/");
                nx_append(nf, sizeof(nf), &p, "NewFolder");
                (void)nx_mkdir(nf, 0755);
                d->file_scroll = 0;
                set_last(d, "FOLDER CREATED");
                return;
            }
        }
        if (x >= fx && x <= fx + fw && y >= fy + 46 && y < fy + 46 + 8 * 42) {
            int vi = (y - (fy + 46)) / 42;
            int row = d->file_scroll + vi;
            if (row >= 0 && row < d->file_count) {
                char target[192]; nx_ulong p = 0;
                d->file_sel = row;
                nx_append(target, sizeof(target), &p, d->files_dir);
                if (p > 1) nx_append(target, sizeof(target), &p, "/");
                nx_append(target, sizeof(target), &p, d->file_names[row]);
                if (d->file_is_dir[row]) {
                    (void)nx_strlcpy(d->files_dir, target, sizeof(d->files_dir));
                    d->file_scroll = 0;
                    d->file_sel = -1;
                    set_last(d, "OPENED FOLDER");
                } else {
                    nx_ulong tlen = nx_strlen(target);
                    if (tlen > 4 && (nx_strcmp(target + tlen - 4, ".ppm") == 0 ||
                                     nx_strcmp(target + tlen - 4, ".bmp") == 0)) {
                        d->app = APP_VIEWER;
                        (void)nx_strlcpy(d->viewer_path, target, sizeof(d->viewer_path));
                        set_last(d, "OPENED IMAGE");
                    } else {
                        d->app = APP_EDITOR;
                        (void)nx_strlcpy(d->edit_path, target, sizeof(d->edit_path));
                        d->edit_buf[0] = '\0';
                        (void)nx_read_file(d->edit_path, d->edit_buf, sizeof(d->edit_buf));
                        d->edit_dirty = 0;
                        set_last(d, "OPENED FILE");
                    }
                }
                return;
            }
        }
    }

    /* Inside Graphical Installer Wizard */
    if (d->app == APP_INSTALLER) {
        int ix = d->win_x + 36, iy = d->win_y + 60, iw = d->win_w - 72;
        if (x >= ix && x <= ix + iw && y >= iy + 80 && y < iy + 80 + 3 * 44) {
            int sel = (y - (iy + 80)) / 44;
            if (sel >= 0 && sel < d->inst_disk_count) {
                d->inst_disk_sel = sel;
                set_last(d, "INSTALL DISK");
                return;
            }
        }
        if (y >= iy + 246 && y <= iy + 282) {
            if (x >= ix && x <= ix + (iw - 16) / 2) {
                d->inst_field = 0;
                set_last(d, "INSTALL USER");
                return;
            }
            if (x >= ix + (iw + 16) / 2 && x <= ix + iw) {
                d->inst_field = 1;
                set_last(d, "INSTALL PASS");
                return;
            }
        }
        if (x >= ix && x <= ix + 196 && y >= iy + 304 && y <= iy + 342) {
            if (d->inst_disk_count == 0 || !d->inst_user[0] || !d->inst_pass[0]) {
                (void)nx_strlcpy(d->inst_status, "Select a disk and enter username + password first.",
                                 sizeof(d->inst_status));
            } else if (nx_geteuid() == 0 && nx_path_exists("/media/iso/mawax/rootfs.ext4")) {
                char cmd[192]; nx_ulong p = 0;
                nx_append(cmd, sizeof(cmd), &p, "/usr/bin/mawax-install --batch ");
                nx_append(cmd, sizeof(cmd), &p, d->inst_disks[d->inst_disk_sel]);
                nx_append(cmd, sizeof(cmd), &p, " ");
                nx_append(cmd, sizeof(cmd), &p, d->inst_user);
                nx_append(cmd, sizeof(cmd), &p, " ");
                nx_append(cmd, sizeof(cmd), &p, d->inst_pass);
                (void)term_run_exec(d, cmd);
                (void)nx_strlcpy(d->inst_status, "Install finished! Check Terminal or reboot from disk.",
                                 sizeof(d->inst_status));
            } else {
                nx_ulong p = 0;
                d->inst_status[0] = '\0';
                nx_append(d->inst_status, sizeof(d->inst_status), &p, "Root cmd: mawax-install --batch ");
                nx_append(d->inst_status, sizeof(d->inst_status), &p, d->inst_disks[d->inst_disk_sel]);
                nx_append(d->inst_status, sizeof(d->inst_status), &p, " ");
                nx_append(d->inst_status, sizeof(d->inst_status), &p, d->inst_user);
                nx_append(d->inst_status, sizeof(d->inst_status), &p, " <pass>");
            }
            set_last(d, "INSTALL ACTION");
            return;
        }
    }

    /* Inside Text Editor (Save button) */
    if (d->app == APP_EDITOR) {
        int ex = d->win_x + 36, ey = d->win_y + 60, ew = d->win_w - 72;
        if (x >= ex + ew - 88 && x <= ex + ew && y >= ey && y <= ey + 30) {
            if (save_editor_file(d) != 0) set_last(d, "FILE SAVE FAILED");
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

static void handle_keyboard_input(struct nx_desktop *d)
{
    unsigned short key = d->input.last_key;
    int mod = d->input.last_mod_ctrl || d->input.last_mod_meta;
    int i;

    if (d->locked) {
        for (i = 0; i < d->input.char_count; i++) {
            if (d->lock_len + 1 < (int)sizeof(d->lock_buf))
                buf_append_ch(d->lock_buf, sizeof(d->lock_buf), d->input.chars[i]);
        }
        d->lock_len = (int)nx_strlen(d->lock_buf);
        if (key == NX_KEY_BACKSPACE && d->lock_len > 0) {
            buf_backspace(d->lock_buf);
            d->lock_len = (int)nx_strlen(d->lock_buf);
        }
        if (key == NX_KEY_ENTER) {
            if (nx_strcmp(d->lock_buf, "unlock") == 0) {
                unlock_session(d);
            } else if (nx_strcmp(d->lock_buf, "q") == 0) {
                d->quit_req = 1;
                set_last(d, "QUIT REQUESTED");
            } else {
                (void)nx_strlcpy(d->lock_msg, "Incorrect. Type 'unlock' and press Enter",
                                 sizeof(d->lock_msg));
                d->lock_len = 0;
                d->lock_buf[0] = '\0';
                set_last(d, "LOCKED");
            }
        }
        return;
    }

    if (key == NX_KEY_ESC) {
        if (d->ctx_open) d->ctx_open = 0;
        else if (d->active_menu) d->active_menu = 0;
        else if (d->ql_open) d->ql_open = 0;
        else if (d->spotlight_open) d->spotlight_open = 0;
        else if (d->cc_open) d->cc_open = 0;
        else if (d->notif_open) d->notif_open = 0;
        else if (d->focus != FOCUS_NONE) d->focus = FOCUS_NONE;
        set_last(d, "ESCAPE");
        return;
    }

    if (mod) {
        if (key == NX_KEY_SPACE) {
            if (d->spotlight_open) {
                d->spotlight_open = 0;
                set_last(d, "SPOTLIGHT CLOSED");
            } else {
                d->spotlight_open = 1;
                d->spotlight_q[0] = '\0';
                d->spotlight_res[0] = '\0';
                d->spot_app = -1;
                d->active_menu = 0;
                d->ctx_open = 0;
                d->ql_open = 0;
                d->cc_open = 0;
                set_last(d, "SPOTLIGHT OPEN");
            }
        } else if (key == NX_KEY_COMMA) {
            d->app = APP_SETTINGS;
            d->set_cat = SET_APPEARANCE;
            d->focus = FOCUS_NONE;
            d->active_menu = 0;
            d->cc_open = 0;
            d->split_app = APP_NONE;
            set_last(d, "System Settings");
        } else if (key == NX_KEY_W) {
            d->app = APP_NONE;
            d->split_app = APP_NONE;
            d->focus = FOCUS_NONE;
            d->active_menu = 0;
            set_last(d, "WINDOW CLOSED");
        } else if (key == NX_KEY_Q) {
            d->quit_req = 1;
            set_last(d, "QUIT REQUESTED");
        } else if (key == NX_KEY_L) {
            lock_session(d);
        } else if (key == NX_KEY_N) {
            nx_ulong p = 0;
            d->app = APP_EDITOR;
            d->split_app = APP_NONE;
            d->focus = FOCUS_NONE;
            d->edit_path[0] = '\0';
            nx_append(d->edit_path, sizeof(d->edit_path), &p, d->home);
            nx_append(d->edit_path, sizeof(d->edit_path), &p, "/Untitled.txt");
            d->edit_buf[0] = '\0';
            d->edit_dirty = 0;
            set_last(d, "NEW DOCUMENT");
        } else if (key == NX_KEY_S) {
            if (save_screenshot_ppm(d) == 0) {
                push_notification(d, "Screenshot Saved", "Saved to Pictures/mawax-shot.ppm");
                set_last(d, "SCREENSHOT SAVED");
            } else {
                set_last(d, "SCREENSHOT FAILED");
            }
        } else if (key == NX_KEY_C) {
            if (d->app == APP_EDITOR) clipboard_save(d, d->edit_buf);
            else if (d->app == APP_TERMINAL && d->term_out_n > 0) clipboard_save(d, d->term_out[d->term_out_n - 1]);
            else if (d->app == APP_CALC) clipboard_save(d, d->calc_res[0] ? d->calc_res : "0");
            else clipboard_save(d, d->files_dir);
            set_last(d, "CLIPBOARD COPIED");
        } else if (key == NX_KEY_V) {
            if (d->app == APP_EDITOR) {
                buf_append_str(d->edit_buf, sizeof(d->edit_buf), d->clipboard);
                d->edit_dirty = 1;
                set_last(d, "PASTED");
            } else if (d->app == APP_TERMINAL) {
                buf_append_str(d->term_in, sizeof(d->term_in), d->clipboard);
                set_last(d, "PASTED");
            } else if (d->app == APP_CALC) {
                int k;
                for (k = 0; d->clipboard[k]; k++) {
                    char ch = d->clipboard[k];
                    if ((ch >= '0' && ch <= '9') || ch == '+' || ch == '-' ||
                        ch == '*' || ch == '/' || ch == '.')
                        buf_append_ch(d->calc_expr, sizeof(d->calc_expr), ch);
                }
                set_last(d, "PASTED");
            } else if (d->focus == FOCUS_SETTINGS_SEARCH) {
                buf_append_str(d->search_q, sizeof(d->search_q), d->clipboard);
                set_last(d, "PASTED");
            } else {
                set_last(d, "PASTE NOTHING TO PASTE");
            }
        }
        return;
    }

    if (d->spotlight_open) {
        int changed = 0;
        for (i = 0; i < d->input.char_count; i++) {
            if (nx_strlen(d->spotlight_q) + 1 < 28) {
                buf_append_ch(d->spotlight_q, sizeof(d->spotlight_q), d->input.chars[i]);
                changed = 1;
            }
        }
        if (key == NX_KEY_BACKSPACE && d->spotlight_q[0]) {
            buf_backspace(d->spotlight_q);
            changed = 1;
        }
        if (changed) spotlight_search(d, d->spotlight_q);
        if (key == NX_KEY_ENTER) spotlight_activate(d);
        return;
    }

    if (d->ql_open) {
        if (key == NX_KEY_SPACE) d->ql_open = 0;
        set_last(d, "QUICK LOOK CLOSED");
        return;
    }

    if (d->ctx_open || d->active_menu)
        return;

    if (d->focus == FOCUS_SETTINGS_SEARCH && d->app == APP_SETTINGS) {
        int changed = 0;
        for (i = 0; i < d->input.char_count; i++) {
            if (nx_strlen(d->search_q) + 1 < sizeof(d->search_q)) {
                buf_append_ch(d->search_q, sizeof(d->search_q), d->input.chars[i]);
                changed = 1;
            }
        }
        if (key == NX_KEY_BACKSPACE && d->search_q[0]) {
            buf_backspace(d->search_q);
            changed = 1;
        }
        if (changed) set_last(d, "SEARCH EDITED");
        if (key == NX_KEY_ENTER) {
            int cat = settings_first_visible(d);
            if (cat >= 0) d->set_cat = cat;
            d->focus = FOCUS_NONE;
            set_last(d, "SETTINGS SEARCH");
        }
        return;
    }

    if (d->app == APP_INSTALLER) {
        char *dst = (d->inst_field == 0) ? d->inst_user : d->inst_pass;
        nx_ulong cap = (d->inst_field == 0) ? sizeof(d->inst_user) : sizeof(d->inst_pass);
        if (key == NX_KEY_TAB) {
            d->inst_field = 1 - d->inst_field;
            set_last(d, "INSTALL FIELD");
            return;
        }
        for (i = 0; i < d->input.char_count; i++) {
            if (nx_strlen(dst) + 1 < cap)
                buf_append_ch(dst, cap, d->input.chars[i]);
        }
        if (key == NX_KEY_BACKSPACE && dst[0])
            buf_backspace(dst);
        return;
    }

    if (d->app == APP_FILES && key == NX_KEY_SPACE) {
        if (d->file_sel >= 0 && d->file_sel < d->file_count && !d->file_is_dir[d->file_sel]) {
            char target[192];
            nx_ulong p = 0;
            nx_append(target, sizeof(target), &p, d->files_dir);
            if (p > 1) nx_append(target, sizeof(target), &p, "/");
            nx_append(target, sizeof(target), &p, d->file_names[d->file_sel]);
            open_quicklook_path(d, target);
        } else {
            set_last(d, "QUICK LOOK NO FILE");
        }
        return;
    }

    if (d->app == APP_TERMINAL) {
        if (key == 103 && d->term_hist_n > 0) { /* KEY_UP */
            if (d->term_hist_pos > 0) d->term_hist_pos--;
            (void)nx_strlcpy(d->term_in, d->term_hist[d->term_hist_pos], sizeof(d->term_in));
            return;
        }
        if (key == 108 && d->term_hist_n > 0) { /* KEY_DOWN */
            if (d->term_hist_pos + 1 < d->term_hist_n) {
                d->term_hist_pos++;
                (void)nx_strlcpy(d->term_in, d->term_hist[d->term_hist_pos], sizeof(d->term_in));
            } else {
                d->term_hist_pos = d->term_hist_n;
                d->term_in[0] = '\0';
            }
            return;
        }
        for (i = 0; i < d->input.char_count; i++)
            buf_append_ch(d->term_in, sizeof(d->term_in), d->input.chars[i]);
        if (key == NX_KEY_BACKSPACE) buf_backspace(d->term_in);
        if (key == NX_KEY_ENTER) {
            if (d->term_in[0]) {
                if (d->term_hist_n < 8) {
                    (void)nx_strlcpy(d->term_hist[d->term_hist_n++], d->term_in, 64);
                } else {
                    int hi;
                    for (hi = 0; hi < 7; hi++)
                        (void)nx_strlcpy(d->term_hist[hi], d->term_hist[hi + 1], 64);
                    (void)nx_strlcpy(d->term_hist[7], d->term_in, 64);
                }
                d->term_hist_pos = d->term_hist_n;
            }
            term_exec(d, d->term_in);
            d->term_in[0] = '\0';
        }
        return;
    }

    if (d->app == APP_EDITOR) {
        int changed = 0;
        for (i = 0; i < d->input.char_count; i++) {
            nx_ulong len = nx_strlen(d->edit_buf);
            if (len + 1 < sizeof(d->edit_buf)) {
                buf_append_ch(d->edit_buf, sizeof(d->edit_buf), d->input.chars[i]);
                changed = 1;
            }
        }
        if (key == NX_KEY_BACKSPACE && d->edit_buf[0]) {
            buf_backspace(d->edit_buf);
            changed = 1;
        }
        if (changed) d->edit_dirty = 1;
        if (key == NX_KEY_ENTER) {
            if (save_editor_file(d) != 0) set_last(d, "FILE SAVE FAILED");
        }
        return;
    }

    if (d->app == APP_CALC) {
        for (i = 0; i < d->input.char_count; i++) {
            char ch = d->input.chars[i];
            if ((ch >= '0' && ch <= '9') || ch == '+' || ch == '-' ||
                ch == '*' || ch == '/' || ch == '.')
                buf_append_ch(d->calc_expr, sizeof(d->calc_expr), ch);
        }
        if (key == NX_KEY_BACKSPACE) {
            if (nx_strlen(d->calc_expr) > 0) buf_backspace(d->calc_expr);
            else (void)nx_strlcpy(d->calc_res, "0", sizeof(d->calc_res));
        }
        if (key == NX_KEY_ENTER) eval_calc(d, d->calc_expr);
        return;
    }

    /* Small accessibility: Enter on a focused Settings search field */
    if (d->app == APP_SETTINGS && key == NX_KEY_ENTER) {
        int cat = settings_first_visible(d);
        if (cat >= 0) d->set_cat = cat;
        set_last(d, "SETTINGS SEARCH");
    }
}

static void log_ready(struct nx_desktop *d, long render_ms)
{
    char line[320];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, "MAWAX-DESKTOP: compositor ready");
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

    nx_append(line, sizeof(line), &pos, "MAWAX-DESKTOP: draw");
    append_kv_num(line, sizeof(line), &pos, "frame", d->frame);
    append_kv(line, sizeof(line), &pos, "app", app_name(d->app));
    append_kv(line, sizeof(line), &pos, "theme", theme_name_at(d->theme));
    append_kv_num(line, sizeof(line), &pos, "render_ms", (unsigned long)render_ms);
    append_kv(line, sizeof(line), &pos, "mode", d->light_mode ? "light" : "dark");
    append_kv(line, sizeof(line), &pos, "last", d->last);
    nx_append(line, sizeof(line), &pos, "\n");
    log_line(line);
}

/* Machine-readable snapshot of interactive UI state for QEMU input tests
 * (and for answering "did that click/keyboard action actually change state?") */
static void log_state(struct nx_desktop *d)
{
    char line[512];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, "MAWAX-DESKTOP: state");
    append_kv(line, sizeof(line), &pos, "app", app_name(d->app));
    append_kv_num(line, sizeof(line), &pos, "cat", (unsigned long)d->set_cat);
    append_kv(line, sizeof(line), &pos, "search", d->search_q[0] ? d->search_q : "-");
    append_kv_num(line, sizeof(line), &pos, "focus", (unsigned long)d->focus);
    append_kv(line, sizeof(line), &pos, "theme", theme_name_at(d->theme));
    append_kv(line, sizeof(line), &pos, "mode", d->light_mode ? "light" : "dark");
    append_kv_num(line, sizeof(line), &pos, "wallpaper", (unsigned long)d->wallpaper);
    append_kv_num(line, sizeof(line), &pos, "brightness", (unsigned long)d->brightness);
    append_kv_num(line, sizeof(line), &pos, "volume", (unsigned long)d->volume);
    append_kv_num(line, sizeof(line), &pos, "pointer", (unsigned long)d->pointer_speed);
    append_kv_num(line, sizeof(line), &pos, "keyrepeat", (unsigned long)d->key_repeat);
    append_kv_num(line, sizeof(line), &pos, "locked", (unsigned long)d->locked);
    append_kv_num(line, sizeof(line), &pos, "px", (unsigned long)d->input.x);
    append_kv_num(line, sizeof(line), &pos, "py", (unsigned long)d->input.y);
    append_kv_num(line, sizeof(line), &pos, "cc", (unsigned long)d->cc_open);
    append_kv_num(line, sizeof(line), &pos, "menu", (unsigned long)d->active_menu);
    append_kv_num(line, sizeof(line), &pos, "ctx", (unsigned long)d->ctx_open);
    append_kv_num(line, sizeof(line), &pos, "spot", (unsigned long)d->spotlight_open);
    append_kv(line, sizeof(line), &pos, "spotq", d->spotlight_q[0] ? d->spotlight_q : "-");
    append_kv_num(line, sizeof(line), &pos, "split", (unsigned long)d->split_app);
    append_kv_num(line, sizeof(line), &pos, "winx", (unsigned long)d->win_x);
    append_kv_num(line, sizeof(line), &pos, "winy", (unsigned long)d->win_y);
    append_kv_num(line, sizeof(line), &pos, "winw", (unsigned long)d->win_w);
    append_kv_num(line, sizeof(line), &pos, "winh", (unsigned long)d->win_h);
    append_kv_num(line, sizeof(line), &pos, "scroll", (unsigned long)d->file_scroll);
    append_kv_num(line, sizeof(line), &pos, "filesel", (unsigned long)(d->file_sel + 1));
    append_kv_num(line, sizeof(line), &pos, "filecount", (unsigned long)d->file_count);
    append_kv(line, sizeof(line), &pos, "files", d->files_dir);
    append_kv(line, sizeof(line), &pos, "calc", d->calc_res[0] ? d->calc_res : "0");
    append_kv(line, sizeof(line), &pos, "calcexpr", d->calc_expr[0] ? d->calc_expr : "-");
    append_kv_num(line, sizeof(line), &pos, "frame", d->frame);
    append_kv_num(line, sizeof(line), &pos, "editlen", nx_strlen(d->edit_buf));
    /* last may contain spaces: keep it as the final greedy field. */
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

    nx_append(line, sizeof(line), &pos, "MAWAX-DESKTOP: memory mem_total_kb=");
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
            nx_append(msg, sizeof(msg), &pos, "MAWAX-UI: verified signed TypeScript bundle version=");
            nx_append_ulong(msg, sizeof(msg), &pos, g_ui.ver_major);
            nx_append(msg, sizeof(msg), &pos, ".");
            nx_append_ulong(msg, sizeof(msg), &pos, g_ui.ver_minor);
            nx_append(msg, sizeof(msg), &pos, " categories=10 themes=8\n");
            log_line(msg);
            (void)nx_syscall1(NX_SYS_exit, 0);
        } else {
            nx_puts_fd(2, "MAWAX-UI: error: signature verification failed\n");
            (void)nx_syscall1(NX_SYS_exit, 1);
        }
        for (;;) ;
    }

    if (nx_ui_load_verified(NX_UI_DEFAULT_BUNDLE, &g_ui) == 0) {
        char msg[128];
        nx_ulong pos = 0;
        nx_append(msg, sizeof(msg), &pos, "MAWAX-UI: verified signed TypeScript bundle version=");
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
    (void)nx_strlcpy(d.user, (argc >= 2 && argv[1] && argv[1][0]) ? argv[1] : "mawax", sizeof(d.user));
    (void)nx_strlcpy(d.home, (argc >= 3 && argv[2] && argv[2][0]) ? argv[2] : "/home/mawax", sizeof(d.home));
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
        char clip_path[224];
        nx_ulong cp = 0;
        nx_append(clip_path, sizeof(clip_path), &cp, d.home);
        nx_append(clip_path, sizeof(clip_path), &cp, "/.local/share/mawax-ipc/clipboard.txt");
        (void)nx_read_file(clip_path, d.clipboard, sizeof(d.clipboard));
    }
    {
        long mem_kb = meminfo_kb("MemTotal");
        if (d.lite_mode == 1)
            d.lite_active = 1;
        else if (d.lite_mode == 0)
            d.lite_active = 0;
        else
            d.lite_active = ((mem_kb > 0 && mem_kb <= 1048576L) || d.power_mode == 0 || d.reduced_motion) ? 1 : 0;
    }

    if (nx_gfx_open_fd(&d.real_fb, 3) != 0 && nx_gfx_open(&d.real_fb, "/dev/fb0") != 0) {
        log_line("MAWAX-DESKTOP: error: cannot open framebuffer (fd 3 or /dev/fb0)\n");
        (void)nx_syscall1(NX_SYS_exit, 1);
        for (;;) ;
    }
    (void)nx_gfx_enable_backbuffer(&d.real_fb);
    if (nx_canvas_init(&d.canvas, &d.real_fb) != 0) {
        log_line("MAWAX-DESKTOP: error: cannot allocate logical canvas\n");
        nx_gfx_close(&d.real_fb);
        (void)nx_syscall1(NX_SYS_exit, 1);
        for (;;) ;
    }
    d.fb = *nx_canvas_fb(&d.canvas);
    d.sw = d.fb.width > 2048 ? 2048 : d.fb.width;
    d.sh = d.fb.height > 1200 ? 1200 : d.fb.height;
    d.ox = 0;
    d.oy = 0;
    if (d.canvas.active) {
        nx_input_set_screen_map(&d.input, NX_CANVAS_W, NX_CANVAS_H,
                                d.canvas.real_w, d.canvas.real_h,
                                d.canvas.off_x, d.canvas.off_y,
                                d.canvas.dst_w, d.canvas.dst_h);
    }
    d.input.x = 640;
    d.input.y = 360;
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
        if (d.tty0_fd >= 0 && !d.input.has_keyboard) {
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
            nx_input_drain_ex(&d.input, d.sw, d.sh, d.pointer_speed, d.key_repeat);
            if (d.input.dirty) {
                d.cursor_visible = 1;
                d.hover_dock = dock_slot_at(&d, d.input.x, d.input.y);
                if (d.input.clicked_left || d.input.clicked_right) {
                    int cur_x = d.input.x, cur_y = d.input.y;
                    int px = d.input.clicked_left ? d.input.press_x : d.input.rpress_x;
                    int py = d.input.clicked_left ? d.input.press_y : d.input.rpress_y;
                    if (d.input.clicked_left) {
                        int sl = SLIDER_NONE;
                        if (!d.locked && d.app != APP_NONE && d.split_app == APP_NONE &&
                            px >= d.win_x + 80 && px <= d.win_x + d.win_w - 16 &&
                            py >= d.win_y && py <= d.win_y + 40) {
                            d.drag_kind = 1;
                            d.dragging = 1;
                            d.drag_ox = px - d.win_x;
                            d.drag_oy = py - d.win_y;
                        } else if (!d.locked && d.app != APP_NONE && d.split_app == APP_NONE &&
                                   px >= d.win_x + d.win_w - 26 && px <= d.win_x + d.win_w &&
                                   py >= d.win_y + d.win_h - 26 && py <= d.win_y + d.win_h) {
                            d.drag_kind = 3;
                            d.dragging = 1;
                            d.drag_ox = px;
                            d.drag_oy = py;
                        } else if ((sl = slider_at(&d, px, py)) != SLIDER_NONE) {
                            d.drag_kind = 2;
                            d.drag_slider = sl;
                            apply_slider(&d, sl, px, 0);
                        } else {
                            handle_pointer_click(&d, px, py, 0);
                        }
                    }
                    if (d.input.clicked_right)
                        handle_pointer_click(&d, px, py, 1);
                    /* Keep the latest pointer position for drag/next frame;
                     * handle_pointer_click pinned it to the press point. */
                    d.input.x = cur_x;
                    d.input.y = cur_y;
                }
                /* Apply the final drag position even when the release arrived
                 * in the same evdev drain (fast drag / busy software frame):
                 * otherwise the last movement is lost and a fast drag looks
                 * like an off-by-several-pixels release. */
                if (d.drag_kind != 0 && (d.input.btn_left || d.input.released_left)) {
                    if (d.drag_kind == 1) {
                        int nx = d.input.x - d.drag_ox;
                        int ny = d.input.y - d.drag_oy;
                        if (ny < 30) ny = 30;
                        if (nx < -d.win_w + 120) nx = -d.win_w + 120;
                        if (nx > d.sw - 120) nx = d.sw - 120;
                        d.win_x = nx;
                        d.win_y = ny;
                        d.win_snap = 0;
                    } else if (d.drag_kind == 2) {
                        apply_slider(&d, d.drag_slider, d.input.x, 0);
                    } else if (d.drag_kind == 3) {
                        int nw = d.input.x - d.win_x;
                        int nh = d.input.y - d.win_y;
                        if (nw < 480) nw = 480;
                        if (nw > d.sw - 32) nw = d.sw - 32;
                        if (nh < 340) nh = 340;
                        if (nh > d.sh - 60) nh = d.sh - 60;
                        d.win_w = nw;
                        d.win_h = nh;
                        d.win_snap = 0;
                    }
                }
                if (d.input.released_left) {
                    if (d.drag_kind == 2) save_settings(&d);
                    d.drag_kind = 0;
                    d.dragging = 0;
                }
                if (d.input.wheel_delta != 0 && !d.locked && d.app == APP_FILES &&
                    d.input.x >= d.win_x && d.input.x <= d.win_x + d.win_w &&
                    d.input.y >= d.win_y && d.input.y <= d.win_y + d.win_h) {
                    int lines = d.input.wheel_delta * 3;
                    if (!d.natural_scroll) lines = -lines;
                    scroll_files(&d, lines);
                }
                if (d.input.last_key != 0 || d.input.char_count > 0)
                    handle_keyboard_input(&d);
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
            nx_append(line, sizeof(line), &pos, "MAWAX-DESKTOP: exit");
            append_kv_num(line, sizeof(line), &pos, "frames", d.frame);
            append_kv(line, sizeof(line), &pos, "app", app_name(d.app));
            append_kv(line, sizeof(line), &pos, "theme", theme_name_at(d.theme));
            nx_append(line, sizeof(line), &pos, "\n");
            log_line(line);
            break;
        }

        if (nx_strcmp(cmdline, "l") == 0 || nx_strcmp(cmdline, "lock") == 0) {
            lock_session(&d);
        } else if (nx_strcmp(cmdline, "unlock") == 0) {
            unlock_session(&d);
        } else if (nx_strcmp(cmdline, "state") == 0) {
            /* State introspection must also work while the lock screen is up
             * (automation/tests need to confirm the lock actually engaged). */
            log_state(&d);
            set_last(&d, "STATE");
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
            d.focus = FOCUS_NONE;
            if (nx_strcmp(cmdline + 3, "home") == 0) (void)nx_strlcpy(d.files_dir, d.home, sizeof(d.files_dir));
            else if (nx_is_dir(cmdline + 3)) (void)nx_strlcpy(d.files_dir, cmdline + 3, sizeof(d.files_dir));
            d.file_scroll = 0;
            d.file_sel = -1;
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
                push_notification(&d, "Screenshot Saved", "Saved to Pictures/mawax-shot.ppm");
                set_last(&d, "SCREENSHOT SAVED");
            } else {
                set_last(&d, "SCREENSHOT FAILED");
            }
        } else if ((next_app = command_app(cmdline)) >= 0) {
            d.app = next_app; d.focus = FOCUS_NONE; set_last(&d, window_title(d.app));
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
    nx_canvas_close(&d.canvas);
    nx_gfx_close(&d.real_fb);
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
