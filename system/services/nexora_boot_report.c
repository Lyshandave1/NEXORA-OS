/*
 * NEXORA OS - boot report oneshot service (Phase 2)
 *
 * Runs once per boot from the NEXORA system manager. It:
 *   - increments the persistent boot counter in /var/lib/nexora/boot-count
 *   - reports kernel release/machine, root filesystem type/options,
 *     UEFI Secure Boot state and active kernel lockdown level.
 *
 * All lines are prefixed with "NEXORA-BOOT-REPORT: " and written to both
 * the serial and framebuffer consoles so they can be verified by the
 * automated tests and by a human watching the screen.
 *
 * Raw Linux x86_64 system calls only; no libc.
 */

#include "nexora_user.h"

#define PREFIX "NEXORA-BOOT-REPORT"
#define BOOT_COUNT_PATH "/var/lib/nexora/boot-count"
#define BOOT_COUNT_TMP "/var/lib/nexora/boot-count.tmp"
#define BOOT_LOG_PATH "/var/log/nexora-boot.log"
#define BOOT_LOG_MAX_BYTES 16384UL
#define SECURE_BOOT_VAR_NAME \
    "SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c"
#define SECURE_BOOT_VAR_ALT "/run/nexora/efivars/" SECURE_BOOT_VAR_NAME
#define SECURE_BOOT_VAR_STD "/sys/firmware/efi/efivars/" SECURE_BOOT_VAR_NAME
#define LOCKDOWN_PATH_ALT "/run/nexora/security/lockdown"
#define LOCKDOWN_PATH_STD "/sys/kernel/security/lockdown"

static struct nx_console con;

static void append_local_log(const char *line, nx_ulong len)
{
    int fd = nx_open_mode(BOOT_LOG_PATH,
                          NX_O_WRONLY | NX_O_CREAT | NX_O_APPEND | NX_O_CLOEXEC,
                          0644);
    if (fd < 0)
        return;
    {
        long sz = nx_lseek(fd, 0, NX_SEEK_END);
        if (sz > (long)BOOT_LOG_MAX_BYTES) {
            nx_close(fd);
            fd = nx_open_mode(BOOT_LOG_PATH,
                              NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC,
                              0644);
            if (fd < 0)
                return;
        }
    }
    (void)nx_write(fd, line, len);
    nx_close(fd);
}

static void report(const char *message)
{
    char line[384];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, PREFIX ": ");
    nx_append(line, sizeof(line), &pos, message);
    nx_append(line, sizeof(line), &pos, "\n");
    nx_console_write(&con, line);
    append_local_log(line, pos);
}

static void report_hardware(void)
{
    char message[256];
    nx_ulong pos = 0;

    nx_append(message, sizeof(message), &pos, "hw display=");
    nx_append(message, sizeof(message), &pos,
              nx_path_exists("/dev/fb0") ? "fb0" : "headless");
    nx_append(message, sizeof(message), &pos, " input=");
    nx_append(message, sizeof(message), &pos,
              nx_path_exists("/dev/input/event0") ? "evdev" : "none");
    nx_append(message, sizeof(message), &pos, " nvme=");
    nx_append(message, sizeof(message), &pos,
              nx_path_exists("/dev/nvme0n1") ? "present" : "none");
    nx_append(message, sizeof(message), &pos, " rtc=");
    nx_append(message, sizeof(message), &pos,
              nx_path_exists("/dev/rtc0") ? "ok" : "none");
    nx_append(message, sizeof(message), &pos, " pstore=");
    nx_append(message, sizeof(message), &pos,
              nx_is_dir("/sys/fs/pstore") ? "ok" : "none");
    report(message);
}

static unsigned long bump_boot_count(void)
{
    char buf[64];
    unsigned long count = 0;
    nx_ulong pos = 0;

    if (nx_read_file(BOOT_COUNT_PATH, buf, sizeof(buf)) > 0)
        (void)nx_parse_ulong(buf, &count);
    count++;

    pos = 0;
    nx_append_ulong(buf, sizeof(buf), &pos, count);
    nx_append(buf, sizeof(buf), &pos, "\n");

    /* Write to a temporary file, rename over the old one, then sync. */
    if (nx_write_file(BOOT_COUNT_TMP, buf, pos, 0644) == 0)
        (void)nx_syscall2(NX_SYS_rename, (long)BOOT_COUNT_TMP,
                          (long)BOOT_COUNT_PATH);
    (void)nx_syscall1(NX_SYS_sync, 0);
    return count;
}

