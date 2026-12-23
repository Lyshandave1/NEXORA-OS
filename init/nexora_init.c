/*
 * NEXORA OS - nexora-init
 *
 * Minimal first userspace process (PID 1) for the Phase 1 boot milestone.
 * This is NEXORA-owned code. It is freestanding: it uses only raw Linux
 * x86_64 system calls and links against no C library.
 *
 * Responsibilities in Phase 1:
 *   - mount devtmpfs, procfs and sysfs
 *   - print the NEXORA boot banner to the EFI framebuffer console and serial
 *   - remain alive and idle
 *
 * Future phases replace this bring-up init with the NEXORA service manager
 * and session pipeline.
 */

#include <stddef.h>
#include <stdint.h>

typedef unsigned long nexora_ulong;

#define SYS_read 0
#define SYS_write 1
#define SYS_open 2
#define SYS_close 3
#define SYS_nanosleep 35
#define SYS_mount 165
#define SYS_uname 63
#define SYS_exit 60

#define O_RDONLY 0
#define O_WRONLY 1
#define O_NOCTTY 0400
#define O_CLOEXEC 02000000

#define MS_NOSUID 2
#define MS_NODEV 4
#define MS_NOEXEC 8

#define EINTR 4

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

struct nexora_utsname {
    char sysname[65];
    char nodename[65];
    char release[65];
    char version[65];
    char machine[65];
    char domainname[65];
};

struct nexora_timespec {
    long tv_sec;
    long tv_nsec;
};

static long nexora_syscall6(long nr, long a1, long a2, long a3,
                            long a4, long a5, long a6)
{
    register long r10 __asm__("r10") = a4;
    register long r8 __asm__("r8") = a5;
    register long r9 __asm__("r9") = a6;
    long ret;

    __asm__ __volatile__("syscall"
                         : "=a"(ret)
                         : "a"(nr), "D"(a1), "S"(a2), "d"(a3),
                           "r"(r10), "r"(r8), "r"(r9)
                         : "rcx", "r11", "memory", "cc");
    return ret;
}

static long nexora_syscall1(long nr, long a1)
{
    return nexora_syscall6(nr, a1, 0, 0, 0, 0, 0);
}

static long nexora_syscall2(long nr, long a1, long a2)
{
    return nexora_syscall6(nr, a1, a2, 0, 0, 0, 0);
}

static long nexora_syscall3(long nr, long a1, long a2, long a3)
{
    return nexora_syscall6(nr, a1, a2, a3, 0, 0, 0);
}

static long nexora_syscall5(long nr, long a1, long a2, long a3,
                            long a4, long a5)
{
    return nexora_syscall6(nr, a1, a2, a3, a4, a5, 0);
}

static nexora_ulong nexora_strlen(const char *s)
{
    nexora_ulong len = 0;

    while (s[len] != '\0')
        len++;
    return len;
}

static nexora_ulong nexora_strnlen(const char *s, nexora_ulong max)
{
    nexora_ulong len = 0;

    while (len < max && s[len] != '\0')
        len++;
    return len;
}

static long nexora_write_all(int fd, const char *buf, nexora_ulong len)
{
    nexora_ulong written = 0;

    if (fd < 0)
        return -1;

    while (written < len) {
        long ret = nexora_syscall3(SYS_write, fd,
                                   (long)(buf + written),
                                   (long)(len - written));
        if (ret == -EINTR)
            continue;
        if (ret <= 0)
            return -1;
        written += (nexora_ulong)ret;
    }
    return 0;
}

static void nexora_puts(int fd, const char *s)
{
    if (fd >= 0)
        (void)nexora_write_all(fd, s, nexora_strlen(s));
}

static void nexora_put_field(int fd, const char *label,
                             const char *value, nexora_ulong max)
{
    nexora_puts(fd, label);
    if (fd >= 0)
        (void)nexora_write_all(fd, value, nexora_strnlen(value, max));
}

static int nexora_open(const char *path, int flags)
{
    long ret = nexora_syscall3(SYS_open, (long)path, flags, 0);

    if (ret < 0)
        return -1;
    return (int)ret;
}

static void nexora_close(int fd)
{
    if (fd >= 0)
        (void)nexora_syscall1(SYS_close, fd);
}

