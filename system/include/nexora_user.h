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
#define NX_SYS_poll 7
#define NX_SYS_lseek 8
#define NX_SYS_mmap 9
#define NX_SYS_munmap 11
#define NX_SYS_ioctl 16
#define NX_SYS_access 21
#define NX_SYS_dup2 33
#define NX_SYS_nanosleep 35
#define NX_SYS_getpid 39
#define NX_SYS_socket 41
#define NX_SYS_connect 42
#define NX_SYS_accept 43
#define NX_SYS_sendto 44
#define NX_SYS_recvfrom 45
#define NX_SYS_bind 49
#define NX_SYS_setsockopt 54
#define NX_SYS_fork 57
#define NX_SYS_execve 59
#define NX_SYS_exit 60
#define NX_SYS_wait4 61
#define NX_SYS_kill 62
#define NX_SYS_uname 63
#define NX_SYS_fcntl 72
#define NX_SYS_fsync 74
#define NX_SYS_getcwd 79
#define NX_SYS_chdir 80
#define NX_SYS_rename 82
#define NX_SYS_mkdir 83
#define NX_SYS_rmdir 84
#define NX_SYS_unlink 87
#define NX_SYS_chmod 90
#define NX_SYS_chown 92
#define NX_SYS_umask 95
#define NX_SYS_getuid 102
#define NX_SYS_getgid 104
#define NX_SYS_setuid 105
#define NX_SYS_setgid 106
#define NX_SYS_geteuid 107
#define NX_SYS_getegid 108
#define NX_SYS_getppid 110
#define NX_SYS_setsid 112
#define NX_SYS_setresuid 117
#define NX_SYS_setresgid 119
#define NX_SYS_prctl 157
#define NX_SYS_chroot 161
#define NX_SYS_sync 162
#define NX_SYS_mount 165
#define NX_SYS_umount2 166
#define NX_SYS_reboot 169
#define NX_SYS_sethostname 170
#define NX_SYS_getdents64 217
#define NX_SYS_clock_gettime 228
#define NX_SYS_unshare 272
#define NX_SYS_pipe2 293
#define NX_SYS_seccomp 317
#define NX_SYS_getrandom 318
#define NX_SYS_landlock_create_ruleset 444
#define NX_SYS_landlock_add_rule 445
#define NX_SYS_landlock_restrict_self 446

/* open flags */
#define NX_O_RDONLY 0
#define NX_O_WRONLY 1
#define NX_O_RDWR 2
#define NX_O_CREAT 0100
#define NX_O_TRUNC 01000
#define NX_O_APPEND 02000
#define NX_O_NONBLOCK 04000
#define NX_O_NOCTTY 0400

#define NX_POLLIN 0x0001

struct nx_pollfd {
    int fd;
    short events;
    short revents;
};
#define NX_O_CLOEXEC 02000000
#define NX_O_DIRECTORY 0200000
#define NX_O_NOFOLLOW 0400000
#define NX_O_PATH 010000000

/* lseek whence */
#define NX_SEEK_SET 0
#define NX_SEEK_CUR 1
#define NX_SEEK_END 2

/* memory mapping */
#define NX_PROT_READ 1
#define NX_PROT_WRITE 2
#define NX_MAP_PRIVATE 0x02
#define NX_MAP_ANONYMOUS 0x20

/* ioctl */
#define NX_TCGETS 0x5401
#define NX_TCSETS 0x5402
#define NX_ECHO 0x0008
#define NX_F_GETFD 1
#define NX_F_SETFD 2
#define NX_FD_CLOEXEC 1

/* namespace / prctl / seccomp constants */
#define NX_CLONE_NEWNS 0x00020000
#define NX_CLONE_NEWUTS 0x04000000
#define NX_CLONE_NEWIPC 0x08000000
#define NX_CLONE_NEWUSER 0x10000000
#define NX_CLONE_NEWPID 0x20000000
#define NX_PR_SET_NO_NEW_PRIVS 38
#define NX_PR_SET_DUMPABLE 4
#define NX_SECCOMP_SET_MODE_FILTER 1
#define NX_SECCOMP_RET_ALLOW 0x7fff0000U
#define NX_SECCOMP_RET_ERRNO 0x00050000U
#define NX_EPERM 1
#define NX_ENOENT 2
#define NX_EIO 5
#define NX_EBADF 9
#define NX_ENOMEM 12
#define NX_EACCES 13
#define NX_EFAULT 14
#define NX_EEXIST 17
#define NX_ENODEV 19
#define NX_ENOTDIR 20
#define NX_EISDIR 21
#define NX_EINVAL 22
#define NX_ENOTTY 25
#define NX_ENOSYS 38
#define NX_ENOTEMPTY 39
#define NX_EAFNOSUPPORT 97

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

