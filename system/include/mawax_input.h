/*
 * MAWAX OS - freestanding Linux evdev input reader (Phase 8B / 14)
 *
 * Reads non-blocking mouse (EV_REL, EV_ABS for usb-tablet) and keyboard
 * (EV_KEY) events from /dev/input/event0..7 without libc. Works in parallel
 * with serial console automation via poll().
 *
 * Phase 14: real keyboard text decoding (US layout, shift aware), keyboard
 * device detection via EVIOCGBIT, pointer-speed scaling with sub-pixel
 * accumulation, and key-repeat rate limiting driven by user settings.
 */

#ifndef MAWAX_INPUT_H
#define MAWAX_INPUT_H

#include "mawax_user.h"

#define NX_MAX_EVDEV 8

#define NX_EV_SYN 0x00
#define NX_EV_KEY 0x01
#define NX_EV_REL 0x02
#define NX_EV_ABS 0x03

#define NX_REL_X     0x00
#define NX_REL_Y     0x01
#define NX_REL_WHEEL 0x08

#define NX_ABS_X     0x00
#define NX_ABS_Y     0x01

#define NX_BTN_LEFT   0x110
#define NX_BTN_RIGHT  0x111
#define NX_BTN_MIDDLE 0x112

#define NX_KEY_ESC      1
#define NX_KEY_1        2
#define NX_KEY_2        3
#define NX_KEY_3        4
#define NX_KEY_4        5
#define NX_KEY_5        6
#define NX_KEY_6        7
#define NX_KEY_7        8
#define NX_KEY_8        9
#define NX_KEY_9        10
#define NX_KEY_0        11
#define NX_KEY_BACKSPACE 14
#define NX_KEY_TAB      15
#define NX_KEY_Q        16
#define NX_KEY_W        17
#define NX_KEY_E        18
#define NX_KEY_R        19
#define NX_KEY_T        20
#define NX_KEY_ENTER    28
#define NX_KEY_LEFTCTRL 29
#define NX_KEY_A        30
#define NX_KEY_S        31
#define NX_KEY_D        32
#define NX_KEY_J        36
#define NX_KEY_K        37
#define NX_KEY_L        38
#define NX_KEY_N        49
#define NX_KEY_LEFTSHIFT 42
#define NX_KEY_C        46
#define NX_KEY_V        47
#define NX_KEY_M        50
#define NX_KEY_COMMA    51
#define NX_KEY_RIGHTSHIFT 54
#define NX_KEY_SPACE    57
#define NX_KEY_RIGHTCTRL 97
#define NX_KEY_UP       103
#define NX_KEY_LEFT     105
#define NX_KEY_RIGHT    106
#define NX_KEY_DOWN     108
#define NX_KEY_LEFTMETA 125
#define NX_KEY_RIGHTMETA 126
#define NX_BTN_TOUCH     0x14A

#define NX_EVIOCGBIT(ev, len) \
    ((unsigned long)(2U << 30) | ((unsigned long)(len) << 16) | \
     ((unsigned long)0x45U << 8) | (unsigned long)(0x20 + (ev)))

struct nx_input_event {
    long tv_sec;
    long tv_usec;
    unsigned short type;
    unsigned short code;
    int value;
};

struct nx_input_state {
    int fds[NX_MAX_EVDEV];
    int count;
    int x;
    int y;
    int prev_x;
    int prev_y;
    int btn_left;
    int btn_right;
    int press_x;
    int press_y;
    int rpress_x;
    int rpress_y;
    int mod_ctrl;
    int mod_meta;
    int mod_shift;
    int wheel_delta;
    int dirty;
    int clicked_left;
    int clicked_right;
    int released_left;
    unsigned short last_key;
    int last_mod_ctrl;
    int last_mod_meta;
    int last_mod_shift;
    int has_keyboard;
    int has_mouse;
    int has_touch;
    char chars[48];
    int char_count;
    int acc_x;
    int acc_y;
    int acc_den_x;
    int acc_den_y;
    long last_repeat_ms;
    /* Phase 14: optional real-display -> 1280x720 logical canvas mapping */
    int map_valid;
    int canvas_w;
    int canvas_h;
    int map_real_w;
    int map_real_h;
    int map_off_x;
    int map_off_y;
    int map_dst_w;
    int map_dst_h;
};