static nexora_ulong nexora_read_file(const char *path, char *buf,
                                         nexora_ulong cap)
{
    int fd;
    nexora_ulong total = 0;

    if (cap == 0)
        return 0;

    buf[0] = '\0';
    fd = nexora_open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;

    while (total < cap - 1) {
        long ret = nexora_syscall3(SYS_read, fd, (long)(buf + total),
                                   (long)(cap - 1 - total));
        if (ret == -EINTR)
            continue;
        if (ret <= 0)
            break;
        total += (nexora_ulong)ret;
    }

    nexora_close(fd);
    buf[total] = '\0';
    return total;
}

static void nexora_mount(const char *source, const char *target,
                         const char *fstype, unsigned long flags)
{
    (void)nexora_syscall5(SYS_mount, (long)source, (long)target,
                          (long)fstype, (long)flags, 0);
}

/*
 * Clone one of the rootfs files into the console output. The first newline
 * is supplied by nexora-release; this only adds a separating blank line.
 */
static const char nexora_fallback_release[] =
    "NEXORA OS\n"
    "Independent Linux-based Operating System\n";

static void nexora_banner(int fd, int clear_screen,
                          const char *release, nexora_ulong release_len,
                          const struct nexora_utsname *uts)
{
    if (fd < 0)
        return;

    /* ANSI clear works on the framebuffer virtual terminal. */
    if (clear_screen)
        (void)nexora_write_all(fd, "\033[2J\033[H", 7);

    if (release_len > 0)
        (void)nexora_write_all(fd, release, release_len);
    else
        (void)nexora_write_all(fd, nexora_fallback_release,
                               nexora_strlen(nexora_fallback_release));

    nexora_puts(fd, "\nStarting NEXORA userspace...\n");

    if (uts != NULL) {
        nexora_put_field(fd, "Kernel: ", uts->sysname,
                         ARRAY_LEN(uts->sysname));
        (void)nexora_write_all(fd, " ", 1);
        (void)nexora_write_all(fd, uts->release,
                               nexora_strnlen(uts->release,
                                              ARRAY_LEN(uts->release)));
        (void)nexora_write_all(fd, " ", 1);
        (void)nexora_write_all(fd, uts->machine,
                               nexora_strnlen(uts->machine,
                                              ARRAY_LEN(uts->machine)));
        (void)nexora_write_all(fd, "\n", 1);
    }

    nexora_puts(fd, "Init: nexora-init (PID 1)\n");
    nexora_puts(fd, "\nNEXORA SYSTEM READY\n");
}

__attribute__((noreturn)) static void nexora_idle_forever(void)
{
    const struct nexora_timespec one_hour = { 3600, 0 };

    for (;;)
        (void)nexora_syscall2(SYS_nanosleep, (long)&one_hour, 0);
}

__attribute__((noreturn, used)) void _start(void)
{
    struct nexora_utsname uts;
    char release[1024];
    nexora_ulong release_len = 0;
    int have_uts = 0;
    int serial_fd;
    int display_fd;
    int console_fd = -1;

    /*
     * Bring up the minimum pseudo-filesystems. These may already be mounted
     * by the kernel (DEVTMPFS_MOUNT); a second mount simply returns EBUSY.
     */
    nexora_mount("devtmpfs", "/dev", "devtmpfs", 0);
    nexora_mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC);
    nexora_mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC);

    serial_fd = nexora_open("/dev/ttyS0",
                            O_WRONLY | O_NOCTTY | O_CLOEXEC);
    display_fd = nexora_open("/dev/tty0",
                             O_WRONLY | O_NOCTTY | O_CLOEXEC);

    release_len = nexora_read_file("/etc/nexora-release", release,
                                   ARRAY_LEN(release));

    if (nexora_syscall1(SYS_uname, (long)&uts) == 0)
        have_uts = 1;

    /*
     * If neither named console opened, fall back to /dev/console so the
     * failure is visible on whatever console the kernel exposes.
     */
    if (serial_fd < 0 && display_fd < 0)
        console_fd = nexora_open("/dev/console",
                                 O_WRONLY | O_NOCTTY | O_CLOEXEC);

    if (console_fd >= 0) {
        nexora_banner(console_fd, 0, release, release_len,
                      have_uts ? &uts : NULL);
        nexora_idle_forever();
    }

    /* Framebuffer console: clear any remaining early kernel text first. */
    nexora_banner(display_fd, 1, release, release_len,
                  have_uts ? &uts : NULL);

    /* Serial console: keep it clean for automated log verification. */
    nexora_banner(serial_fd, 0, release, release_len,
                  have_uts ? &uts : NULL);

    nexora_idle_forever();
}

__attribute__((noreturn)) void _nexora_exit(long code)
{
    (void)nexora_syscall1(SYS_exit, code);
    for (;;)
        __asm__ __volatile__("hlt");
}
