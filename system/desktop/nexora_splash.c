/*
 * NEXORA OS - minimal graphical boot splash service
 *
 * Freestanding oneshot service launched by PID 1 after boot-report. Renders
 * a calm, minimal NEXORA emblem and smooth animated circular loading spinner
 * directly into /dev/fb0 before transitioning straight into Sign In.
 * Logs only to the serial console so the framebuffer is never overwritten.
 */

#include "nexora_gfx.h"

#define SPLASH_HOLD_MS 600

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

static void draw_spinner(struct nx_fb *fb, int cx, int cy, int phase_step)
{
    /* 12 precomputed radial unit offsets (radius = 18 px) for crisp spinner dots */
    static const int dx12[12] = {   0,   9,  16,  18,  16,   9,   0,  -9, -16, -18, -16,  -9 };
    static const int dy12[12] = { -18, -16,  -9,   0,   9,  16,  18,  16,   9,   0,  -9, -16 };
    int i;

    /* Clear spinner region with matching obsidian background */
    nx_gfx_rect(fb, cx - 26, cy - 26, 52, 52, NX_RGB(0x0B, 0x11, 0x1D));
    for (i = 0; i < 12; i++) {
        int rel = (i - phase_step + 12) % 12;
        /* Leading dots bright white/ice, trailing dots fade smoothly into slate */
        unsigned int col;
        if (rel == 0)      col = NX_RGB(0xF8, 0xFA, 0xFC);
        else if (rel == 1) col = NX_RGB(0xCB, 0xD5, 0xE1);
        else if (rel == 2) col = NX_RGB(0x94, 0xA3, 0xB8);
        else if (rel == 3) col = NX_RGB(0x64, 0x74, 0x8B);
        else if (rel == 4) col = NX_RGB(0x47, 0x55, 0x69);
        else               col = NX_RGB(0x26, 0x32, 0x44);
        nx_gfx_aa_circle(fb, cx + dx12[i], cy + dy12[i], rel <= 1 ? 3 : 2, col);
    }
}

__attribute__((noreturn)) void splash_main(void)
{
    struct nx_fb fb;
    long t0 = now_ms();
    int cx, cy, step;

    serial_fd = nx_open("/dev/ttyS0", NX_O_WRONLY | NX_O_NOCTTY | NX_O_CLOEXEC);
    if (serial_fd < 0)
        serial_fd = 1;

    if (nx_gfx_open(&fb, "/dev/fb0") != 0) {
        slog("NEXORA-SPLASH: error: cannot open /dev/fb0\n");
        (void)nx_syscall1(NX_SYS_exit, 1);
        for (;;)
            ;
    }
    (void)nx_gfx_enable_backbuffer(&fb);
    cx = fb.width / 2;
    cy = fb.height / 2;

    /* Calm obsidian-to-midnight vertical gradient (zero clutter). */
    nx_gfx_gradient(&fb, 0, 0, fb.width, fb.height,
                    NX_RGB(0x08, 0x0C, 0x14), NX_RGB(0x0E, 0x16, 0x24));

    /* Clean centered minimal geometric emblem + wordmark. */
    nx_gfx_aa_circle(&fb, cx, cy - 58, 34, NX_RGB(0xF8, 0xFA, 0xFC));
    nx_gfx_aa_circle(&fb, cx, cy - 58, 20, NX_RGB(0x0A, 0x10, 0x1C));
    nx_gfx_aa_circle(&fb, cx + 8, cy - 66, 7, NX_RGB(0x0A, 0x84, 0xFF));

    nx_gfx_text12_center(&fb, cx, cy - 2, 3, NX_RGB(0xF8, 0xFA, 0xFC), "NEXORA");

    /* Initial animated circular loading spinner frame. */
    draw_spinner(&fb, cx, cy + 74, 0);
    nx_gfx_heartbeat(&fb);

    slog("NEXORA-SPLASH: rendered width=");
    slog_num("", fb.width, " height=");
    slog_num("", fb.height, " bpp=");
    slog_num("", fb.bpp, " logical=1280x720 render_ms=");
    slog_num("", now_ms() - t0, " hold_ms=");
    slog_num("", SPLASH_HOLD_MS, "\n");

    /* Smooth 10-frame circular spin over 600ms (60ms per frame) */
    for (step = 1; step <= 10; step++) {
        nx_sleep_ms(SPLASH_HOLD_MS / 10);
        draw_spinner(&fb, cx, cy + 74, step % 12);
        nx_gfx_present_rect(&fb, cx - 28, cy + 46, 56, 56);
    }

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