static inline int nx_input_now_ms(void)
{
    struct nx_timespec ts;
    if (nx_syscall2(NX_SYS_clock_gettime, 1, (long)&ts) != 0)
        return 0;
    return (int)(ts.tv_sec * 1000L + ts.tv_nsec / 1000000L);
}

static inline int nx_evdev_is_keyboard(int fd)
{
    unsigned char evbits[8];
    unsigned char keybits[8];

    memset(evbits, 0, sizeof(evbits));
    memset(keybits, 0, sizeof(keybits));
    if (nx_ioctl(fd, NX_EVIOCGBIT(0, 8), (unsigned long)evbits) < 0)
        return 0;
    if ((evbits[0] & (1U << 1)) == 0) /* EV_KEY */
        return 0;
    if (nx_ioctl(fd, NX_EVIOCGBIT(1, 8), (unsigned long)keybits) < 0)
        return 0;
    /* KEY_A (30) present -> keyboard-like device */
    return (keybits[30 / 8] & (1U << (30 % 8))) ? 1 : 0;
}

static inline int nx_evdev_has_mouse(int fd)
{
    unsigned char evbits[8];
    unsigned char keybits[64];

    memset(evbits, 0, sizeof(evbits));
    memset(keybits, 0, sizeof(keybits));
    if (nx_ioctl(fd, NX_EVIOCGBIT(0, 8), (unsigned long)evbits) < 0)
        return 0;
    if (evbits[0] & (1U << 2)) /* EV_REL mouse / touchpad */
        return 1;
    if ((evbits[0] & (1U << 3)) &&
        nx_ioctl(fd, NX_EVIOCGBIT(1, 64), (unsigned long)keybits) >= 0 &&
        (keybits[NX_BTN_LEFT / 8] & (1U << (NX_BTN_LEFT % 8))))
        return 1; /* EV_ABS tablet / touchscreen */
    return 0;
}

static inline int nx_evdev_has_touch(int fd)
{
    unsigned char evbits[8];
    unsigned char keybits[64];

    memset(evbits, 0, sizeof(evbits));
    memset(keybits, 0, sizeof(keybits));
    if (nx_ioctl(fd, NX_EVIOCGBIT(0, 8), (unsigned long)evbits) < 0)
        return 0;
    if ((evbits[0] & (1U << 3)) == 0) /* EV_ABS */
        return 0;
    if (nx_ioctl(fd, NX_EVIOCGBIT(1, 64), (unsigned long)keybits) < 0)
        return 0;
    if (keybits[NX_BTN_TOUCH / 8] & (1U << (NX_BTN_TOUCH % 8))) {
        /* A touchscreen/touchpad has no BTN_LEFT-only mouse signature:
         * usb-tablet exposes BTN_LEFT but not BTN_TOUCH. */
        return 1;
    }
    return 0;
}

/* Map real framebuffer coordinates onto the logical 1280x720 canvas. */
static inline void nx_input_set_screen_map(struct nx_input_state *in,
                                           int canvas_w, int canvas_h,
                                           int real_w, int real_h,
                                           int off_x, int off_y,
                                           int dst_w, int dst_h)
{
    in->map_valid = 1;
    in->canvas_w = canvas_w;
    in->canvas_h = canvas_h;
    in->map_real_w = real_w;
    in->map_real_h = real_h;
    in->map_off_x = off_x;
    in->map_off_y = off_y;
    in->map_dst_w = dst_w > 0 ? dst_w : 1;
    in->map_dst_h = dst_h > 0 ? dst_h : 1;
    in->acc_x = 0;
    in->acc_y = 0;
    in->acc_den_x = 0;
    in->acc_den_y = 0;
}

/* US layout printable character for a Linux evdev keycode, or 0. */
static inline char nx_key_to_char(unsigned short code, int shift)
{
    static const char *digits = "1234567890";
    static const char *digits_s = "!@#$%^&*()";
    static const char *row_q = "qwertyuiop";
    static const char *row_a = "asdfghjkl";
    static const char *row_z = "zxcvbnm";

    if (code >= NX_KEY_Q && code <= NX_KEY_Q + 9)
        return row_q[code - NX_KEY_Q] - (shift ? 32 : 0);
    if (code >= NX_KEY_A && code <= NX_KEY_A + 8)
        return row_a[code - NX_KEY_A] - (shift ? 32 : 0);
    if (code >= 44 && code <= NX_KEY_M)
        return row_z[code - 44] - (shift ? 32 : 0);
    if (code >= NX_KEY_1 && code <= 10)
        return shift ? digits_s[code - NX_KEY_1] : digits[code - NX_KEY_1];
    switch (code) {
    case 12: return shift ? '_' : '-';
    case 13: return shift ? '+' : '=';
    case 26: return shift ? '{' : '[';
    case 27: return shift ? '}' : ']';
    case 39: return shift ? ':' : ';';
    case 40: return shift ? '"' : '\'';
    case 41: return shift ? '~' : '`';
    case 43: return shift ? '|' : '\\';
    case NX_KEY_COMMA: return shift ? '<' : ',';
    case 52: return shift ? '>' : '.';
    case 53: return shift ? '?' : '/';
    case NX_KEY_SPACE: return ' ';
    default: return 0;
    }
}