static void report_kernel(void)
{
    struct nx_utsname uts;
    char message[256];
    nx_ulong pos = 0;

    if (nx_syscall1(NX_SYS_uname, (long)&uts) != 0) {
        report("kernel=unavailable");
        return;
    }
    nx_append(message, sizeof(message), &pos, "kernel=");
    nx_append(message, sizeof(message), &pos, uts.sysname);
    nx_append(message, sizeof(message), &pos, " ");
    nx_append(message, sizeof(message), &pos, uts.release);
    nx_append(message, sizeof(message), &pos, " ");
    nx_append(message, sizeof(message), &pos, uts.machine);
    report(message);
}

/* Parse /proc/mounts and report the filesystem mounted at "/". */
static void report_root(void)
{
    char mounts[4096];
    char *p = mounts;
    char message[384];

    if (nx_read_file("/proc/mounts", mounts, sizeof(mounts)) == 0) {
        report("root=unavailable");
        return;
    }

    while (*p != '\0') {
        char *line = p;
        char *fields[4];
        int field_count = 0;
        char *q;

        while (*p != '\0' && *p != '\n')
            p++;
        if (*p == '\n')
            *p++ = '\0';

        q = line;
        while (*q != '\0' && field_count < 4) {
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q == '\0')
                break;
            fields[field_count++] = q;
            while (*q != '\0' && *q != ' ' && *q != '\t')
                q++;
            if (*q != '\0')
                *q++ = '\0';
        }
        if (field_count < 4 || nx_strcmp(fields[1], "/") != 0)
            continue;

        {
            nx_ulong pos = 0;

            nx_append(message, sizeof(message), &pos, "root=");
            nx_append(message, sizeof(message), &pos, fields[0]);
            nx_append(message, sizeof(message), &pos, " fstype=");
            nx_append(message, sizeof(message), &pos, fields[2]);
            nx_append(message, sizeof(message), &pos, " options=");
            nx_append(message, sizeof(message), &pos, fields[3]);
            report(message);
        }
        return;
    }
    report("root=not-found");
}

static void report_secure_boot(void)
{
    unsigned char var[16];
    const char *paths[2] = { SECURE_BOOT_VAR_ALT, SECURE_BOOT_VAR_STD };
    int i;

    for (i = 0; i < 2; i++) {
        int fd = nx_open(paths[i], NX_O_RDONLY | NX_O_CLOEXEC);
        long n;

        if (fd < 0)
            continue;
        n = nx_syscall3(NX_SYS_read, fd, (long)var, (long)sizeof(var));
        nx_close(fd);
        if (n < 5)
            continue;
        /* efivarfs prefix: 4-byte attributes followed by the 1-byte value. */
        report(var[4] ? "secure-boot=1" : "secure-boot=0");
        return;
    }
    report("secure-boot=unknown");
}

static void report_lockdown(void)
{
    char buf[128];
    char message[160];
    nx_ulong len;
    nx_ulong i;
    nx_ulong start = 0;
    nx_ulong end = 0;
    int found = 0;
    nx_ulong pos = 0;

    len = nx_read_file(LOCKDOWN_PATH_ALT, buf, sizeof(buf));
    if (len == 0)
        len = nx_read_file(LOCKDOWN_PATH_STD, buf, sizeof(buf));
    if (len == 0) {
        report("lockdown=unavailable");
        return;
    }
    (void)nx_trim_trailing(buf, len);
    for (i = 0; buf[i] != '\0'; i++) {
        if (buf[i] == '[') {
            start = i + 1;
            found = 1;
        } else if (buf[i] == ']' && found) {
            end = i;
            break;
        }
    }
    if (!found || end <= start) {
        report("lockdown=unknown");
        return;
    }
    buf[end] = '\0';
    nx_append(message, sizeof(message), &pos, "lockdown=");
    nx_append(message, sizeof(message), &pos, buf + start);
    report(message);
}

__attribute__((noreturn, used)) void _start(void)
{
    char message[128];
    nx_ulong pos = 0;
    unsigned long count;

    nx_console_init(&con);

    count = bump_boot_count();
    pos = 0;
    nx_append(message, sizeof(message), &pos, "boot-count=");
    nx_append_ulong(message, sizeof(message), &pos, count);
    report(message);

    report_kernel();
    report_root();
    report_secure_boot();
    report_lockdown();
    report_hardware();

    nx_console_close(&con);
    (void)nx_syscall1(NX_SYS_exit, 0);
    for (;;)
        ;
}