static inline long nx_poll(struct nx_pollfd *fds, unsigned long nfds, int timeout_ms)
{
    return nx_syscall3(NX_SYS_poll, (long)fds, (long)nfds, (long)timeout_ms);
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

/* ------------------------------------------------------------------ */
/* Phase 3 runtime helpers                                             */
/* ------------------------------------------------------------------ */

static inline long nx_mmap_anon(nx_ulong length)
{
    return nx_syscall6(NX_SYS_mmap, 0, (long)length,
                       NX_PROT_READ | NX_PROT_WRITE,
                       NX_MAP_PRIVATE | NX_MAP_ANONYMOUS, -1, 0);
}

static inline long nx_munmap(void *addr, nx_ulong length)
{
    return nx_syscall2(NX_SYS_munmap, (long)addr, (long)length);
}

static inline long nx_getrandom(void *buf, nx_ulong len)
{
    return nx_syscall3(NX_SYS_getrandom, (long)buf, (long)len, 0);
}

static inline long nx_read(int fd, void *buf, nx_ulong len)
{
    return nx_syscall3(NX_SYS_read, fd, (long)buf, (long)len);
}

static inline long nx_write(int fd, const void *buf, nx_ulong len)
{
    return nx_syscall3(NX_SYS_write, fd, (long)buf, (long)len);
}

static inline long nx_lseek(int fd, long offset, int whence)
{
    return nx_syscall3(NX_SYS_lseek, fd, offset, whence);
}

static inline long nx_ioctl(int fd, unsigned long req, unsigned long arg)
{
    return nx_syscall3(NX_SYS_ioctl, fd, (long)req, (long)arg);
}

static inline long nx_fsync(int fd)
{
    return nx_syscall1(NX_SYS_fsync, fd);
}

static inline void nx_sync(void)
{
    (void)nx_syscall1(NX_SYS_sync, 0);
}

static inline long nx_umount2(const char *target, int flags)
{
    return nx_syscall2(NX_SYS_umount2, (long)target, flags);
}

static inline int nx_chown(const char *path, long uid, long gid)
{
    return nx_syscall3(NX_SYS_chown, (long)path, uid, gid) < 0 ? -1 : 0;
}

static inline int nx_is_dir(const char *path)
{
    int fd = nx_open(path, NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);

    if (fd < 0)
        return 0;
    nx_close(fd);
    return 1;
}

static inline int nx_path_exists(const char *path)
{
    int fd = nx_open(path, NX_O_RDONLY | NX_O_CLOEXEC);

    if (fd < 0)
        return 0;
    nx_close(fd);
    return 1;
}

static inline int nx_rename(const char *oldpath, const char *newpath)
{
    return nx_syscall2(NX_SYS_rename, (long)oldpath, (long)newpath) < 0 ? -1 : 0;
}

static inline int nx_unlink(const char *path)
{
    return nx_syscall1(NX_SYS_unlink, (long)path) < 0 ? -1 : 0;
}

static inline int nx_rmdir(const char *path)
{
    return nx_syscall1(NX_SYS_rmdir, (long)path) < 0 ? -1 : 0;
}

static inline int nx_mkdir(const char *path, int mode)
{
    long ret = nx_syscall2(NX_SYS_mkdir, (long)path, mode);

    if (ret == -NX_EEXIST && nx_is_dir(path))
        return 0;
    return ret < 0 ? -1 : 0;
}

static inline int nx_mkdir_p(const char *path)
{
    char buf[512];
    nx_ulong len = nx_strlcpy(buf, path, sizeof(buf));
    nx_ulong i;

    if (len == 0 || len >= sizeof(buf))
        return -1;
    for (i = 1; i <= len; i++) {
        if (buf[i] == '/' || buf[i] == '\0') {
            char saved = buf[i];

            buf[i] = '\0';
            if (nx_mkdir(buf, 0755) != 0)
                return -1;
            buf[i] = saved;
        }
    }
    return 0;
}

static inline int nx_write_file_atomic(const char *path, const char *data,
                                       nx_ulong len, int mode)
{
    char tmp[560];
    nx_ulong pos = 0;

    nx_append(tmp, sizeof(tmp), &pos, path);
    nx_append(tmp, sizeof(tmp), &pos, ".tmp");
    if (nx_write_file(tmp, data, len, mode) != 0)
        return -1;
    if (nx_rename(tmp, path) != 0) {
        (void)nx_unlink(tmp);
        return -1;
    }
    return 0;
}

struct nx_termios {
    unsigned int iflag;
    unsigned int oflag;
    unsigned int cflag;
    unsigned int lflag;
    unsigned char line;
    unsigned char cc[19];
};

static inline int nx_tty_set_echo(int fd, int enable)
{
    struct nx_termios t;

    if (nx_syscall3(NX_SYS_ioctl, fd, NX_TCGETS, (long)&t) < 0)
        return -1;
    if (enable)
        t.lflag |= NX_ECHO;
    else
        t.lflag &= ~NX_ECHO;
    if (nx_syscall3(NX_SYS_ioctl, fd, NX_TCSETS, (long)&t) < 0)
        return -1;
    return 0;
}

/*
 * Read a line from a file descriptor byte by byte until newline/EOF.
 * Returns the number of characters stored (without newline), or -1 on EOF
 * without input. CR/LF are stripped. Backspace is handled for interactive
 * use; echo is left to the tty line discipline.
 */
static inline long nx_read_line(int fd, char *buf, nx_ulong cap, int *eof)
{
    nx_ulong len = 0;

    *eof = 0;
    if (cap == 0)
        return -1;
    for (;;) {
        char c;
        long r = nx_syscall3(NX_SYS_read, fd, (long)&c, 1);

        if (r == -NX_EINTR)
            continue;
        if (r < 0) {
            buf[len] = '\0';
            return r;
        }
        if (r == 0) {
            *eof = 1;
            break;
        }
        if (c == '\n' || c == '\r')
            break;
        if (c == '\b' || c == 0x7f) {
            if (len > 0)
                len--;
            continue;
        }
        if (len + 1 < cap)
            buf[len++] = c;
    }
    buf[len] = '\0';
    return (long)len;
}

static inline int nx_read_line_wait(int fd, char *buf, nx_ulong cap)
{
    for (;;) {
        int eof = 0;
        long r = nx_read_line(fd, buf, cap, &eof);

        if (r >= 0)
            return (int)r;
        /* EOF or a transient read error: wait briefly and retry, keep the
         * caller's prompt loop from spinning or losing the terminal. */
        nx_sleep_ms(eof ? 20 : 50);
    }
}

static inline long nx_fcntl(int fd, int cmd, long arg)
{
    return nx_syscall3(NX_SYS_fcntl, fd, cmd, arg);
}

static inline int nx_clear_cloexec(int fd)
{
    long flags = nx_fcntl(fd, NX_F_GETFD, 0);

    if (flags < 0)
        return -1;
    return nx_fcntl(fd, NX_F_SETFD, flags & ~NX_FD_CLOEXEC) < 0 ? -1 : 0;
}

static inline void nx_append_hex(char *dst, nx_ulong cap, nx_ulong *pos,
                                 unsigned long value, int digits)
{
    static const char hex[] = "0123456789abcdef";
    int i;

    for (i = digits - 1; i >= 0; i--) {
        char c[2];

        c[0] = hex[(value >> (i * 4)) & 0xf];
        c[1] = '\0';
        nx_append(dst, cap, pos, c);
    }
}

static inline long nx_getcwd(char *buf, nx_ulong size)
{
    return nx_syscall2(NX_SYS_getcwd, (long)buf, (long)size);
}

static inline long nx_chdir(const char *path)
{
    return nx_syscall1(NX_SYS_chdir, (long)path);
}

static inline int nx_chmod(const char *path, int mode)
{
    return nx_syscall2(NX_SYS_chmod, (long)path, mode) < 0 ? -1 : 0;
}

static inline long nx_getuid(void)
{
    return nx_syscall1(NX_SYS_getuid, 0);
}

static inline long nx_geteuid(void)
{
    return nx_syscall1(NX_SYS_geteuid, 0);
}

static inline long nx_getgid(void)
{
    return nx_syscall1(NX_SYS_getgid, 0);
}

static inline long nx_getegid(void)
{
    return nx_syscall1(NX_SYS_getegid, 0);
}

static inline long nx_setgid(long gid)
{
    return nx_syscall1(NX_SYS_setgid, gid);
}

static inline long nx_setuid(long uid)
{
    return nx_syscall1(NX_SYS_setuid, uid);
}

static inline long nx_setsid(void)
{
    return nx_syscall1(NX_SYS_setsid, 0);
}

static inline long nx_dup2(int oldfd, int newfd)
{
    return nx_syscall2(NX_SYS_dup2, oldfd, newfd);
}

static inline long nx_pipe2(int fds[2], int flags)
{
    return nx_syscall2(NX_SYS_pipe2, (long)fds, flags);
}

static inline long nx_kill(long pid, int sig)
{
    return nx_syscall2(NX_SYS_kill, pid, sig);
}

static inline void nx_put_ulong_fd(int fd, unsigned long value)
{
    char buf[24];
    int i = 0;
    int j;

    if (value == 0) {
        nx_puts_fd(fd, "0");
        return;
    }
    while (value > 0 && i < (int)sizeof(buf)) {
        buf[i++] = (char)('0' + (value % 10));
        value /= 10;
    }
    for (j = i - 1; j >= 0; j--) {
        char c[2];

        c[0] = buf[j];
        c[1] = '\0';
        nx_puts_fd(fd, c);
    }
}

#endif /* NEXORA_USER_H */