static inline void nx_input_init(struct nx_input_state *in, int init_x, int init_y)
{
    int i;
    char path[32];

    memset(in, 0, sizeof(*in));
    in->x = init_x;
    in->y = init_y;
    in->prev_x = init_x;
    in->prev_y = init_y;

    for (i = 0; i < NX_MAX_EVDEV; i++) {
        nx_ulong pos = 0;
        int fd;
        nx_append(path, sizeof(path), &pos, "/dev/input/event");
        nx_append_ulong(path, sizeof(path), &pos, (unsigned long)i);
        fd = nx_open(path, NX_O_RDONLY | NX_O_NONBLOCK | NX_O_CLOEXEC);
        if (fd >= 0) {
            if (nx_evdev_is_keyboard(fd))
                in->has_keyboard = 1;
            if (nx_evdev_has_mouse(fd))
                in->has_mouse = 1;
            if (nx_evdev_has_touch(fd))
                in->has_touch = 1;
            in->fds[in->count++] = fd;
        }
    }
}

static inline void nx_input_close(struct nx_input_state *in)
{
    int i;
    for (i = 0; i < in->count; i++) {
        if (in->fds[i] >= 0)
            nx_close(in->fds[i]);
        in->fds[i] = -1;
    }
    in->count = 0;
}

/*
 * pointer_speed: 10..100 (60 == 1:1). Relative motion is accumulated so low
 * speeds still produce smooth integer pixel steps.
 * key_repeat: 10..100 (higher == faster autorepeat; kernel repeat events are
 * rate-limited to this setting).
 */
