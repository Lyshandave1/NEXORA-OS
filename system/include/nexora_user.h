/*
 * NEXORA OS - freestanding userspace runtime
 *
 * Shared, header-only runtime for NEXORA-owned PID 1 stages and system
 * services. It uses raw Linux x86_64 system calls and links against no C
 * library. It is compiled into each binary with:
 *
 *   gcc -std=gnu11 -Os -ffreestanding -fno-builtin -fno-stack-protector \
 *       -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-ident \
 *       -fno-pic -fno-pie -mno-red-zone -nostdlib -nostartfiles -static inline \
 *       -no-pie -Wl,--build-id=none -Wl,-e,_start
 */

#ifndef NEXORA_USER_H
#define NEXORA_USER_H

#include <stddef.h>
#include <stdint.h>

typedef unsigned long nx_ulong;

/* syscall numbers (Linux x86_64) */
#define NX_SYS_read 0
#define NX_SYS_write 1
#define NX_SYS_open 2
#define NX_SYS_close 3
#define NX_SYS_sync 162
#define NX_SYS_nanosleep 35
#define NX_SYS_getpid 39
#define NX_SYS_fork 57
#define NX_SYS_execve 59
#define NX_SYS_exit 60
#define NX_SYS_wait4 61
#define NX_SYS_uname 63
#define NX_SYS_getppid 110
#define NX_SYS_chdir 80
#define NX_SYS_rename 82
#define NX_SYS_mkdir 83
#define NX_SYS_unlink 87
#define NX_SYS_sethostname 170
#define NX_SYS_chroot 161
#define NX_SYS_mount 165
#define NX_SYS_umount2 166
#define NX_SYS_reboot 169
#define NX_SYS_getuid 102
#define NX_SYS_geteuid 107

/* open flags */
#define NX_O_RDONLY 0
#define NX_O_WRONLY 1
#define NX_O_RDWR 2
#define NX_O_CREAT 0100
#define NX_O_TRUNC 01000
#define NX_O_APPEND 02000
#define NX_O_NOCTTY 0400
#define NX_O_CLOEXEC 02000000

/* mount flags */
#define NX_MS_RDONLY 1
#define NX_MS_NOSUID 2
#define NX_MS_NODEV 4
#define NX_MS_NOEXEC 8
#define NX_MS_MOVE 8192

/* errors */
#define NX_EINTR 4

/* wait options */
#define NX_WNOHANG 1

/* reboot commands */
#define NX_REBOOT_MAGIC1 0xfee1deadUL
#define NX_REBOOT_MAGIC2 672274793UL
#define NX_REBOOT_POWER_OFF 0x4321fedcUL

#define NX_ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

struct nx_utsname {
    char sysname[65];
    char nodename[65];
    char release[65];
    char version[65];
    char machine[65];
    char domainname[65];
};

struct nx_timespec {
    long tv_sec;
    long tv_nsec;
};

/* ------------------------------------------------------------------ */
/* Raw system call bridges                                             */
/* ------------------------------------------------------------------ */

