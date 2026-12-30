/*
 * MAWAX OS - system manager (PID 1) for Phase 2
 *
 * Replaces the bring-up PID 1 after switch_root. Responsibilities:
 *   - ensure pseudo-filesystems and tmpfs runtime directories are mounted
 *   - mount securityfs and efivarfs for Secure Boot / lockdown reporting
 *   - set the hostname to "mawax"
 *   - read service definitions from /etc/mawax/services.conf
 *   - run oneshot services to completion and supervise daemon services,
 *     restarting daemons that exit
 *   - print the MAWAX text-mode banner, service logs and readiness marker
 *   - reap orphaned children forever (PID 1 must never exit)
 *
 * Service config format: "<name> <oneshot|daemon> <absolute-exec-path>"
 * per line; blank lines and lines starting with '#' are ignored.
 *
 * Raw Linux x86_64 system calls only; no libc.
 */

#include "mawax_user.h"
#include "mawax_seccomp.h"

#define PREFIX "mawax-init"
#define SERVICES_CONFIG "/etc/mawax/services.conf"

#define NX_MAX_SERVICES 16
#define NX_NAME_MAX 32
#define NX_EXEC_MAX 128

struct nx_service {
    char name[NX_NAME_MAX];
    char exec[NX_EXEC_MAX];
    int is_daemon;
    long pid;
};

static struct nx_service services[NX_MAX_SERVICES];
static int service_count;
static struct nx_console con;

static void log_msg(const char *message)
{
    char line[512];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, PREFIX ": ");
    nx_append(line, sizeof(line), &pos, message);
    nx_append(line, sizeof(line), &pos, "\n");
    nx_console_write(&con, line);
}

static void log_service_event(const char *what, const char *name)
{
    char message[256];
    nx_ulong pos = 0;

    nx_append(message, sizeof(message), &pos, what);
    nx_append(message, sizeof(message), &pos, " ");
    nx_append(message, sizeof(message), &pos, name);
    log_msg(message);
}

static void log_service_status(const char *name, int status, int expected)
{
    char message[256];
    nx_ulong pos = 0;

    nx_append(message, sizeof(message), &pos, "service ");
    nx_append(message, sizeof(message), &pos, name);
    nx_append(message, sizeof(message), &pos, " exited status=");
    if (nx_wifexited(status)) {
        nx_append_ulong(message, sizeof(message), &pos,
                        (unsigned long)nx_wexitstatus(status));
    } else if (nx_wifsignaled(status)) {
        nx_append(message, sizeof(message), &pos, "signal");
        nx_append_ulong(message, sizeof(message), &pos,
                        (unsigned long)nx_wtermsig(status));
    } else {
        nx_append(message, sizeof(message), &pos, "unknown");
    }
    log_msg(message);
    (void)expected;
}

/* ------------------------------------------------------------------ */
/* Default-deny network policy (Phase 3)                               */
/* ------------------------------------------------------------------ */

/*
 * Installed once in PID 1 before any service is spawned. The filter is
 * inherited by every MAWAX userspace process and cannot be removed.
 * This is the default-deny network policy at the kernel boundary; combined
 * with no NIC drivers, QEMU -nic none and per-application sandbox stacking,
 * userland has no way to create or use sockets.
 */
static const int denied_network_syscalls[] = {
    41,  /* socket */
    42,  /* connect */
    43,  /* accept */
    44,  /* sendto */
    45,  /* recvfrom */
    46,  /* sendmsg */
    47,  /* recvmsg */
    48,  /* shutdown */
    49,  /* bind */
    50,  /* listen */
    53,  /* socketpair */
    54,  /* setsockopt */
    55,  /* getsockopt */
    288, /* accept4 */
    299, /* recvmmsg */
    307, /* sendmmsg */
    425, /* io_uring_setup */
    426, /* io_uring_enter */
    427  /* io_uring_register */
};

