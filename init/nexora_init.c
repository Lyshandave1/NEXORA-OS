/*
 * NEXORA OS - Phase 6A stage 1 init (initramfs PID 1)
 *
 * Own freestanding init that runs from the kernel's embedded initramfs:
 *   1. mounts devtmpfs, procfs and sysfs
 *   2. locates the NEXORA root filesystem:
 *      - explicit nexora.root=<device> if set on kernel cmdline
 *      - installed GPT root partition (/dev/vda2, /dev/sda2)
 *      - raw unpartitioned ext4 rootfs (/dev/vda, M2-M5 compatibility)
 *      - live ISO fallback (/dev/sr0 -> /iso/nexora/rootfs.ext4 copied into
 *        tmpfs and mounted via /dev/loop0, with /iso moved to /media/iso
 *        for nexora-install)
 *   3. moves the pseudo-filesystems and switch-roots into /newroot
 *   4. executes /sbin/nexora-init (the NEXORA system manager) as PID 1
 *
 * Raw Linux x86_64 system calls only; no libc.
 */

#include "nexora_user.h"

#define PREFIX "nexora-init[stage1]"
#define NX_LOOP_SET_FD 0x4C00UL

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

static int parse_root_cmdline(char *root, nx_ulong cap)
{
    char cmdline[1024];
    char *p = cmdline;
    int found = 0;

    if (nx_read_file("/proc/cmdline", cmdline, sizeof(cmdline)) == 0)
        return 0;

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
        if (nx_startswith(start, "nexora.root=")) {
            (void)nx_strlcpy(root, start + 12, cap);
            found = 1;
        }
        if (saved == '\0')
            break;
        *p = saved;
    }
    return found;
}

static int device_exists(const char *path)
{
    int fd = nx_open(path, NX_O_RDONLY | NX_O_CLOEXEC);

    if (fd >= 0) {
        nx_close(fd);
        return 1;
    }
    return 0;
}

static int wait_for_device(const char *path, unsigned long timeout_ms)
{
    unsigned long waited = 0;

    for (;;) {
        if (device_exists(path))
            return 0;
        if (waited >= timeout_ms)
            return -1;
        nx_sleep_ms(100);
        waited += 100;
    }
}

static int copy_file(const char *src, const char *dst)
{
    static unsigned char buf[65536];
    int in_fd;
    int out_fd;

    in_fd = nx_open(src, NX_O_RDONLY | NX_O_CLOEXEC);
    if (in_fd < 0)
        return -1;
    out_fd = nx_open_mode(dst, NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC,
                          0600);
    if (out_fd < 0) {
        nx_close(in_fd);
        return -1;
    }

    for (;;) {
        long r = nx_read(in_fd, buf, sizeof(buf));
        long off = 0;

        if (r == 0)
            break;
        if (r < 0) {
            if (r == -NX_EINTR)
                continue;
            nx_close(out_fd);
            nx_close(in_fd);
            return -1;
        }
        while (off < r) {
            long w = nx_write(out_fd, buf + off, (nx_ulong)(r - off));
            if (w <= 0) {
                if (w == -NX_EINTR)
                    continue;
                nx_close(out_fd);
                nx_close(in_fd);
                return -1;
            }
            off += w;
        }
    }

    nx_close(out_fd);
    nx_close(in_fd);
    return 0;
}

static int try_mount_ext4(const struct nx_console *con, const char *dev,
                          const char *label)
{
    char message[256];
    nx_ulong pos;
    long ret;

    if (!device_exists(dev))
        return -1;
    ret = nx_mount(dev, "/newroot", "ext4", 0, NULL);
    if (ret < 0)
        return -1;

    pos = 0;
    nx_append(message, sizeof(message), &pos, "mounted ");
    nx_append(message, sizeof(message), &pos, label);
    nx_append(message, sizeof(message), &pos, " ");
    nx_append(message, sizeof(message), &pos, dev);
    log_line(con, message);
    return 0;
}

