/*
 * NEXORA OS - nexora-probe (Phase 3 verification helper)
 *
 * Small freestanding diagnostic used by the M3 QEMU tests:
 *   - reports uid/gid and uname
 *   - reads two development fixture files in /etc/nexora (both 0644, so DAC
 *     allows both; an enforcing Landlock ruleset denies probe-denied)
 *   - attempts socket(AF_INET, SOCK_STREAM, 0) to prove default-deny network
 *     (kernel has no INET protocol family; inside nexora-sandbox seccomp
 *     returns EPERM before the syscall reaches the network core)
 */

#include "nexora_user.h"

#define PROBE_ALLOWED "/etc/nexora/probe-allowed"
#define PROBE_DENIED "/etc/nexora/probe-denied"

static long read_fixture(const char *path, char *buf, nx_ulong cap)
{
    long fd = nx_syscall3(NX_SYS_open, (long)path,
                          NX_O_RDONLY | NX_O_CLOEXEC, 0);
    long r;

    if (fd < 0)
        return fd;
    r = nx_syscall3(NX_SYS_read, fd, (long)buf, (long)(cap - 1));
    nx_close((int)fd);
    if (r < 0)
        return r;
    buf[r] = '\0';
    (void)nx_trim_trailing(buf, (nx_ulong)r);
    return 0;
}

static void report_read(const char *label, const char *path)
{
    char data[128];
    long r = read_fixture(path, data, sizeof(data));

    nx_puts_fd(1, "NEXORA-PROBE: ");
    nx_puts_fd(1, label);
    if (r == 0) {
        nx_puts_fd(1, " read=ok errno=0 data=\"");
        nx_puts_fd(1, data);
        nx_puts_fd(1, "\"\n");
    } else {
        nx_puts_fd(1, " read=denied errno=");
        nx_put_ulong_fd(1, (unsigned long)(-r));
        nx_puts_fd(1, "\n");
    }
}

__attribute__((noreturn, used)) void _start(void)
{
    struct nx_utsname uts;
    char line[256];
    nx_ulong pos = 0;
    long s;

    nx_puts_fd(1, "NEXORA-PROBE: uid=");
    nx_put_ulong_fd(1, (unsigned long)nx_getuid());
    nx_puts_fd(1, " gid=");
    nx_put_ulong_fd(1, (unsigned long)nx_getgid());
    nx_puts_fd(1, " uname=");
    if (nx_syscall1(NX_SYS_uname, (long)&uts) == 0) {
        nx_append(line, sizeof(line), &pos, uts.sysname);
        nx_append(line, sizeof(line), &pos, " ");
        nx_append(line, sizeof(line), &pos, uts.release);
        nx_append(line, sizeof(line), &pos, " ");
        nx_append(line, sizeof(line), &pos, uts.machine);
        nx_puts_fd(1, line);
    } else {
        nx_puts_fd(1, "unavailable");
    }
    nx_puts_fd(1, "\n");

    report_read("allowed", PROBE_ALLOWED);
    report_read("denied", PROBE_DENIED);

    s = nx_syscall3(NX_SYS_socket, 2 /* AF_INET */, 1 /* SOCK_STREAM */, 0);
    if (s >= 0) {
        nx_close((int)s);
        nx_puts_fd(1, "NEXORA-PROBE: socket=open errno=0\n");
    } else {
        nx_puts_fd(1, "NEXORA-PROBE: socket=blocked errno=");
        nx_put_ulong_fd(1, (unsigned long)(-s));
        nx_puts_fd(1, "\n");
    }

    (void)nx_syscall1(NX_SYS_exit, 0);
    for (;;)
        ;
}