static int install_default_deny_network(void)
{
    if (nx_seccomp_install_deny(denied_network_syscalls,
                                (unsigned int)NX_ARRAY_LEN(
                                    denied_network_syscalls)) != 0) {
        log_msg("ERROR: cannot install default-deny network seccomp filter");
        return -1;
    }
    log_msg("network policy default-deny active (seccomp-BPF, inherited by all userland)");
    return 0;
}

/* ------------------------------------------------------------------ */
/* Child process management                                            */
/* ------------------------------------------------------------------ */

static long spawn_service(const struct nx_service *svc)
{
    char *const argv[] = { (char *)svc->exec, NULL };
    char *const envp[] = {
        "PATH=/sbin:/usr/sbin:/bin:/usr/bin",
        "HOME=/",
        "TERM=linux",
        NULL
    };
    long pid = nx_fork();

    if (pid == 0) {
        (void)nx_execve(svc->exec, argv, envp);
        /* Exec failed: exit with a distinctive status for the manager. */
        (void)nx_syscall1(NX_SYS_exit, 127);
        for (;;)
            ;
    }
    return pid;
}

static int find_service_by_pid(long pid)
{
    int i;

    for (i = 0; i < service_count; i++) {
        if (services[i].is_daemon && services[i].pid == pid)
            return i;
    }
    return -1;
}

