/*
 * MAWAX OS - mawax-login (Phase 3)
 *
 * Freestanding text-mode login program for the MAWAX serial console.
 * Reads account records from /etc/mawax/users.conf (root-owned, mode 0600)
 * and verifies passwords against standard PHC Argon2id strings using the
 * pinned PHC reference implementation (system/include/mawax_argon2.h).
 *
 * On success it drops to the account's gid/uid (setgid then setuid), changes
 * to the account's home directory and execs /usr/bin/mawax-sh. On failure
 * it logs a deterministic marker and prompts again.
 *
 * Account file format: <name>:<uid>:<gid>:<home>:<argon2id-phc>
 * Development credentials in the M3 image are documented in docs/security.md;
 * production credential enrollment belongs to the deferred installer.
 *
 * Phase 5: when /etc/mawax/session.conf selects "desktop", login renders a
 * MAWAX-owned graphical login screen directly into /dev/fb0 (software
 * rendering, system/include/mawax_gfx.h) while still accepting the
 * credentials over the serial console. After successful Argon2id
 * verification it drops privileges and execs /usr/bin/mawax-desktop, passing
 * the already-open framebuffer as fd 3 so the unprivileged desktop process
 * never needs raw access to /dev/fb0. The "shell" session keeps the original
 * text-mode behavior used by the M3/M4 regression tests.
 */

#include "mawax_argon2.h"
#include "mawax_gfx.h"
#include "mawax_input.h"

#define USERS_CONF "/etc/mawax/users.conf"
#define SESSION_CONF "/etc/mawax/session.conf"
#define SHELL_PATH "/usr/bin/mawax-sh"
#define DESKTOP_PATH "/usr/bin/mawax-desktop"

struct nx_account {
    char name[32];
    long uid;
    long gid;
    char home[128];
    char phc[NX_ARGON2_PHC_MAX];
};

static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static void wipe(void *p, nx_ulong n)
{
    volatile unsigned char *v = (volatile unsigned char *)p;

    while (n-- > 0)
        *v++ = 0;
}

static int split_field(char **cursor, char **field)
{
    char *p = *cursor;

    if (p == NULL || *p == '\0')
        return -1;
    *field = p;
    while (*p != '\0' && *p != ':') {
        if (*p == '\n' || *p == '\r') {
            *p = '\0';
            *cursor = p;
            return 0;
        }
        p++;
    }
    if (*p == ':') {
        *p = '\0';
        *cursor = p + 1;
    } else {
        *cursor = p;
    }
    return 0;
}

static int load_account(const char *name, struct nx_account *out)
{
    char file[4096];
    nx_ulong len;
    char *line;

    len = nx_read_file(USERS_CONF, file, sizeof(file));
    if (len == 0)
        return -1;

    line = file;
    while (*line != '\0') {
        char *line_end = line;
        char *cursor;
        char *f_name;
        char *f_uid;
        char *f_gid;
        char *f_home;
        char *f_phc;
        unsigned long uid;
        unsigned long gid;

        while (*line_end != '\0' && *line_end != '\n')
            line_end++;
        if (*line_end == '\n')
            *line_end++ = '\0';

        if (line[0] != '\0' && line[0] != '#') {
            cursor = line;
            if (split_field(&cursor, &f_name) == 0 &&
                split_field(&cursor, &f_uid) == 0 &&
                split_field(&cursor, &f_gid) == 0 &&
                split_field(&cursor, &f_home) == 0 &&
                split_field(&cursor, &f_phc) == 0 &&
                nx_strcmp(f_name, name) == 0 &&
                nx_parse_ulong(f_uid, &uid) == 0 &&
                nx_parse_ulong(f_gid, &gid) == 0) {
                (void)nx_strlcpy(out->name, f_name, sizeof(out->name));
                out->uid = (long)uid;
                out->gid = (long)gid;
                (void)nx_strlcpy(out->home, f_home, sizeof(out->home));
                (void)nx_strlcpy(out->phc, f_phc, sizeof(out->phc));
                wipe(file, sizeof(file));
                return 0;
            }
        }
        line = line_end;
    }
    wipe(file, sizeof(file));
    return -1;
}

static int open_console_tty(void)
{
    static const char *candidates[] = {
        "/dev/ttyS0", "/dev/tty0", "/dev/console"
    };
    int i;

    for (i = 0; i < (int)NX_ARRAY_LEN(candidates); i++) {
        int fd = nx_open(candidates[i], NX_O_RDWR | NX_O_NOCTTY | NX_O_CLOEXEC);

        if (fd >= 0)
            return fd;
    }
    return -1;
}