static int try_mount_live_iso(const struct nx_console *con)
{
    long ret;
    int img_fd;
    int loop_fd;

    if (wait_for_device("/dev/sr0", 5000) != 0)
        return -1;

    ret = nx_mount("/dev/sr0", "/iso", "iso9660", NX_MS_RDONLY, NULL);
    if (ret < 0) {
        log_failure(con, "failed to mount /dev/sr0 as iso9660", ret);
        return -1;
    }
    log_line(con, "mounted installer ISO /dev/sr0 at /iso");

    ret = nx_mount("tmpfs", "/tmp", "tmpfs", 0, "size=128M");
    if (ret < 0) {
        log_failure(con, "failed to mount tmpfs for live rootfs", ret);
        return -1;
    }

    log_line(con, "loading /iso/nexora/rootfs.ext4 into RAM for live session");
    if (copy_file("/iso/nexora/rootfs.ext4", "/tmp/live-rootfs.ext4") != 0) {
        log_failure(con, "failed to copy /iso/nexora/rootfs.ext4", 0);
        return -1;
    }

    img_fd = nx_open("/tmp/live-rootfs.ext4", NX_O_RDWR | NX_O_CLOEXEC);
    if (img_fd < 0) {
        log_failure(con, "failed to open /tmp/live-rootfs.ext4", img_fd);
        return -1;
    }
    loop_fd = nx_open("/dev/loop0", NX_O_RDWR | NX_O_CLOEXEC);
    if (loop_fd < 0) {
        nx_close(img_fd);
        log_failure(con, "failed to open /dev/loop0", loop_fd);
        return -1;
    }
    ret = nx_ioctl(loop_fd, NX_LOOP_SET_FD, (unsigned long)img_fd);
    nx_close(loop_fd);
    nx_close(img_fd);
    if (ret < 0) {
        log_failure(con, "LOOP_SET_FD failed on /dev/loop0", ret);
        return -1;
    }

    ret = nx_mount("/dev/loop0", "/newroot", "ext4", 0, NULL);
    if (ret < 0) {
        log_failure(con, "failed to mount live /dev/loop0 as ext4", ret);
        return -1;
    }
    log_line(con, "mounted live ISO rootfs via /dev/loop0");
    return 0;
}