static void reap_children(void)
{
    for (;;) {
        int status = 0;
        long pid = nx_wait4(-1, &status, NX_WNOHANG);
        int idx;

        if (pid <= 0)
            return;
        idx = find_service_by_pid(pid);
        if (idx < 0) {
            char message[96];
            nx_ulong pos = 0;

            nx_append(message, sizeof(message), &pos, "reaped orphan pid=");
            nx_append_ulong(message, sizeof(message), &pos, (unsigned long)pid);
            log_msg(message);
            continue;
        }
        services[idx].pid = 0;
        log_service_status(services[idx].name, status, 0);
        log_service_event("restarting daemon", services[idx].name);
        {
            long new_pid = spawn_service(&services[idx]);
            if (new_pid > 0) {
                services[idx].pid = new_pid;
            } else {
                log_service_event("failed to restart", services[idx].name);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Configuration                                                       */
/* ------------------------------------------------------------------ */

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static char *next_token(char **cursor)
{
    char *p = *cursor;
    char *start;

    while (*p != '\0' && is_space(*p))
        p++;
    if (*p == '\0' || *p == '\n' || *p == '#') {
        *cursor = p;
        return NULL;
    }
    start = p;
    while (*p != '\0' && *p != '\n' && !is_space(*p))
        p++;
    if (*p != '\0' && *p != '\n') {
        *p = '\0';
        p++;
    }
    *cursor = p;
    return start;
}

static int load_services(void)
{
    char buffer[4096];
    char *cursor = buffer;
    char *line;

    if (nx_read_file(SERVICES_CONFIG, buffer, sizeof(buffer)) == 0) {
        log_msg("ERROR: cannot read " SERVICES_CONFIG);
        return -1;
    }

    line = buffer;
    while (*line != '\0') {
        char *line_end = line;
        char *name;
        char *type;
        char *exec;
        char *rest;

        while (*line_end != '\0' && *line_end != '\n')
            line_end++;
        if (*line_end == '\n')
            *line_end++ = '\0';

        rest = line;
        name = next_token(&rest);
        type = next_token(&rest);
        exec = next_token(&rest);
        line = line_end;

        if (name == NULL)
            continue;
        if (type == NULL || exec == NULL) {
            log_msg("ERROR: malformed service line in " SERVICES_CONFIG);
            return -1;
        }
        if (service_count >= NX_MAX_SERVICES) {
            log_msg("ERROR: too many services in " SERVICES_CONFIG);
            return -1;
        }
        if (nx_strcmp(type, "oneshot") != 0 && nx_strcmp(type, "daemon") != 0) {
            log_msg("ERROR: unknown service type (expected oneshot or daemon)");
            return -1;
        }
        if (exec[0] != '/') {
            log_msg("ERROR: service exec path must be absolute");
            return -1;
        }

        (void)nx_strlcpy(services[service_count].name, name,
                         sizeof(services[service_count].name));
        (void)nx_strlcpy(services[service_count].exec, exec,
                         sizeof(services[service_count].exec));
        services[service_count].is_daemon =
            nx_strcmp(type, "daemon") == 0;
        services[service_count].pid = 0;
        service_count++;
    }
    (void)cursor;
    return service_count > 0 ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* Boot                                                                */
/* ------------------------------------------------------------------ */

static void mount_runtime_filesystems(void)
{
    long ret;

    nx_mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
    nx_mount("proc", "/proc", "proc",
             NX_MS_NOSUID | NX_MS_NODEV | NX_MS_NOEXEC, NULL);
    nx_mount("sysfs", "/sys", "sysfs",
             NX_MS_NOSUID | NX_MS_NODEV | NX_MS_NOEXEC, NULL);

    ret = nx_mount("tmpfs", "/run", "tmpfs",
                   NX_MS_NOSUID | NX_MS_NODEV, "mode=0755");
    if (ret < 0)
        log_msg("WARNING: tmpfs /run mount failed");
    ret = nx_mount("tmpfs", "/tmp", "tmpfs",
                   NX_MS_NOSUID | NX_MS_NODEV, "mode=1777");
    if (ret < 0)
        log_msg("WARNING: tmpfs /tmp mount failed");

    (void)nx_syscall2(NX_SYS_mkdir, (long)"/dev/pts", 0755);
    (void)nx_mount("devpts", "/dev/pts", "devpts",
                   NX_MS_NOSUID | NX_MS_NOEXEC, "gid=5,mode=620,ptmxmode=0666");

    /* Optional: only available on UEFI systems. Mounted under /run/mawax
     * (tmpfs) so the mount points can always be created; failures are
     * non-fatal and reported as "unavailable" by the boot-report service. */
    (void)nx_syscall2(NX_SYS_mkdir, (long)"/run/mawax", 0755);
    (void)nx_syscall2(NX_SYS_mkdir, (long)"/run/mawax/security", 0755);
    (void)nx_syscall2(NX_SYS_mkdir, (long)"/run/mawax/efivars", 0755);

    ret = nx_mount("securityfs", "/run/mawax/security", "securityfs",
                   NX_MS_NOSUID | NX_MS_NODEV | NX_MS_NOEXEC, NULL);
    if (ret < 0) {
        char message[160];
        nx_ulong pos = 0;

        nx_append(message, sizeof(message), &pos,
                  "WARNING: securityfs mount failed (error -");
        nx_append_ulong(message, sizeof(message), &pos,
                        (unsigned long)(-ret));
        nx_append(message, sizeof(message), &pos, ")");
        log_msg(message);
    }

    ret = nx_mount("efivarfs", "/run/mawax/efivars", "efivarfs",
                   NX_MS_NOSUID | NX_MS_NODEV | NX_MS_NOEXEC, NULL);
    if (ret < 0) {
        char message[160];
        nx_ulong pos = 0;

        nx_append(message, sizeof(message), &pos,
                  "WARNING: efivarfs mount failed (error -");
        nx_append_ulong(message, sizeof(message), &pos,
                        (unsigned long)(-ret));
        nx_append(message, sizeof(message), &pos, ")");
        log_msg(message);
    }
}

static void print_banner(void)
{
    struct nx_utsname uts;
    char release[128];
    char line[256];
    nx_ulong release_len = 0;
    nx_ulong pos;

    release[0] = '\0';
    release_len = nx_read_file("/etc/mawax-release", release,
                               sizeof(release));
    if (release_len > 0)
        (void)nx_trim_trailing(release, release_len);
    if (release[0] == '\0')
        (void)nx_strlcpy(release,
                         "MAWAX OS\nIndependent Linux-based Operating System",
                         sizeof(release));

    /* Clear the framebuffer terminal only; keep serial clean. */
    nx_puts_fd(con.display, "\033[2J\033[H");

    nx_console_write(&con, release);
    nx_console_write(&con, "\n\nStarting MAWAX system manager...\n");

    if (nx_syscall1(NX_SYS_uname, (long)&uts) == 0) {
        pos = 0;
        nx_append(line, sizeof(line), &pos, "Kernel: ");
        nx_append(line, sizeof(line), &pos, uts.sysname);
        nx_append(line, sizeof(line), &pos, " ");
        nx_append(line, sizeof(line), &pos, uts.release);
        nx_append(line, sizeof(line), &pos, " ");
        nx_append(line, sizeof(line), &pos, uts.machine);
        nx_append(line, sizeof(line), &pos, "\n");
        nx_console_write(&con, line);
    }

    nx_console_write(&con, "Init: mawax-init (PID 1, system manager)\n");
}

static void run_oneshots(void)
{
    int i;

    for (i = 0; i < service_count; i++) {
        struct nx_service *svc = &services[i];
        long pid;
        int status = 0;
        long waited;

        if (svc->is_daemon)
            continue;
        log_service_event("starting oneshot", svc->name);
        pid = spawn_service(svc);
        if (pid <= 0) {
            log_service_event("failed to spawn", svc->name);
            continue;
        }
        do {
            waited = nx_wait4(pid, &status, 0);
        } while (waited < 0);
        log_service_status(svc->name, status, 0);
    }
}

static void start_daemons(void)
{
    int i;

    for (i = 0; i < service_count; i++) {
        struct nx_service *svc = &services[i];
        long pid;

        if (!svc->is_daemon)
            continue;
        log_service_event("starting daemon", svc->name);
        pid = spawn_service(svc);
        if (pid <= 0) {
            log_service_event("failed to spawn", svc->name);
            continue;
        }
        svc->pid = pid;
        {
            char message[256];
            nx_ulong pos = 0;
            nx_append(message, sizeof(message), &pos, "daemon ");
            nx_append(message, sizeof(message), &pos, svc->name);
            nx_append(message, sizeof(message), &pos, " running pid=");
            nx_append_ulong(message, sizeof(message), &pos,
                            (unsigned long)pid);
            log_msg(message);
        }
    }
}

static void spawn_netd_if_present(void)
{
    if (!nx_path_exists("/usr/libexec/mawax-netd"))
        return;
    {
        char *const argv[] = { "/usr/libexec/mawax-netd", NULL };
        char *const envp[] = { "PATH=/sbin:/usr/sbin:/bin:/usr/bin", "HOME=/", NULL };
        long pid = nx_fork();
        if (pid == 0) {
            (void)nx_execve("/usr/libexec/mawax-netd", argv, envp);
            (void)nx_syscall1(NX_SYS_exit, 127);
            for (;;)
                ;
        }
        if (pid > 0)
            log_msg("started isolated network daemon mawax-netd");
    }
}

__attribute__((noreturn, used)) void _start(void)
{
    nx_console_init(&con);

    mount_runtime_filesystems();
    (void)nx_syscall2(NX_SYS_sethostname, (long)"mawax", 6);

    /* Spawn isolated network daemon BEFORE default-deny seccomp lock. */
    spawn_netd_if_present();

    /* Enforce default-deny networking for every process spawned below. */
    if (install_default_deny_network() != 0)
        nx_fatal(PREFIX, "MAWAX BOOT FAILED: network policy");

    print_banner();

    if (load_services() != 0) {
        log_msg("ERROR: no usable service definitions; boot cannot continue");
        nx_fatal(PREFIX, "MAWAX BOOT FAILED: service configuration");
    }

    run_oneshots();

    /* After the oneshot services (including the Phase 5 graphical splash)
     * the framebuffer belongs to the graphical login/desktop. Keep runtime
     * service logs on the serial console only so text writes cannot corrupt
     * the rendered screen. */
    if (con.display >= 0) {
        nx_close(con.display);
        con.display = -1;
    }

    start_daemons();

    nx_puts_fd(con.serial, "\nMAWAX SYSTEM READY\n");

    /* PID 1 main loop: reap children, restart daemons that exit. */
    for (;;) {
        reap_children();
        nx_sleep_ms(100);
    }
}
