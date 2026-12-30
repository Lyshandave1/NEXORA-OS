/*
 * MAWAX / Mawax OS - Phase 11 Audio, Backlight & Removable Storage Service
 *
 * Freestanding ALSA PCM playback + volume/mute state manager (/usr/bin/mawax-audio):
 *   - Reports ALSA/VirtIO-Sound/HDA hardware cards, ACPI backlight, dm-crypt, ptmx
 *   - Persists live volume/mute state in /run/mawax/audio.state
 *   - Drives /dev/snd/pcmC0D0p directly via Linux ALSA PCM ioctls
 *     (SNDRV_PCM_IOCTL_HW_PARAMS, PREPARE, WRITEI_FRAMES, DRAIN) — zero libasound
 *   - Plays volume-scaled feedback chimes/tones (S16_LE, 48 kHz, stereo)
 *   - Safe USB/block storage unmount (`mawax-audio eject [mountpoint]`)
 */

#include "mawax_user.h"

#define AUDIO_STATE "/run/mawax/audio.state"
#define PCM_DEV     "/dev/snd/pcmC0D0p"

/* Exact Linux x86_64 ALSA PCM ABI constants */
#define NX_SNDRV_PCM_IOCTL_HW_PARAMS     0xc2604111UL
#define NX_SNDRV_PCM_IOCTL_PREPARE       0x4140UL
#define NX_SNDRV_PCM_IOCTL_WRITEI_FRAMES 0x40184150UL
#define NX_SNDRV_PCM_IOCTL_DRAIN         0x4144UL

#define NX_PCM_ACCESS_RW_INTERLEAVED 3U
#define NX_PCM_FORMAT_S16_LE         2U
#define NX_PCM_SUBFORMAT_STD         0U

struct nx_snd_mask {
    uint32_t bits[8];
};

struct nx_snd_interval {
    uint32_t min;
    uint32_t max;
    uint32_t flags; /* bit 0: openmin, bit 1: openmax, bit 2: integer, bit 3: empty */
};

struct nx_snd_pcm_hw_params {
    uint32_t flags;
    struct nx_snd_mask masks[3];        /* off 4, 96 bytes */
    struct nx_snd_mask mres[5];         /* off 100, 160 bytes */
    struct nx_snd_interval intervals[12]; /* off 260, 144 bytes */
    struct nx_snd_interval ires[9];     /* off 404, 108 bytes */
    uint32_t rmask;                     /* off 512 */
    uint32_t cmask;                     /* off 516 */
    uint32_t info;
    uint32_t msbits;
    uint32_t rate_num;
    uint32_t rate_den;
    uint64_t fifo_size;
    unsigned char reserved[64];
};

struct nx_snd_xferi {
    long result;
    void *buf;
    unsigned long frames;
};

/* 64-entry quarter-to-full sine LUT (-32767..32767) */
static const int16_t sin64[64] = {
        0,   3212,   6393,   9512,  12539,  15446,  18204,  20787,
    23170,  25329,  27245,  28898,  30273,  31356,  32137,  32609,
    32767,  32609,  32137,  31356,  30273,  28898,  27245,  25329,
    23170,  20787,  18204,  15446,  12539,   9512,   6393,   3212,
        0,  -3212,  -6393,  -9512, -12539, -15446, -18204, -20787,
   -23170, -25329, -27245, -28898, -30273, -31356, -32137, -32609,
   -32767, -32609, -32137, -31356, -30273, -28898, -27245, -25329,
   -23170, -20787, -18204, -15446, -12539,  -9512,  -6393,  -3212
};

static int parse_int(const char *s, int def)
{
    int v = 0, any = 0;
    if (!s) return def;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        s++;
        any = 1;
    }
    return any ? v : def;
}

static void load_audio_state(int *vol, int *muted)
{
    char buf[128];
    char *p;
    *vol = 70;
    *muted = 0;
    if (nx_read_file(AUDIO_STATE, buf, sizeof(buf)) == 0)
        return;
    p = buf;
    while (*p) {
        char *e = p;
        while (*e && *e != '\n') e++;
        if (*e == '\n') *e++ = '\0';
        if (nx_startswith(p, "volume=")) *vol = parse_int(p + 7, 70);
        else if (nx_startswith(p, "muted=")) *muted = parse_int(p + 6, 0) ? 1 : 0;
        p = e;
    }
    if (*vol < 0) *vol = 0;
    if (*vol > 100) *vol = 100;
}

static void save_audio_state(int vol, int muted)
{
    char buf[64];
    nx_ulong pos = 0;
    if (vol < 0) vol = 0;
    if (vol > 100) vol = 100;
    (void)nx_mkdir("/run", 0755);
    (void)nx_mkdir("/run/mawax", 0777);
    buf[0] = '\0';
    nx_append(buf, sizeof(buf), &pos, "volume=");
    nx_append_ulong(buf, sizeof(buf), &pos, (unsigned long)vol);
    nx_append(buf, sizeof(buf), &pos, "\nmuted=");
    nx_append(buf, sizeof(buf), &pos, muted ? "1\n" : "0\n");
    (void)nx_write_file_atomic(AUDIO_STATE, buf, pos, 0666);
}