static inline void nx_input_drain_ex(struct nx_input_state *in, int max_w, int max_h,
                                     int pointer_speed, int key_repeat)
{
    int i;
    struct nx_input_event ev;
    int now;
    int repeat_interval;
    int eff_w = in->map_valid ? in->canvas_w : max_w;
    int eff_h = in->map_valid ? in->canvas_h : max_h;

    in->clicked_left = 0;
    in->clicked_right = 0;
    in->released_left = 0;
    in->wheel_delta = 0;
    in->last_key = 0;
    in->last_mod_ctrl = 0;
    in->last_mod_meta = 0;
    in->last_mod_shift = 0;
    in->char_count = 0;
    in->dirty = 0;
    in->prev_x = in->x;
    in->prev_y = in->y;

    if (pointer_speed < 10) pointer_speed = 10;
    if (pointer_speed > 100) pointer_speed = 100;
    if (key_repeat < 10) key_repeat = 10;
    if (key_repeat > 100) key_repeat = 100;
    repeat_interval = 130 - key_repeat;
    if (repeat_interval < 15) repeat_interval = 15;
    now = nx_input_now_ms();

    for (i = 0; i < in->count; i++) {
        for (;;) {
            long n = nx_read(in->fds[i], &ev, sizeof(ev));
            if (n != (long)sizeof(ev))
                break;
            if (ev.type == NX_EV_REL) {
                if (ev.code == NX_REL_X || ev.code == NX_REL_Y) {
                    int *acc = (ev.code == NX_REL_X) ? &in->acc_x : &in->acc_y;
                    int *den_slot = (ev.code == NX_REL_X) ? &in->acc_den_x : &in->acc_den_y;
                    int den = in->map_valid ? (60 * in->map_dst_w) : 60;
                    int span = in->map_valid ? (ev.code == NX_REL_X ? in->canvas_w : in->canvas_h) : 1;
                    int step;
                    if (*den_slot != den) {
                        *den_slot = den;
                        *acc = 0;
                    }
                    *acc += (int)((long)ev.value * pointer_speed * span);
                    step = *acc / den;
                    *acc -= step * den;
                    if (ev.code == NX_REL_X) in->x += step;
                    else in->y += step;
                    in->dirty = 1;
                } else if (ev.code == NX_REL_WHEEL) {
                    in->wheel_delta += ev.value;
                    in->dirty = 1;
                }
            } else if (ev.type == NX_EV_ABS) {
                /* QEMU usb-tablet reports 0..32767 in real display space. */
                if (in->map_valid) {
                    int rw = in->map_real_w > 1 ? in->map_real_w - 1 : 1;
                    int rh = in->map_real_h > 1 ? in->map_real_h - 1 : 1;
                    if (ev.code == NX_ABS_X) {
                        int rx = (int)((long)ev.value * rw / 32767);
                        int v = (rx - in->map_off_x) * in->canvas_w / in->map_dst_w;
                        if (v < 0) v = 0;
                        if (v >= in->canvas_w) v = in->canvas_w - 1;
                        in->x = v;
                        in->dirty = 1;
                    } else if (ev.code == NX_ABS_Y) {
                        int ry = (int)((long)ev.value * rh / 32767);
                        int v = (ry - in->map_off_y) * in->canvas_h / in->map_dst_h;
                        if (v < 0) v = 0;
                        if (v >= in->canvas_h) v = in->canvas_h - 1;
                        in->y = v;
                        in->dirty = 1;
                    }
                } else if (ev.code == NX_ABS_X) {
                    in->x = (int)((long)ev.value * (max_w - 1) / 32767);
                    in->dirty = 1;
                } else if (ev.code == NX_ABS_Y) {
                    in->y = (int)((long)ev.value * (max_h - 1) / 32767);
                    in->dirty = 1;
                }
            } else if (ev.type == NX_EV_KEY) {
                if (ev.code == NX_BTN_LEFT) {
                    if (ev.value == 1 && !in->btn_left) {
                        in->clicked_left = 1;
                        /* Remember where the press happened: drag/move events
                         * later in the same drain must not shift the hit point
                         * or the grab offset. */
                        in->press_x = in->x;
                        in->press_y = in->y;
                    }
                    if (ev.value == 0 && in->btn_left) in->released_left = 1;
                    in->btn_left = ev.value ? 1 : 0;
                    in->dirty = 1;
                } else if (ev.code == NX_BTN_RIGHT) {
                    if (ev.value == 1 && !in->btn_right) {
                        in->clicked_right = 1;
                        in->rpress_x = in->x;
                        in->rpress_y = in->y;
                    }
                    in->btn_right = ev.value ? 1 : 0;
                    in->dirty = 1;
                } else if (ev.code == NX_KEY_LEFTCTRL || ev.code == NX_KEY_RIGHTCTRL) {
                    in->mod_ctrl = ev.value ? 1 : 0;
                } else if (ev.code == NX_KEY_LEFTMETA || ev.code == NX_KEY_RIGHTMETA) {
                    in->mod_meta = ev.value ? 1 : 0;
                } else if (ev.code == NX_KEY_LEFTSHIFT || ev.code == NX_KEY_RIGHTSHIFT) {
                    in->mod_shift = ev.value ? 1 : 0;
                } else if (ev.value == 1 || ev.value == 2) {
                    char ch;
                    if (ev.value == 2) {
                        if (now - in->last_repeat_ms < repeat_interval)
                            continue;
                    }
                    in->last_repeat_ms = now;
                    in->last_key = ev.code;
                    /* Latch modifiers at press time so a fast chord whose
                     * release arrives in the same drain still triggers the
                     * shortcut instead of falling through as plain text. */
                    in->last_mod_ctrl = in->mod_ctrl;
                    in->last_mod_meta = in->mod_meta;
                    in->last_mod_shift = in->mod_shift;
                    in->dirty = 1;
                    if (!in->mod_ctrl && !in->mod_meta) {
                        ch = nx_key_to_char(ev.code, in->mod_shift);
                        if (ch != 0 && in->char_count < (int)sizeof(in->chars))
                            in->chars[in->char_count++] = ch;
                    }
                }
            }
        }
    }

    if (in->x < 0) in->x = 0;
    if (in->y < 0) in->y = 0;
    if (in->x >= eff_w) in->x = eff_w - 1;
    if (in->y >= eff_h) in->y = eff_h - 1;
}

static inline void nx_input_drain(struct nx_input_state *in, int max_w, int max_h)
{
    nx_input_drain_ex(in, max_w, max_h, 60, 65);
}

#endif /* MAWAX_INPUT_H */
