/*
 * NEXORA OS - Phase 11 Audio, Backlight & Removable Storage Service
 *
 * Freestanding CLI/service (/usr/bin/nexora-audio) reporting ALSA/VirtIO-Sound
 * hardware cards (/proc/asound/cards, /dev/snd), ACPI backlight devices
 * (/sys/class/backlight), and removable USB/block storage with safe sync/unmount.
 */

#include "nexora_user.h"

static void audio_status(void)
{
    char cards[512];
    int has_snd = nx_path_exists("/dev/snd/controlC0") || nx_path_exists("/dev/snd/pcmC0D0p");
    int has_bl = nx_is_dir("/sys/class/backlight");

    nx_puts_fd(1, "NEXORA-AUDIO: sound=");
    nx_puts_fd(1, has_snd ? "available" : "unavailable");
    nx_puts_fd(1, " backlight=");
    nx_puts_fd(1, has_bl ? "present" : "unavailable");
    nx_puts_fd(1, " dm_crypt=");
    nx_puts_fd(1, nx_path_exists("/dev/mapper/control") ? "ready" : "unavailable");
    nx_puts_fd(1, " ptmx=");
    nx_puts_fd(1, (nx_path_exists("/dev/ptmx") || nx_path_exists("/dev/pts/ptmx")) ? "ready" : "unavailable");
    nx_puts_fd(1, "\n");

    if (nx_read_file("/proc/asound/cards", cards, sizeof(cards)) > 0) {
        nx_puts_fd(1, "NEXORA-AUDIO: cards:\n");
        nx_puts_fd(1, cards);
        if (cards[nx_strlen(cards) - 1] != '\n')
            nx_puts_fd(1, "\n");
    }
}

__attribute__((noreturn)) void audio_main(long argc, char **argv)
{
    if (argc >= 2 && argv[1] && nx_strcmp(argv[1], "eject") == 0) {
        const char *mp = (argc >= 3 && argv[2]) ? argv[2] : "/media/usb";
        (void)nx_syscall1(NX_SYS_sync, 0);
        if (nx_umount2(mp, 0) == 0) {
            nx_puts_fd(1, "NEXORA-STORAGE: safely ejected ");
            nx_puts_fd(1, mp);
            nx_puts_fd(1, "\n");
        } else {
            nx_puts_fd(1, "NEXORA-STORAGE: nothing mounted at ");
            nx_puts_fd(1, mp);
            nx_puts_fd(1, "\n");
        }
        (void)nx_syscall1(NX_SYS_exit, 0);
        for (;;) ;
    }

    audio_status();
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
        "call audio_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