static inline long nx_syscall6(long nr, long a1, long a2, long a3,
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

static inline long nx_syscall1(long nr, long a1)
{
    return nx_syscall6(nr, a1, 0, 0, 0, 0, 0);
}

static inline long nx_syscall2(long nr, long a1, long a2)
{
    return nx_syscall6(nr, a1, a2, 0, 0, 0, 0);
}

static inline long nx_syscall3(long nr, long a1, long a2, long a3)
{
    return nx_syscall6(nr, a1, a2, a3, 0, 0, 0);
}

static inline long nx_syscall4(long nr, long a1, long a2, long a3, long a4)
{
    return nx_syscall6(nr, a1, a2, a3, a4, 0, 0);
}

static inline long nx_syscall5(long nr, long a1, long a2, long a3,
                        long a4, long a5)
{
    return nx_syscall6(nr, a1, a2, a3, a4, a5, 0);
}

/* ------------------------------------------------------------------ */
/* Compiler-emitted memory helpers (no libc)                           */
/* ------------------------------------------------------------------ */

void *memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;

    while (n--)
        *d++ = *s++;
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    unsigned char *d = (unsigned char *)dst;

    while (n--)
        *d++ = (unsigned char)c;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;

    if (d < s) {
        while (n--)
            *d++ = *s++;
    } else if (d > s) {
        d += n;
        s += n;
        while (n--)
            *--d = *--s;
    }
    return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;

    while (n--) {
        if (*x != *y)
            return (int)*x - (int)*y;
        x++;
        y++;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* String helpers                                                      */
/* ------------------------------------------------------------------ */

static inline nx_ulong nx_strlen(const char *s)
{
    nx_ulong n = 0;

    while (s[n] != '\0')
        n++;
    return n;
}

static inline nx_ulong nx_strnlen(const char *s, nx_ulong max)
{
    nx_ulong n = 0;

    while (n < max && s[n] != '\0')
        n++;
    return n;
}

static inline int nx_strcmp(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static inline int nx_strncmp(const char *a, const char *b, nx_ulong n)
{
    nx_ulong i = 0;

    while (i < n && a[i] != '\0' && a[i] == b[i])
        i++;
    if (i == n)
        return 0;
    return (int)(unsigned char)a[i] - (int)(unsigned char)b[i];
}

static inline int nx_startswith(const char *s, const char *prefix)
{
    nx_ulong n = nx_strlen(prefix);

    return nx_strncmp(s, prefix, n) == 0;
}

static inline void nx_strcpy(char *dst, const char *src)
{
    while ((*dst++ = *src++) != '\0')
        ;
}

/* Copy src into dst (capacity cap), always NUL-terminated. Returns length. */
static inline nx_ulong nx_strlcpy(char *dst, const char *src, nx_ulong cap)
{
    nx_ulong i = 0;

    if (cap == 0)
        return 0;
    while (i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
    return i;
}

static inline void nx_append(char *dst, nx_ulong cap, nx_ulong *pos, const char *s)
{
    nx_ulong len = nx_strlen(s);

    while (len > 0 && *pos + 1 < cap) {
        dst[*pos] = *s;
        (*pos)++;
        s++;
        len--;
    }
    if (cap > 0)
        dst[*pos < cap ? *pos : cap - 1] = '\0';
}

static inline void nx_append_ulong(char *dst, nx_ulong cap, nx_ulong *pos,
                            unsigned long value)
{
    char tmp[24];
    int i = 0;

    if (value == 0) {
        tmp[i++] = '0';
    } else {
        while (value > 0) {
            tmp[i++] = (char)('0' + (value % 10));
            value /= 10;
        }
    }
    while (i > 0) {
        char c[2];
        c[0] = tmp[--i];
        c[1] = '\0';
        nx_append(dst, cap, pos, c);
    }
}

/* Parse a non-negative decimal number; returns 0 on success, -1 on error. */
static inline int nx_parse_ulong(const char *s, unsigned long *out)
{
    unsigned long value = 0;
    int digits = 0;

    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
        s++;
    while (*s >= '0' && *s <= '9') {
        value = value * 10 + (unsigned long)(*s - '0');
        digits++;
        s++;
    }
    if (digits == 0)
        return -1;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
        s++;
    if (*s != '\0')
        return -1;
    *out = value;
    return 0;
}

/* ------------------------------------------------------------------ */
/* I/O helpers                                                         */
/* ------------------------------------------------------------------ */

static inline long nx_write_all(int fd, const char *buf, nx_ulong len)
{
    nx_ulong done = 0;

    if (fd < 0)
        return -1;
    while (done < len) {
        long ret = nx_syscall3(NX_SYS_write, fd, (long)(buf + done),
                               (long)(len - done));
        if (ret == -NX_EINTR)
            continue;
        if (ret <= 0)
            return -1;
        done += (nx_ulong)ret;
    }
    return 0;
}

static inline void nx_puts_fd(int fd, const char *s)
{
    if (fd >= 0)
        (void)nx_write_all(fd, s, nx_strlen(s));
}

static inline int nx_open(const char *path, int flags)
{
    long ret = nx_syscall3(NX_SYS_open, (long)path, flags, 0);

    return ret < 0 ? -1 : (int)ret;
}

static inline int nx_open_mode(const char *path, int flags, int mode)
{
    long ret = nx_syscall4(NX_SYS_open, (long)path, flags, mode, 0);

    return ret < 0 ? -1 : (int)ret;
}

static inline void nx_close(int fd)
{
    if (fd >= 0)
        (void)nx_syscall1(NX_SYS_close, fd);
}

static inline nx_ulong nx_read_file(const char *path, char *buf, nx_ulong cap)
{
    int fd;
    nx_ulong total = 0;

    if (cap == 0)
        return 0;
    buf[0] = '\0';
    fd = nx_open(path, NX_O_RDONLY | NX_O_CLOEXEC);
    if (fd < 0)
        return 0;
    while (total < cap - 1) {
        long ret = nx_syscall3(NX_SYS_read, fd, (long)(buf + total),
                               (long)(cap - 1 - total));
        if (ret == -NX_EINTR)
            continue;
        if (ret <= 0)
            break;
        total += (nx_ulong)ret;
    }
    nx_close(fd);
    buf[total] = '\0';
    return total;
}

/* Write a whole file (create/truncate). Returns 0 on success, -1 on error. */
static inline int nx_write_file(const char *path, const char *data, nx_ulong len,
                         int mode)
{
    int fd = nx_open_mode(path, NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC |
                          NX_O_CLOEXEC, mode);
    long ret;

    if (fd < 0)
        return -1;
    ret = nx_write_all(fd, data, len);
    nx_close(fd);
    return ret == 0 ? 0 : -1;
}

static inline nx_ulong nx_trim_trailing(char *s, nx_ulong len)
{
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' ||
                       s[len - 1] == ' ' || s[len - 1] == '\t'))
        len--;
    s[len] = '\0';
    return len;
}

/*
 * NEXORA text-mode console. NEXORA-owned output is written directly to the
 * serial port (for automated tests/logs) and to the framebuffer virtual
 * terminal (for the screen). Direct writes keep the output independent of
 * the kernel console log level, which is set low in the boot command line.
 */
struct nx_console {
    int serial;
    int display;
};

static inline void nx_console_init(struct nx_console *c)
{
    c->serial = nx_open("/dev/ttyS0",
                        NX_O_WRONLY | NX_O_NOCTTY | NX_O_CLOEXEC);
    c->display = nx_open("/dev/tty0",
                         NX_O_WRONLY | NX_O_NOCTTY | NX_O_CLOEXEC);
    if (c->serial < 0 && c->display < 0)
        c->display = nx_open("/dev/console",
                             NX_O_WRONLY | NX_O_NOCTTY | NX_O_CLOEXEC);
}

static inline void nx_console_write(const struct nx_console *c,
                                    const char *s)
{
    nx_puts_fd(c->serial, s);
    nx_puts_fd(c->display, s);
}

static inline void nx_console_close(struct nx_console *c)
{
    nx_close(c->serial);
    nx_close(c->display);
    c->serial = -1;
    c->display = -1;
}

/* ------------------------------------------------------------------ */
/* Process / filesystem helpers                                        */
/* ------------------------------------------------------------------ */

static inline long nx_mount(const char *source, const char *target,
                     const char *fstype, unsigned long flags,
                     const void *data)
{
    return nx_syscall5(NX_SYS_mount, (long)source, (long)target,
                       (long)fstype, (long)flags, (long)data);
}

static inline void nx_sleep_ms(unsigned long ms)
{
    struct nx_timespec ts;

    ts.tv_sec = (long)(ms / 1000);
    ts.tv_nsec = (long)((ms % 1000) * 1000000UL);
    while (nx_syscall2(NX_SYS_nanosleep, (long)&ts, 0) == -NX_EINTR)
        ;
}

static inline long nx_fork(void)
{
    return nx_syscall1(NX_SYS_fork, 0);
}

static inline long nx_execve(const char *path, char *const argv[],
                      char *const envp[])
{
    return nx_syscall3(NX_SYS_execve, (long)path, (long)argv, (long)envp);
}

static inline long nx_wait4(long pid, int *status, int options)
{
    return nx_syscall4(NX_SYS_wait4, pid, (long)status, options, 0);
}

static inline int nx_wifexited(int status)
{
    return (status & 0x7f) == 0;
}

static inline int nx_wexitstatus(int status)
{
    return (status >> 8) & 0xff;
}

static inline int nx_wifsignaled(int status)
{
    return (status & 0x7f) != 0 && (status & 0x7f) != 0x7f;
}

static inline int nx_wtermsig(int status)
{
    return status & 0x7f;
}

/*
 * Terminal failure path for PID 1: log the message, give the kernel log a
 * moment to flush, then power the machine off (QEMU exits on ACPI poweroff).
 * Loops forever if poweroff is not available; PID 1 must never return.
 */
__attribute__((noreturn)) static inline void nx_fatal(const char *prefix,
                                                      const char *message)
{
    struct nx_console console;

    nx_console_init(&console);
    nx_console_write(&console, prefix);
    nx_console_write(&console, ": ");
    nx_console_write(&console, message);
    nx_console_write(&console, "\n");
    nx_sleep_ms(250);
    for (;;) {
        (void)nx_syscall4(NX_SYS_reboot, (long)NX_REBOOT_MAGIC1,
                          (long)NX_REBOOT_MAGIC2, (long)NX_REBOOT_POWER_OFF,
                          0);
        nx_sleep_ms(1000);
    }
}

#endif /* NEXORA_USER_H */