static void hw_params_any(struct nx_snd_pcm_hw_params *p)
{
    int i;
    memset(p, 0, sizeof(*p));
    for (i = 0; i < 3; i++)
        memset(p->masks[i].bits, 0xFF, sizeof(p->masks[i].bits));
    for (i = 0; i < 12; i++) {
        p->intervals[i].min = 0;
        p->intervals[i].max = 0xFFFFFFFFU;
        p->intervals[i].flags = 0;
    }
    p->rmask = 0xFFFFFFFFU;
}

static void hw_set_mask(struct nx_snd_pcm_hw_params *p, int idx, uint32_t bit)
{
    memset(p->masks[idx].bits, 0, sizeof(p->masks[idx].bits));
    p->masks[idx].bits[bit / 32U] = (1U << (bit % 32U));
}

static void hw_set_interval(struct nx_snd_pcm_hw_params *p, int idx,
                            uint32_t min_v, uint32_t max_v)
{
    p->intervals[idx].min = min_v;
    p->intervals[idx].max = max_v;
    p->intervals[idx].flags = 4U; /* integer */
}

static int play_pcm_tone(int hz, int ms, int vol)
{
    static int16_t pcm_buf[512 * 2]; /* 512 stereo frames per chunk */
    struct nx_snd_pcm_hw_params hw;
    int fd;
    uint32_t rate = 48000U;
    unsigned long total_frames, written = 0, phase = 0;
    unsigned long phase_step;

    if (hz < 100) hz = 100;
    if (hz > 4000) hz = 4000;
    if (ms < 20) ms = 20;
    if (ms > 1000) ms = 1000;
    if (vol < 0) vol = 0;
    if (vol > 100) vol = 100;

    fd = nx_open(PCM_DEV, NX_O_RDWR | NX_O_CLOEXEC);
    if (fd < 0)
        return -1;

    hw_params_any(&hw);
    hw_set_mask(&hw, 0, NX_PCM_ACCESS_RW_INTERLEAVED);
    hw_set_mask(&hw, 1, NX_PCM_FORMAT_S16_LE);
    hw_set_mask(&hw, 2, NX_PCM_SUBFORMAT_STD);
    hw_set_interval(&hw, 2, 2U, 2U);        /* CHANNELS (10-8=2) = stereo */
    hw_set_interval(&hw, 3, 44100U, 48000U); /* RATE (11-8=3) */
    hw_set_interval(&hw, 5, 256U, 4096U);   /* PERIOD_SIZE (13-8=5) */
    hw_set_interval(&hw, 9, 1024U, 16384U); /* BUFFER_SIZE (17-8=9) */

    if (nx_ioctl(fd, NX_SNDRV_PCM_IOCTL_HW_PARAMS, (unsigned long)&hw) < 0) {
        nx_close(fd);
        return -2;
    }
    if (hw.intervals[3].min >= 8000U && hw.intervals[3].min <= 96000U)
        rate = hw.intervals[3].min;

    if (nx_ioctl(fd, NX_SNDRV_PCM_IOCTL_PREPARE, 0) < 0) {
        nx_close(fd);
        return -3;
    }

    total_frames = ((unsigned long)rate * (unsigned long)ms) / 1000UL;
    /* Fixed-point phase step: 64 LUT entries * 65536 sub-steps per cycle */
    phase_step = ((unsigned long)hz * 64UL * 65536UL) / (unsigned long)rate;

    while (written < total_frames) {
        unsigned long chunk = total_frames - written;
        unsigned long i;
        struct nx_snd_xferi xf;
        if (chunk > 512UL) chunk = 512UL;

        for (i = 0; i < chunk; i++) {
            unsigned long idx = (phase >> 16) & 63UL;
            unsigned long pos_f = written + i;
            long env = 100L;
            long sample;
            if (pos_f < 256UL) env = (long)((pos_f * 100UL) / 256UL);
            else if (total_frames - pos_f < 512UL)
                env = (long)(((total_frames - pos_f) * 100UL) / 512UL);
            sample = ((long)sin64[idx] * (long)vol * env) / (100L * 100L * 2L);
            pcm_buf[i * 2] = (int16_t)sample;
            pcm_buf[i * 2 + 1] = (int16_t)sample;
            phase += phase_step;
        }

        xf.result = 0;
        xf.buf = pcm_buf;
        xf.frames = chunk;
        if (nx_ioctl(fd, NX_SNDRV_PCM_IOCTL_WRITEI_FRAMES, (unsigned long)&xf) < 0) {
            (void)nx_ioctl(fd, NX_SNDRV_PCM_IOCTL_PREPARE, 0);
            break;
        }
        written += (xf.result > 0) ? (unsigned long)xf.result : chunk;
    }

    (void)nx_ioctl(fd, NX_SNDRV_PCM_IOCTL_DRAIN, 0);
    nx_close(fd);
    return (int)written;
}

