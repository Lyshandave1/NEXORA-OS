/*
 * NEXORA OS - freestanding Linux evdev input reader (Phase 8B)
 *
 * Reads non-blocking mouse (EV_REL, EV_ABS for usb-tablet) and keyboard
 * (EV_KEY) events from /dev/input/event0..7 without libc. Works in parallel
 * with serial console automation via poll().
 */

#ifndef NEXORA_INPUT_H
#define NEXORA_INPUT_H

#include "nexora_user.h"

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
#define NX_KEY_BACKSPACE 14
#define NX_KEY_TAB      15
#define NX_KEY_Q        16
#define NX_KEY_W        17
#define NX_KEY_E        18
#define NX_KEY_R        19
#define NX_KEY_T        20
#define NX_KEY_ENTER    28
#define NX_KEY_LEFTCTRL 29
#define NX_KEY_L        38
#define NX_KEY_LEFTSHIFT 42
#define NX_KEY_C        46
#define NX_KEY_V        47
#define NX_KEY_M        50
#define NX_KEY_COMMA    51
#define NX_KEY_SPACE    57
#define NX_KEY_UP       103
#define NX_KEY_LEFT     105
#define NX_KEY_RIGHT    106
#define NX_KEY_DOWN     108
#define NX_KEY_LEFTMETA 125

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
    int mod_ctrl;
    int mod_meta;
    int mod_shift;
    int wheel_delta;
    int dirty;
    int clicked_left;
    int clicked_right;
    int released_left;
    unsigned short last_key;
};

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

static inline void nx_input_drain(struct nx_input_state *in, int max_w, int max_h)
{
    int i;
    struct nx_input_event ev;

    in->clicked_left = 0;
    in->clicked_right = 0;
    in->released_left = 0;
    in->wheel_delta = 0;
    in->last_key = 0;
    in->dirty = 0;
    in->prev_x = in->x;
    in->prev_y = in->y;

    for (i = 0; i < in->count; i++) {
        for (;;) {
            long n = nx_read(in->fds[i], &ev, sizeof(ev));
            if (n != (long)sizeof(ev))
                break;
            if (ev.type == NX_EV_REL) {
                if (ev.code == NX_REL_X) {
                    in->x += ev.value;
                    in->dirty = 1;
                } else if (ev.code == NX_REL_Y) {
                    in->y += ev.value;
                    in->dirty = 1;
                } else if (ev.code == NX_REL_WHEEL) {
                    in->wheel_delta += ev.value;
                    in->dirty = 1;
                }
            } else if (ev.type == NX_EV_ABS) {
                /* QEMU usb-tablet reports 0..32767 */
                if (ev.code == NX_ABS_X) {
                    in->x = (ev.value * (max_w - 1)) / 32767;
                    in->dirty = 1;
                } else if (ev.code == NX_ABS_Y) {
                    in->y = (ev.value * (max_h - 1)) / 32767;
                    in->dirty = 1;
                }
            } else if (ev.type == NX_EV_KEY) {
                if (ev.code == NX_BTN_LEFT) {
                    if (ev.value == 1 && !in->btn_left) in->clicked_left = 1;
                    if (ev.value == 0 && in->btn_left) in->released_left = 1;
                    in->btn_left = ev.value ? 1 : 0;
                    in->dirty = 1;
                } else if (ev.code == NX_BTN_RIGHT) {
                    if (ev.value == 1 && !in->btn_right) in->clicked_right = 1;
                    in->btn_right = ev.value ? 1 : 0;
                    in->dirty = 1;
                } else if (ev.code == NX_KEY_LEFTCTRL) {
                    in->mod_ctrl = ev.value ? 1 : 0;
                } else if (ev.code == NX_KEY_LEFTMETA) {
                    in->mod_meta = ev.value ? 1 : 0;
                } else if (ev.code == NX_KEY_LEFTSHIFT) {
                    in->mod_shift = ev.value ? 1 : 0;
                } else if (ev.value == 1) {
                    in->last_key = ev.code;
                    in->dirty = 1;
                }
            }
        }
    }

    if (in->x < 0) in->x = 0;
    if (in->y < 0) in->y = 0;
    if (in->x >= max_w) in->x = max_w - 1;
    if (in->y >= max_h) in->y = max_h - 1;
}

#endif /* NEXORA_INPUT_H */
