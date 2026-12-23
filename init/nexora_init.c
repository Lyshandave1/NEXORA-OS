/*
 * NEXORA OS - Phase 2 stage 1 init (initramfs PID 1)
 *
 * Own freestanding init that runs from the kernel's embedded initramfs:
 *   1. mounts devtmpfs, procfs and sysfs
 *   2. locates the NEXORA root device (default /dev/vda, override with
 *      nexora.root=<device> on the kernel command line)
 *   3. mounts the persistent ext4 root filesystem on /newroot
 *   4. moves the pseudo-filesystems and switch-roots into it
 *   5. executes /sbin/nexora-init (the NEXORA system manager) as PID 1
 *
 * Raw Linux x86_64 system calls only; no libc.
 */

#include "nexora_user.h"

#define PREFIX "nexora-init[stage1]"

static void log_line(const struct nx_console *con, const char *message)
{
    nx_console_write(con, PREFIX ": ");
    nx_console_write(con, message);
    nx_console_write(con, "\n");
}

static void log_failure(const struct nx_console *con, const char *what,
                        long code)
{
    char message[256];
    nx_ulong pos = 0;

    nx_append(message, sizeof(message), &pos, what);
    if (code != 0) {
        nx_append(message, sizeof(message), &pos, " (error -");
        nx_append_ulong(message, sizeof(message), &pos,
                        code < 0 ? (unsigned long)(-code) : (unsigned long)code);
        nx_append(message, sizeof(message), &pos, ")");
    }
    log_line(con, message);
}

static void parse_root_cmdline(char *root, nx_ulong cap)
{
    char cmdline[1024];
    char *p = cmdline;

    if (nx_read_file("/proc/cmdline", cmdline, sizeof(cmdline)) == 0)
        return;

    while (*p != '\0') {
        char *start;
        char saved;

        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
            p++;
        if (*p == '\0')
            break;
        start = p;
        while (*p != '\0' && *p != ' ' && *p != '\t' &&
               *p != '\n' && *p != '\r')
            p++;
        saved = *p;
        *p = '\0';
        if (nx_startswith(start, "nexora.root="))
            (void)nx_strlcpy(root, start + 12, cap);
        if (saved == '\0')
            break;
        *p = saved;
    }
}

static int wait_for_device(const char *path, unsigned long timeout_ms)
{
    unsigned long waited = 0;

    for (;;) {
        int fd = nx_open(path, NX_O_RDONLY | NX_O_CLOEXEC);

        if (fd >= 0) {
            nx_close(fd);
            return 0;
        }
        if (waited >= timeout_ms)
            return -1;
        nx_sleep_ms(100);
        waited += 100;
    }
}

static void move_mount(const struct nx_console *con, const char *source,
                       const char *target)
{
    long ret = nx_mount(source, target, NULL, NX_MS_MOVE, NULL);

    if (ret < 0) {
        log_failure(con, "failed to move mount into new root", ret);
        nx_fatal(PREFIX, "switch_root failed");
    }
}

__attribute__((noreturn, used)) void _start(void)
{
    struct nx_console con;
    char root[256];
    char message[256];
    nx_ulong pos;
    long ret;
    char *const argv[] = { "/sbin/nexora-init", NULL };
    char *const envp[] = {
        "PATH=/sbin:/usr/sbin:/bin:/usr/bin",
        "HOME=/",
        "TERM=linux",
        NULL
    };

    /* Minimal pseudo-filesystems needed to find the root device and console.
     * Mount them before opening the console devices, since /dev in the
     * initramfs is empty until devtmpfs is mounted. */
    nx_mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
    nx_mount("proc", "/proc", "proc",
             NX_MS_NOSUID | NX_MS_NODEV | NX_MS_NOEXEC, NULL);
    nx_mount("sysfs", "/sys", "sysfs",
             NX_MS_NOSUID | NX_MS_NODEV | NX_MS_NOEXEC, NULL);
    nx_console_init(&con);

    log_line(&con, "starting NEXORA OS stage 1 initramfs");

    (void)nx_strlcpy(root, "/dev/vda", sizeof(root));
    parse_root_cmdline(root, sizeof(root));

    pos = 0;
    nx_append(message, sizeof(message), &pos, "waiting for root device ");
    nx_append(message, sizeof(message), &pos, root);
    log_line(&con, message);

    if (wait_for_device(root, 5000) != 0) {
        log_failure(&con, "root device not found", 0);
        nx_fatal(PREFIX, "NEXORA BOOT FAILED: root device missing");
    }

    ret = nx_mount(root, "/newroot", "ext4", 0, NULL);
    if (ret < 0) {
        log_failure(&con, "failed to mount ext4 root", ret);
        nx_fatal(PREFIX, "NEXORA BOOT FAILED: root mount");
    }

    pos = 0;
    nx_append(message, sizeof(message), &pos, "mounted ext4 root ");
    nx_append(message, sizeof(message), &pos, root);
    log_line(&con, message);

    move_mount(&con, "/dev", "/newroot/dev");
    move_mount(&con, "/proc", "/newroot/proc");
    move_mount(&con, "/sys", "/newroot/sys");

    ret = nx_syscall1(NX_SYS_chdir, (long)"/newroot");
    if (ret < 0) {
        log_failure(&con, "chdir /newroot failed", ret);
        nx_fatal(PREFIX, "NEXORA BOOT FAILED: chdir");
    }

    /* Pivot: move the new root mount over the initramfs root. */
    ret = nx_mount(".", "/", NULL, NX_MS_MOVE, NULL);
    if (ret < 0) {
        log_failure(&con, "moving new root to / failed", ret);
        nx_fatal(PREFIX, "NEXORA BOOT FAILED: switch_root");
    }

    ret = nx_syscall1(NX_SYS_chroot, (long)".");
    if (ret < 0) {
        log_failure(&con, "chroot failed", ret);
        nx_fatal(PREFIX, "NEXORA BOOT FAILED: chroot");
    }
    if (nx_syscall1(NX_SYS_chdir, (long)"/") < 0)
        nx_fatal(PREFIX, "NEXORA BOOT FAILED: chdir /");

    log_line(&con, "switching to /sbin/nexora-init (system manager)");

    ret = nx_execve(argv[0], argv, envp);
    log_failure(&con, "exec /sbin/nexora-init failed", ret);
    nx_fatal(PREFIX, "NEXORA BOOT FAILED: exec system manager");
}
