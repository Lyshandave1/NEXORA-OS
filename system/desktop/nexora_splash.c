/*
 * NEXORA OS - graphical boot splash service (Phase 5)
 *
 * Freestanding oneshot service launched by PID 1 after boot-report. Renders
 * the NEXORA boot splash directly into /dev/fb0 using software rendering
 * (system/include/nexora_gfx.h) and holds it briefly so the display shows a
 * branded boot state before the graphical login screen is drawn by
 * nexora-login. Logs only to the serial console so the framebuffer artwork is
 * not overwritten by terminal text.
 */

#include "nexora_gfx.h"

#define SPLASH_HOLD_MS 2500

static int serial_fd = -1;

static void slog(const char *s)
{
    nx_puts_fd(serial_fd, s);
}

static void slog_num(const char *label, long value, const char *suffix)
{
    char buf[64];
    nx_ulong pos = 0;

    nx_append(buf, sizeof(buf), &pos, label);
    nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)value);
    nx_append(buf, sizeof(buf), &pos, suffix);
    slog(buf);
}

static long now_ms(void)
{
    struct nx_timespec ts;

    if (nx_syscall2(NX_SYS_clock_gettime, 1, (long)&ts) != 0)
        return 0;
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

__attribute__((noreturn)) void splash_main(void)
{
    struct nx_fb fb;
    long t0 = now_ms();
    int cx, cy;

    serial_fd = nx_open("/dev/ttyS0", NX_O_WRONLY | NX_O_NOCTTY | NX_O_CLOEXEC);
    if (serial_fd < 0)
        serial_fd = 1;

    if (nx_gfx_open(&fb, "/dev/fb0") != 0) {
        slog("NEXORA-SPLASH: error: cannot open /dev/fb0\n");
        (void)nx_syscall1(NX_SYS_exit, 1);
        for (;;)
            ;
    }
    cx = fb.width / 2;
    cy = fb.height / 2;

    /* Deep navy to teal vertical gradient background. */
    nx_gfx_gradient(&fb, 0, 0, fb.width, fb.height,
                    NX_RGB(0x05, 0x12, 0x22), NX_RGB(0x0C, 0x2E, 0x4A));

    /* Decorative brand rings behind the wordmark. */
    nx_gfx_ring(&fb, fb.width - 170, fb.height - 150, 150, 2,
                NX_RGB(0x16, 0x4E, 0x63));
    nx_gfx_ring(&fb, fb.width - 170, fb.height - 150, 96, 2,
                NX_RGB(0x18, 0x5E, 0x73));
    nx_gfx_circle(&fb, 120, 130, 54, NX_RGB(0x0F, 0x3A, 0x55));
    nx_gfx_ring(&fb, 120, 130, 54, 2, NX_RGB(0x2D, 0xD4, 0xBF));

    /* Brand card. */
    {
        int card_w = 760;
        int card_h = 250;
        int card_x = cx - card_w / 2;
        int card_y = cy - card_h / 2 - 40;

        nx_gfx_round_rect(&fb, card_x, card_y, card_w, card_h, 28,
                          NX_RGB(0x0A, 0x1E, 0x33));
        nx_gfx_round_outline(&fb, card_x, card_y, card_w, card_h, 28, 2,
                             NX_RGB(0x2D, 0xD4, 0xBF));
        nx_gfx_text_center(&fb, cx, card_y + 42, 8, NX_RGB(0xF2, 0xF7, 0xFA),
                           "NEXORA OS");
        nx_gfx_text_center(&fb, cx, card_y + 128, 2, NX_RGB(0x8F, 0xC9, 0xD8),
                           "INDEPENDENT LINUX-BASED OPERATING SYSTEM");
        nx_gfx_text_center(&fb, cx, card_y + 170, 2, NX_RGB(0x5E, 0xE0, 0xCE),
                           "OWN USERSPACE  -  NO TELEMETRY  -  SECURE BOOT");
    }

    /* Progress bar and status line. */
    {
        int bar_w = 520;
        int bar_x = cx - bar_w / 2;
        int bar_y = cy + 190;

        nx_gfx_round_rect(&fb, bar_x, bar_y, bar_w, 12, 6,
                          NX_RGB(0x12, 0x33, 0x4C));
        nx_gfx_round_rect(&fb, bar_x, bar_y, (bar_w * 72) / 100, 12, 6,
                          NX_RGB(0x2D, 0xD4, 0xBF));
        nx_gfx_text_center(&fb, cx, bar_y + 34, 2, NX_RGB(0xC9, 0xE3, 0xEE),
                           "STARTING NEXORA OS");
    }
    nx_gfx_text(&fb, 42, fb.height - 42, 1, NX_RGB(0x6F, 0x9A, 0xB0),
                "SECURE BOOT  |  INTEGRITY LOCKDOWN  |  DEFAULT-DENY NETWORK");
    nx_gfx_text(&fb, fb.width - 118, 34, 1, NX_RGB(0x8F, 0xC9, 0xD8),
                "PHASE 5");
    nx_gfx_heartbeat(&fb);

    slog("NEXORA-SPLASH: rendered width=");
    slog_num("", fb.width, " height=");
    slog_num("", fb.height, " bpp=");
    slog_num("", fb.bpp, " logical=1280x720 render_ms=");
    slog_num("", now_ms() - t0, " hold_ms=");
    slog_num("", SPLASH_HOLD_MS, "\n");

    nx_sleep_ms(SPLASH_HOLD_MS);
    nx_gfx_close(&fb);
    (void)nx_syscall1(NX_SYS_exit, 0);
    for (;;)
        ;
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "and $-16, %%rsp\n"
        "call splash_main\n"
        "1: jmp 1b\n"
        :
        :
        : "memory");
}