static int try_mount_ab_disk(const struct nx_console *con,
                             const char *p1, const char *p2, const char *p3)
{
    char buf[256];
    char active = 'A';
    unsigned long tries = 0;
    int recovery = 0;

    if (!device_exists(p2))
        return -1;

    /* Check ESP /EFI/NEXORA/slot.conf for A/B slot selection & auto-rollback. */
    if (device_exists(p1) && nx_mount(p1, "/iso", "vfat", 0, NULL) == 0) {
        if (nx_read_file("/iso/EFI/NEXORA/slot.conf", buf, sizeof(buf)) > 0) {
            char *line = buf;
            while (*line != '\0') {
                char *end = line;
                while (*end != '\0' && *end != '\n') end++;
                if (*end == '\n') *end++ = '\0';
                if (nx_startswith(line, "active=")) active = line[7];
                else if (nx_startswith(line, "tries=")) (void)nx_parse_ulong(line + 6, &tries);
                else if (nx_startswith(line, "recovery=")) recovery = (line[9] == '1');
                line = end;
            }
        }
        if (recovery) {
            log_line(con, "NEXORA-AB: recovery mode active, booting known-good slot A");
            active = 'A';
        } else if (active == 'B' && tries >= 3) {
            const char *reset = "active=A\ntries=0\nrecovery=0\n";
            log_line(con, "NEXORA-AB: slot B boot failure limit reached, auto-rolling back to slot A");
            (void)nx_write_file("/iso/EFI/NEXORA/slot.conf", reset, nx_strlen(reset), 0644);
            nx_sync();
            active = 'A';
        }
        (void)nx_umount2("/iso", 0);
    }

    if (active == 'B' && device_exists(p3)) {
        if (try_mount_ext4(con, p3, "installed ext4 root (slot B)") == 0)
            return 0;
        log_line(con, "NEXORA-AB: slot B mount failed, auto-rolling back to slot A");
    }
    return try_mount_ext4(con, p2, "installed ext4 root");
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
    int explicit_root = 0;
    int live_iso = 0;
    int mounted = 0;
    unsigned long waited = 0;
    long ret;
    char *const argv[] = { "/sbin/nexora-init", NULL };
    char *const envp[] = {
        "PATH=/sbin:/usr/sbin:/bin:/usr/bin",
        "HOME=/",
        "TERM=linux",
        NULL
    };

    nx_mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
    nx_mount("proc", "/proc", "proc",
             NX_MS_NOSUID | NX_MS_NODEV | NX_MS_NOEXEC, NULL);
    nx_mount("sysfs", "/sys", "sysfs",
             NX_MS_NOSUID | NX_MS_NODEV | NX_MS_NOEXEC, NULL);
    nx_console_init(&con);

    log_line(&con, "starting NEXORA OS stage 1 initramfs");

    root[0] = '\0';
    explicit_root = parse_root_cmdline(root, sizeof(root));

    if (explicit_root) {
        if (wait_for_device(root, 5000) != 0 ||
            try_mount_ext4(&con, root, "ext4 root") != 0) {
            log_failure(&con, "failed to mount explicit root", 0);
            nx_fatal(PREFIX, "NEXORA BOOT FAILED: root mount");
        }
        mounted = 1;
    } else {
        /* Give virtio-blk/AHCI/NVMe devices a short window to appear. */
        while (waited < 3000) {
            if (device_exists("/dev/vda2") || device_exists("/dev/nvme0n1p2") ||
                device_exists("/dev/sda2") || device_exists("/dev/vda") ||
                device_exists("/dev/sr0"))
                break;
            nx_sleep_ms(100);
            waited += 100;
        }
        /* Allow partition table scan to finish if /dev/vda just appeared. */
        if (device_exists("/dev/vda") && !device_exists("/dev/vda2"))
            nx_sleep_ms(200);

        /* 1. Installed GPT root partition (Phase 6A/6B/10 A/B slots). */
        if (try_mount_ab_disk(&con, "/dev/vda1", "/dev/vda2", "/dev/vda3") == 0) {
            mounted = 1;
        } else if (try_mount_ab_disk(&con, "/dev/nvme0n1p1", "/dev/nvme0n1p2", "/dev/nvme0n1p3") == 0) {
            mounted = 1;
        } else if (try_mount_ab_disk(&con, "/dev/sda1", "/dev/sda2", "/dev/sda3") == 0) {
            mounted = 1;
        }
        /* 2. Raw unpartitioned ext4 rootfs (Phases 2-5 compatibility). */
        else if (try_mount_ext4(&con, "/dev/vda", "ext4 root") == 0) {
            mounted = 1;
        }
        /* 3. Live ISO boot with blank target disk (Phase 6A installer). */
        else if (try_mount_live_iso(&con) == 0) {
            mounted = 1;
            live_iso = 1;
        }
    }

    if (!mounted) {
        log_failure(&con, "no NEXORA root filesystem or live ISO found", 0);
        nx_fatal(PREFIX, "NEXORA BOOT FAILED: root device missing");
    }

    if (live_iso) {
        (void)nx_mkdir("/newroot/media", 0755);
        (void)nx_mkdir("/newroot/media/iso", 0755);
        move_mount(&con, "/iso", "/newroot/media/iso");
    }

    move_mount(&con, "/dev", "/newroot/dev");
    move_mount(&con, "/proc", "/newroot/proc");
    move_mount(&con, "/sys", "/newroot/sys");

    ret = nx_syscall1(NX_SYS_chdir, (long)"/newroot");
    if (ret < 0) {
        log_failure(&con, "chdir /newroot failed", ret);
        nx_fatal(PREFIX, "NEXORA BOOT FAILED: chdir");
    }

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