static void print_number(const char *label, long value, const char *suffix)
{
    nx_puts_fd(1, label);
    nx_put_ulong_fd(1, (unsigned long)value);
    nx_puts_fd(1, suffix);
}

static long now_ms(void)
{
    struct nx_timespec ts;

    if (nx_syscall2(NX_SYS_clock_gettime, 1, (long)&ts) != 0)
        return 0;
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static int session_is_desktop(void)
{
    char buf[32];
    nx_ulong len;

    len = nx_read_file(SESSION_CONF, buf, sizeof(buf));
    if (len == 0)
        return 0;
    (void)nx_trim_trailing(buf, len);
    return nx_strcmp(buf, "desktop") == 0;
}

/* ------------------------------------------------------------------ */
/* Phase 5 graphical login screen (software rendering into /dev/fb0)   */
/* ------------------------------------------------------------------ */

struct nx_login_screen {
    struct nx_fb *fb;
    struct nx_canvas *canvas;
    int ox;
    int oy;
    int cursor_visible;
    int cx;
    int cy;
};

static void login_round(struct nx_login_screen *s, int x, int y, int w, int h,
                        int r, unsigned int c)
{
    nx_gfx_round_rect(s->fb, s->ox + x, s->oy + y, w, h, r, c);
}

static void login_outline(struct nx_login_screen *s, int x, int y, int w,
                          int h, int r, int t, unsigned int c)
{
    nx_gfx_round_outline(s->fb, s->ox + x, s->oy + y, w, h, r, t, c);
}

static void draw_login_screen(struct nx_login_screen *s, const char *user,
                              int pass_len, int stage, int error)
{
    const unsigned int bg_top = NX_RGB(0x09, 0x11, 0x1E);
    const unsigned int bg_bottom = NX_RGB(0x11, 0x22, 0x38);
    const unsigned int card = NX_RGB(0x13, 0x1D, 0x2C);
    const unsigned int card_rim = NX_RGB(0x33, 0x41, 0x55);
    const unsigned int field = NX_RGB(0x0B, 0x12, 0x1D);
    const unsigned int border = NX_RGB(0x2B, 0x3A, 0x4E);
    const unsigned int accent = NX_RGB(0x0A, 0x84, 0xFF);
    const unsigned int text = NX_RGB(0xF8, 0xFA, 0xFC);
    const unsigned int muted = NX_RGB(0x94, 0xA3, 0xB8);
    const unsigned int danger = NX_RGB(0xFF, 0x5F, 0x56);
    const unsigned int ok = NX_RGB(0x30, 0xD1, 0x58);
    int cx = 640;
    int card_x = 410;
    int card_y = 140;
    int card_w = 460;
    int card_h = 432;
    int i;

    /* Calm atmospheric wallpaper gradient */
    nx_gfx_gradient(s->fb, s->ox, s->oy, 1280, 720, bg_top, bg_bottom);
    nx_gfx_glow(s->fb, s->ox + 340, s->oy + 190, 340, NX_RGB(0x1D, 0x4E, 0xD8), 55);
    nx_gfx_glow(s->fb, s->ox + 940, s->oy + 530, 360, NX_RGB(0x0E, 0x74, 0x90), 50);

    /* Minimal wordmark */
    nx_gfx_text12_center(s->fb, s->ox + cx, s->oy + 64, 3, text, "MAWAX OS");

    /* Frosted glass card with subtle neutral 1px rim (no bright colored border) */
    nx_gfx_blend_round_rect(s->fb, s->ox + card_x + 8, s->oy + card_y + 12,
                            card_w, card_h, 22, NX_RGB(0x00, 0x00, 0x00), 105);
    nx_gfx_blend_round_rect(s->fb, s->ox + card_x, s->oy + card_y,
                            card_w, card_h, 22, card, 232);
    login_outline(s, card_x, card_y, card_w, card_h, 22, 1, card_rim);

    /* Clean circular user avatar */
    nx_gfx_aa_circle(s->fb, s->ox + cx, s->oy + card_y + 66, 32, NX_RGB(0x25, 0x35, 0x4B));
    nx_gfx_aa_circle(s->fb, s->ox + cx, s->oy + card_y + 57, 10, text);
    nx_gfx_round_rect(s->fb, s->ox + cx - 17, s->oy + card_y + 70, 34, 15, 7, text);

    nx_gfx_text12_center(s->fb, s->ox + cx, s->oy + card_y + 112, 2, text,
                         user[0] ? user : "Sign in");

    /* Username input field (x=462..818, y=310..352) */
    nx_gfx_text12(s->fb, s->ox + card_x + 54, s->oy + card_y + 150, 1, muted, "Username");
    login_round(s, card_x + 52, card_y + 170, card_w - 104, 42, 10, field);
    login_outline(s, card_x + 52, card_y + 170, card_w - 104, 42, 10, 1,
                  stage == 0 ? accent : border);
    nx_gfx_text12(s->fb, s->ox + card_x + 68, s->oy + card_y + 185, 1,
                  user[0] ? text : muted, user[0] ? user : "Enter username");

    /* Password input field (x=462..818, y=386..428) */
    nx_gfx_text12(s->fb, s->ox + card_x + 54, s->oy + card_y + 226, 1, muted, "Password");
    login_round(s, card_x + 52, card_y + 246, card_w - 104, 42, 10, field);
    login_outline(s, card_x + 52, card_y + 246, card_w - 104, 42, 10, 1,
                  stage >= 1 ? accent : border);
    if (pass_len > 0) {
        char mask[32];
        int n = pass_len > 24 ? 24 : pass_len;
        for (i = 0; i < n; i++)
            mask[i] = '*';
        mask[n] = '\0';
        nx_gfx_text12(s->fb, s->ox + card_x + 68, s->oy + card_y + 261, 1, text, mask);
    } else {
        nx_gfx_text12(s->fb, s->ox + card_x + 68, s->oy + card_y + 261, 1, muted, "Enter password");
    }

    /* Prominent Sign In button (x=462..818, y=456..498) */
    login_round(s, card_x + 52, card_y + 316, card_w - 104, 42, 10, accent);
    nx_gfx_text12_center(s->fb, s->ox + cx, s->oy + card_y + 331, 1, text,
                         stage == 2 ? "Signing in..." : "Sign In");

    /* Subtle status feedback (only when needed; zero dev footer clutter) */
    if (stage == 1 && pass_len > 0) {
        nx_gfx_text12_center(s->fb, s->ox + cx, s->oy + card_y + 378, 1, muted,
                             "Verifying credentials...");
    } else if (stage == 2) {
        nx_gfx_text12_center(s->fb, s->ox + cx, s->oy + card_y + 378, 1, ok,
                             "Welcome back");
    } else if (error) {
        nx_gfx_text12_center(s->fb, s->ox + cx, s->oy + card_y + 378, 1, danger,
                             "Incorrect username or password");
    }

    if (s->cursor_visible)
        nx_gfx_cursor(s->fb, s->ox + s->cx, s->oy + s->cy);

    nx_canvas_present(s->canvas);
}

static void tty_set_raw(int fd)
{
    struct nx_termios tio;
    if (fd < 0)
        return;
    if (nx_syscall3(NX_SYS_ioctl, fd, NX_TCGETS, (long)&tio) == 0) {
        tio.lflag &= ~(unsigned int)(0x0002U | NX_ECHO); /* ~ICANON & ~ECHO */
        (void)nx_syscall3(NX_SYS_ioctl, fd, NX_TCSETS, (long)&tio);
    }
}

/* Returns 1 if credentials collected via interactive VMware/hardware GUI
 * (tty0 keyboard + evdev mouse), or 0 if serial console (fd 0) took over. */
static int gui_poll_interactive(struct nx_login_screen *s, int tty0_fd,
                                struct nx_input_state *in,
                                char *user, nx_ulong ucap,
                                char *pass, nx_ulong pcap)
{
    int field = 0; /* 0 = username, 1 = password */
    nx_ulong ulen = 0, plen = 0;

    user[0] = '\0';
    pass[0] = '\0';

    for (;;) {
        struct nx_pollfd pfds[2 + NX_MAX_EVDEV];
        unsigned long nfds = 0;
        int i, tty0_idx = -1;
        long pr;

        pfds[nfds].fd = 0;
        pfds[nfds].events = NX_POLLIN;
        pfds[nfds].revents = 0;
        nfds++;

        /* Prefer decoded evdev keyboard events when a real keyboard exists;
         * tty0 is the fallback for systems whose keys only reach the VT. */
        if (tty0_fd >= 0 && !in->has_keyboard) {
            tty0_idx = (int)nfds;
            pfds[nfds].fd = tty0_fd;
            pfds[nfds].events = NX_POLLIN;
            pfds[nfds].revents = 0;
            nfds++;
        }
        for (i = 0; i < in->count; i++) {
            pfds[nfds].fd = in->fds[i];
            pfds[nfds].events = NX_POLLIN;
            pfds[nfds].revents = 0;
            nfds++;
        }

        pr = nx_poll(pfds, nfds, -1);
        if (pr < 0)
            continue;

        /* Serial console (QEMU automated test) takes priority if bytes arrive on fd 0 */
        if (pfds[0].revents & NX_POLLIN)
            return 0;

        /* Mouse / evdev clicks on Username, Password, or Sign In button */
        if (in->count > 0) {
            nx_input_drain(in, 1280, 720);
            if (in->dirty) {
                s->cursor_visible = 1;
                s->cx = in->x;
                s->cy = in->y;
                if (in->clicked_left) {
                    if (in->x >= 462 && in->x <= 818 && in->y >= 310 && in->y <= 352) {
                        field = 0;
                    } else if (in->x >= 462 && in->x <= 818 && in->y >= 386 && in->y <= 428) {
                        field = 1;
                    } else if (in->x >= 462 && in->x <= 818 && in->y >= 456 && in->y <= 498) {
                        if (ulen > 0)
                            return 1;
                        field = 0;
                    }
                }
                /* Real evdev keyboard events (VMware / physical machines). */
                if (in->has_keyboard) {
                    if (in->last_key == NX_KEY_TAB) {
                        field = field ? 0 : 1;
                    } else if (in->last_key == NX_KEY_ENTER) {
                        if (field == 0 && ulen > 0 && plen == 0) {
                            field = 1;
                        } else if (ulen > 0) {
                            return 1;
                        }
                    } else if (in->last_key == NX_KEY_BACKSPACE) {
                        if (field == 0 && ulen > 0) user[--ulen] = '\0';
                        else if (field == 1 && plen > 0) pass[--plen] = '\0';
                    }
                    for (i = 0; i < in->char_count; i++) {
                        char ch = in->chars[i];
                        if (field == 0 && ulen + 1 < ucap) {
                            user[ulen++] = ch;
                            user[ulen] = '\0';
                        } else if (field == 1 && plen + 1 < pcap) {
                            pass[plen++] = ch;
                            pass[plen] = '\0';
                        }
                    }
                }
                draw_login_screen(s, user, (int)plen, field, 0);
            }
        }

        /* Live keyboard typing from /dev/tty0 (VMware / physical laptop) */
        if (tty0_idx >= 0 && (pfds[tty0_idx].revents & NX_POLLIN)) {
            char ch = 0;
            while (nx_read(tty0_fd, &ch, 1) == 1) {
                if (ch == '\t') {
                    field = field ? 0 : 1;
                } else if (ch == '\r' || ch == '\n') {
                    if (field == 0 && ulen > 0 && plen == 0) {
                        field = 1;
                    } else if (ulen > 0) {
                        return 1;
                    }
                } else if (ch == 0x7f || ch == 0x08) {
                    if (field == 0 && ulen > 0) user[--ulen] = '\0';
                    else if (field == 1 && plen > 0) pass[--plen] = '\0';
                } else if (ch >= 0x20 && ch <= 0x7e) {
                    if (field == 0 && ulen + 1 < ucap) {
                        user[ulen++] = ch;
                        user[ulen] = '\0';
                    } else if (field == 1 && plen + 1 < pcap) {
                        pass[plen++] = ch;
                        pass[plen] = '\0';
                    }
                }
            }
            draw_login_screen(s, user, (int)plen, field, 0);
        }
    }
}

static void render_login_stage(struct nx_login_screen *s, const char *stage,
                               const char *user, int pass_len, int stage_id,
                               int error)
{
    long t0 = now_ms();
    long ms;

    draw_login_screen(s, user, pass_len, stage_id, error);
    ms = now_ms() - t0;
    nx_puts_fd(1, "MAWAX-GUI: screen stage=");
    nx_puts_fd(1, stage);
    print_number(" width=", s->canvas->real->width, "");
    print_number(" height=", s->canvas->real->height, "");
    print_number(" bpp=", s->canvas->real->bpp, " logical=1280x720");
    print_number(" render_ms=", ms, "\n");
}

__attribute__((noreturn)) void login_main(void)
{
    int tty;
    int tty0_fd = -1;
    int desktop;
    struct nx_fb fb;
    struct nx_canvas canvas;
    struct nx_input_state input;
    int have_fb = 0;
    struct nx_login_screen screen;
    char username[40];
    char password[160];
    char shown_user[40];
    struct nx_account acct;

    tty = open_console_tty();
    if (tty < 0)
        exit_now(1);
    (void)nx_dup2(tty, 0);
    (void)nx_dup2(tty, 1);
    (void)nx_dup2(tty, 2);
    if (tty > 2)
        nx_close(tty);
    /* dup2(tty, tty) would leave FD_CLOEXEC set if open returned one of the
     * standard descriptors; always make sure stdio survives execve. */
    (void)nx_clear_cloexec(0);
    (void)nx_clear_cloexec(1);
    (void)nx_clear_cloexec(2);
    (void)nx_setsid();

    memset(&screen, 0, sizeof(screen));
    memset(&canvas, 0, sizeof(canvas));
    memset(&input, 0, sizeof(input));
    desktop = session_is_desktop();
    if (desktop) {
        if (nx_gfx_open(&fb, "/dev/fb0") == 0) {
            (void)nx_gfx_enable_backbuffer(&fb);
            if (nx_canvas_init(&canvas, &fb) != 0) {
                nx_gfx_close(&fb);
                desktop = 0;
                nx_puts_fd(1,
                           "MAWAX-GUI: error: cannot allocate logical canvas, falling back to text session\n");
            } else {
                have_fb = 1;
                screen.canvas = &canvas;
                screen.fb = nx_canvas_fb(&canvas);
                screen.ox = (screen.fb->width - 1280) / 2;
                screen.oy = (screen.fb->height - 720) / 2;
                screen.cx = 640;
                screen.cy = 360;
                tty0_fd = nx_open("/dev/tty0", NX_O_RDONLY | NX_O_NONBLOCK | NX_O_NOCTTY | NX_O_CLOEXEC);
                tty_set_raw(tty0_fd);
                nx_input_init(&input, 640, 360);
                if (canvas.active) {
                    nx_input_set_screen_map(&input, NX_CANVAS_W, NX_CANVAS_H,
                                            canvas.real_w, canvas.real_h,
                                            canvas.off_x, canvas.off_y,
                                            canvas.dst_w, canvas.dst_h);
                }
                render_login_stage(&screen, "credentials", "", 0, 0, 0);
            }
        } else {
            desktop = 0;
            nx_puts_fd(1,
                       "MAWAX-GUI: error: cannot open /dev/fb0, falling back to text session\n");
        }
    }

    nx_puts_fd(1, "\nMAWAX-LOGIN: ready\n");
    shown_user[0] = '\0';

    for (;;) {
        int eof = 0;
        long ulen;
        int have_user = 0;
        int from_gui = 0;

        nx_puts_fd(1, "\nmawax login: ");
        if (desktop && have_fb)
            from_gui = gui_poll_interactive(&screen, tty0_fd, &input,
                                            username, sizeof(username),
                                            password, sizeof(password));
        if (!from_gui) {
            ulen = nx_read_line(0, username, sizeof(username), &eof);
            if (ulen <= 0) {
                if (eof)
                    nx_sleep_ms(200);
                continue;
            }
            if (username[0] == '\0')
                continue;
            (void)nx_strlcpy(shown_user, username, sizeof(shown_user));

            if (desktop)
                render_login_stage(&screen, "password", shown_user, 0, 1, 0);

            /* Disable tty echo before printing the prompt so input that arrives
             * immediately after the prompt cannot race the echo-off ioctl. */
            (void)nx_tty_set_echo(0, 0);
            nx_puts_fd(1, "Password: ");
            (void)nx_read_line(0, password, sizeof(password), &eof);
            (void)nx_tty_set_echo(0, 1);
            nx_puts_fd(1, "\n");
        } else {
            (void)nx_strlcpy(shown_user, username, sizeof(shown_user));
        }

        if (desktop) {
            nx_ulong plen = nx_strlen(password);

            if (plen > 24)
                plen = 24;
            render_login_stage(&screen, "verifying", shown_user,
                               (int)plen, 1, 0);
        }

        if (load_account(username, &acct) == 0) {
            if (nx_argon2id_verify(acct.phc, password) == 1)
                have_user = 1;
        }
        wipe(password, sizeof(password));

        if (!have_user) {
            if (desktop)
                render_login_stage(&screen, "error", shown_user, 0, 0, 1);
            nx_puts_fd(1, "MAWAX-AUTH: login failed user=");
            nx_puts_fd(1, username);
            nx_puts_fd(1, "\nLogin incorrect\n");
            nx_sleep_ms(500);
            continue;
        }

        int launch_desktop = (desktop && have_fb);

        if (acct.uid == 0 && nx_path_exists("/media/iso/mawax/BOOTX64.EFI"))
            launch_desktop = 0;

        if (desktop)
            render_login_stage(&screen, "granted", shown_user, 5, 2, 0);
        nx_puts_fd(1, "MAWAX-AUTH: login ok user=");
        nx_puts_fd(1, acct.name);
        print_number(" uid=", acct.uid, "");
        print_number(" gid=", acct.gid, "");
        if (launch_desktop) {
            int evi;
            char evp[32];
            for (evi = 0; evi < 8; evi++) {
                nx_ulong ep = 0;
                nx_append(evp, sizeof(evp), &ep, "/dev/input/event");
                nx_append_ulong(evp, sizeof(evp), &ep, (unsigned long)evi);
                (void)nx_chown(evp, 0, acct.gid);
                (void)nx_chmod(evp, 0640);
            }
            (void)nx_chown("/dev/snd/pcmC0D0p", 0, acct.gid);
            (void)nx_chmod("/dev/snd/pcmC0D0p", 0660);
            (void)nx_chown("/dev/snd/controlC0", 0, acct.gid);
            (void)nx_chmod("/dev/snd/controlC0", 0660);
            nx_puts_fd(1, " session=desktop\n");
        }
        else if (acct.uid == 0 && nx_path_exists("/media/iso/mawax/BOOTX64.EFI"))
            nx_puts_fd(1, " session=installer-shell\n");
        else
            nx_puts_fd(1, " session=shell\n");

        if (nx_setgid(acct.gid) != 0) {
            nx_puts_fd(1, "MAWAX-LOGIN: error: setgid failed\n");
            nx_sleep_ms(500);
            continue;
        }
        if (nx_setuid(acct.uid) != 0) {
            nx_puts_fd(1, "MAWAX-LOGIN: error: setuid failed\n");
            exit_now(1);
        }
        if (nx_chdir(acct.home) != 0)
            (void)nx_chdir("/");

        if (launch_desktop) {
            /* Hand the privileged framebuffer file description to the
             * unprivileged desktop session as fd 3 (clear close-on-exec). */
            if (fb.fd != 3) {
                (void)nx_dup2(fb.fd, 3);
            }
            (void)nx_clear_cloexec(3);
        }

        {
            char home_env[160];
            char user_env[48];
            nx_ulong pos;

            pos = 0;
            nx_append(home_env, sizeof(home_env), &pos, "HOME=");
            nx_append(home_env, sizeof(home_env), &pos, acct.home);
            pos = 0;
            nx_append(user_env, sizeof(user_env), &pos, "USER=");
            nx_append(user_env, sizeof(user_env), &pos, acct.name);

            if (launch_desktop) {
                char *const argv[] = {
                    (char *)"mawax-desktop",
                    acct.name,
                    acct.home,
                    NULL
                };
                char *const envp[] = {
                    (char *)"PATH=/usr/bin:/sbin:/usr/sbin:/bin",
                    home_env,
                    user_env,
                    (char *)"SHELL=" DESKTOP_PATH,
                    (char *)"TERM=linux",
                    NULL
                };

                (void)nx_execve(DESKTOP_PATH, argv, envp);
                nx_puts_fd(2, "MAWAX-LOGIN: error: cannot exec " DESKTOP_PATH "\n");
                nx_sleep_ms(500);
                continue;
            }

            {
                char *const argv[] = {
                    (char *)"mawax-sh",
                    acct.name,
                    acct.home,
                    NULL
                };
                char *const envp[] = {
                    (char *)"PATH=/usr/bin:/sbin:/usr/sbin:/bin",
                    home_env,
                    user_env,
                    (char *)"SHELL=" SHELL_PATH,
                    (char *)"TERM=linux",
                    NULL
                };

                (void)nx_execve(SHELL_PATH, argv, envp);
            }
        }
        nx_puts_fd(2, "MAWAX-LOGIN: error: cannot exec " SHELL_PATH "\n");
        nx_sleep_ms(500);
    }
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "and $-16, %%rsp\n"
        "call login_main\n"
        "1: jmp 1b\n"
        :
        :
        : "memory");
}