static void audio_status(void)
{
    char cards[512];
    int has_snd = nx_path_exists("/dev/snd/controlC0") || nx_path_exists(PCM_DEV);
    int has_bl = nx_is_dir("/sys/class/backlight");
    int vol = 70, muted = 0;
    char vbuf[16];
    nx_ulong vp = 0;

    load_audio_state(&vol, &muted);
    vbuf[0] = '\0';
    nx_append_ulong(vbuf, sizeof(vbuf), &vp, (unsigned long)vol);

    nx_puts_fd(1, "MAWAX-AUDIO: sound=");
    nx_puts_fd(1, has_snd ? "available" : "unavailable");
    nx_puts_fd(1, " volume=");
    nx_puts_fd(1, vbuf);
    nx_puts_fd(1, " muted=");
    nx_puts_fd(1, muted ? "1" : "0");
    nx_puts_fd(1, " backlight=");
    nx_puts_fd(1, has_bl ? "present" : "unavailable");
    nx_puts_fd(1, " dm_crypt=");
    nx_puts_fd(1, nx_path_exists("/dev/mapper/control") ? "ready" : "unavailable");
    nx_puts_fd(1, " ptmx=");
    nx_puts_fd(1, (nx_path_exists("/dev/ptmx") || nx_path_exists("/dev/pts/ptmx")) ? "ready" : "unavailable");
    nx_puts_fd(1, "\n");

    if (nx_read_file("/proc/asound/cards", cards, sizeof(cards)) > 0) {
        nx_puts_fd(1, "MAWAX-AUDIO: cards:\n");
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
            nx_puts_fd(1, "MAWAX-STORAGE: safely ejected ");
            nx_puts_fd(1, mp);
            nx_puts_fd(1, "\n");
        } else {
            nx_puts_fd(1, "MAWAX-STORAGE: nothing mounted at ");
            nx_puts_fd(1, mp);
            nx_puts_fd(1, "\n");
        }
        (void)nx_syscall1(NX_SYS_exit, 0);
        for (;;) ;
    }

    if (argc >= 3 && argv[1] && nx_strcmp(argv[1], "volume") == 0) {
        int vol = parse_int(argv[2], 70);
        int cur_v, muted;
        load_audio_state(&cur_v, &muted);
        save_audio_state(vol, muted);
        nx_puts_fd(1, "MAWAX-AUDIO: volume=");
        nx_puts_fd(1, argv[2]);
        nx_puts_fd(1, "\n");
        (void)nx_syscall1(NX_SYS_exit, 0);
        for (;;) ;
    }

    if (argc >= 3 && argv[1] && nx_strcmp(argv[1], "mute") == 0) {
        int vol, cur_m;
        int muted = parse_int(argv[2], 0) ? 1 : 0;
        load_audio_state(&vol, &cur_m);
        save_audio_state(vol, muted);
        nx_puts_fd(1, "MAWAX-AUDIO: muted=");
        nx_puts_fd(1, muted ? "1\n" : "0\n");
        (void)nx_syscall1(NX_SYS_exit, 0);
        for (;;) ;
    }

    if (argc >= 2 && argv[1] &&
        (nx_strcmp(argv[1], "chime") == 0 || nx_strcmp(argv[1], "tone") == 0)) {
        int vol, muted, hz = 660, ms = 90, frames;
        load_audio_state(&vol, &muted);
        if (nx_strcmp(argv[1], "chime") == 0) {
            if (argc >= 3) vol = parse_int(argv[2], vol);
        } else {
            if (argc >= 3) hz = parse_int(argv[2], 660);
            if (argc >= 4) ms = parse_int(argv[3], 120);
            if (argc >= 5) vol = parse_int(argv[4], vol);
        }
        if (muted || vol <= 0) {
            nx_puts_fd(1, "MAWAX-AUDIO: muted (skipped playback)\n");
            (void)nx_syscall1(NX_SYS_exit, 0);
            for (;;) ;
        }
        frames = play_pcm_tone(hz, ms, vol);
        if (frames > 0) {
            char line[96];
            nx_ulong pos = 0;
            line[0] = '\0';
            nx_append(line, sizeof(line), &pos, "MAWAX-AUDIO: played frames=");
            nx_append_ulong(line, sizeof(line), &pos, (unsigned long)frames);
            nx_append(line, sizeof(line), &pos, " hz=");
            nx_append_ulong(line, sizeof(line), &pos, (unsigned long)hz);
            nx_append(line, sizeof(line), &pos, " vol=");
            nx_append_ulong(line, sizeof(line), &pos, (unsigned long)vol);
            nx_append(line, sizeof(line), &pos, "\n");
            nx_puts_fd(1, line);
            (void)nx_syscall1(NX_SYS_exit, 0);
        } else {
            nx_puts_fd(2, "MAWAX-AUDIO: error: pcm playback failed\n");
            (void)nx_syscall1(NX_SYS_exit, 1);
        }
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
