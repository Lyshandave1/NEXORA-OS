/*
 * NEXORA OS - nexora-sandbox (Phase 3)
 *
 * Freestanding sandbox-policy launcher built on two upstream Linux security
 * facilities (no custom security primitives):
 *
 *   - Landlock LSM: filesystem access control. Only paths explicitly granted
 *     with --ro (read/execute) or --rw (read/write/create/remove) are
 *     accessible to the target after exec.
 *   - seccomp-BPF: denies network, module, mount, namespace, ptrace, BPF,
 *     io_uring and related syscalls with EPERM. Requires no_new_privs.
 *
 * Usage:
 *   nexora-sandbox [--ro PATH]... [--rw PATH]... -- /absolute/program [args...]
 *
 * If Landlock or seccomp setup fails the launcher exits without executing the
 * target (fail closed).
 */

#include "nexora_user.h"
#include "nexora_seccomp.h"

#define NX_LL_CREATE_RULESET_VERSION 1
#define NX_LL_RULE_PATH_BENEATH 1

#define NX_LL_EXECUTE (1ULL << 0)
#define NX_LL_WRITE_FILE (1ULL << 1)
#define NX_LL_READ_FILE (1ULL << 2)
#define NX_LL_READ_DIR (1ULL << 3)
#define NX_LL_REMOVE_DIR (1ULL << 4)
#define NX_LL_REMOVE_FILE (1ULL << 5)
#define NX_LL_MAKE_CHAR (1ULL << 6)
#define NX_LL_MAKE_DIR (1ULL << 7)
#define NX_LL_MAKE_REG (1ULL << 8)
#define NX_LL_MAKE_SOCK (1ULL << 9)
#define NX_LL_MAKE_FIFO (1ULL << 10)
#define NX_LL_MAKE_BLOCK (1ULL << 11)
#define NX_LL_MAKE_SYM (1ULL << 12)
#define NX_LL_REFER (1ULL << 13)
#define NX_LL_TRUNCATE (1ULL << 14)
#define NX_LL_IOCTL_DEV (1ULL << 15)

#define NX_MAX_RO 16
#define NX_MAX_RW 8

struct nx_landlock_ruleset_attr {
    unsigned long long handled_access_fs;
};

struct __attribute__((packed)) nx_landlock_path_beneath_attr {
    unsigned long long allowed_access;
    int parent_fd;
};

static const int blocked_syscalls[] = {
    41,   /* socket */
    42,   /* connect */
    43,   /* accept */
    44,   /* sendto */
    45,   /* recvfrom */
    46,   /* sendmsg */
    47,   /* recvmsg */
    48,   /* shutdown */
    49,   /* bind */
    50,   /* listen */
    53,   /* socketpair */
    54,   /* setsockopt */
    55,   /* getsockopt */
    101,  /* ptrace */
    165,  /* mount */
    166,  /* umount2 */
    169,  /* reboot */
    175,  /* init_module */
    176,  /* delete_module */
    246,  /* kexec_load */
    248,  /* add_key */
    249,  /* request_key */
    250,  /* keyctl */
    272,  /* unshare */
    288,  /* accept4 */
    298,  /* perf_event_open */
    308,  /* setns */
    310,  /* process_vm_readv */
    311,  /* process_vm_writev */
    313,  /* finit_module */
    320,  /* kexec_file_load */
    321,  /* bpf */
    323,  /* userfaultfd */
    425   /* io_uring_setup */
};

__attribute__((noreturn)) static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static void usage(void)
{
    nx_puts_fd(2,
        "usage: nexora-sandbox [--ro PATH]... [--rw PATH]... "
        "-- /absolute/program [args...]\n");
    exit_now(2);
}

static int add_landlock_rule(int ruleset_fd, const char *path, int rw,
                             unsigned long long handled)
{
    int is_dir = nx_is_dir(path);
    int path_fd = nx_open(path, NX_O_PATH | NX_O_CLOEXEC);
    unsigned long long allowed;
    struct nx_landlock_path_beneath_attr attr;
    long ret;

    if (path_fd < 0) {
        nx_puts_fd(2, "nexora-sandbox: cannot open rule path: ");
        nx_puts_fd(2, path);
        nx_puts_fd(2, "\n");
        return -1;
    }

    if (rw) {
        if (is_dir)
            allowed = handled;
        else
            allowed = handled & (NX_LL_EXECUTE | NX_LL_WRITE_FILE |
                                 NX_LL_READ_FILE | NX_LL_TRUNCATE |
                                 NX_LL_IOCTL_DEV);
    } else {
        allowed = NX_LL_EXECUTE | NX_LL_READ_FILE;
        if (is_dir)
            allowed |= NX_LL_READ_DIR;
        allowed &= handled;
    }
    if (allowed == 0) {
        nx_close(path_fd);
        return -1;
    }
    attr.allowed_access = allowed;
    attr.parent_fd = path_fd;
    ret = nx_syscall4(NX_SYS_landlock_add_rule, ruleset_fd,
                      NX_LL_RULE_PATH_BENEATH, (long)&attr, 0);
    nx_close(path_fd);
    if (ret < 0) {
        nx_puts_fd(2, "nexora-sandbox: landlock_add_rule failed for ");
        nx_puts_fd(2, path);
        nx_puts_fd(2, "\n");
        return -1;
    }
    return 0;
}

static int install_landlock(const char *const *ro, int ro_count,
                            const char *const *rw, int rw_count,
                            long *abi_out)
{
    struct nx_landlock_ruleset_attr attr;
    unsigned long long handled;
    long abi;
    long ruleset_fd;
    int i;

    abi = nx_syscall3(NX_SYS_landlock_create_ruleset, 0, 0,
                      NX_LL_CREATE_RULESET_VERSION);
    if (abi < 1) {
        nx_puts_fd(2, "nexora-sandbox: Landlock unavailable\n");
        return -1;
    }

    handled = 0x1fffULL; /* ABI 1 filesystem rights */
    if (abi >= 2)
        handled |= NX_LL_REFER;
    if (abi >= 3)
        handled |= NX_LL_TRUNCATE;
    if (abi >= 5)
        handled |= NX_LL_IOCTL_DEV;

    attr.handled_access_fs = handled;
    ruleset_fd = nx_syscall3(NX_SYS_landlock_create_ruleset,
                             (long)&attr, (long)sizeof(attr), 0);
    if (ruleset_fd < 0) {
        nx_puts_fd(2, "nexora-sandbox: landlock_create_ruleset failed\n");
        return -1;
    }
    for (i = 0; i < ro_count; i++) {
        if (add_landlock_rule((int)ruleset_fd, ro[i], 0, handled) != 0) {
            nx_close((int)ruleset_fd);
            return -1;
        }
    }
    for (i = 0; i < rw_count; i++) {
        if (add_landlock_rule((int)ruleset_fd, rw[i], 1, handled) != 0) {
            nx_close((int)ruleset_fd);
            return -1;
        }
    }

    if (nx_syscall5(NX_SYS_prctl, NX_PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
        nx_puts_fd(2, "nexora-sandbox: prctl(PR_SET_NO_NEW_PRIVS) failed\n");
        nx_close((int)ruleset_fd);
        return -1;
    }
    if (nx_syscall2(NX_SYS_landlock_restrict_self, ruleset_fd, 0) < 0) {
        nx_puts_fd(2, "nexora-sandbox: landlock_restrict_self failed\n");
        nx_close((int)ruleset_fd);
        return -1;
    }
    nx_close((int)ruleset_fd);
    *abi_out = abi;
    return 0;
}

static int install_seccomp(void)
{
    if (nx_seccomp_install_deny(blocked_syscalls,
                                (unsigned int)NX_ARRAY_LEN(blocked_syscalls)) != 0) {
        nx_puts_fd(2, "nexora-sandbox: seccomp filter install failed\n");
        return -1;
    }
    return 0;
}

__attribute__((used, noreturn)) void sandbox_main(long argc, char **argv)
{
    const char *ro[NX_MAX_RO];
    const char *rw[NX_MAX_RW];
    int ro_count = 0;
    int rw_count = 0;
    int prog_index = -1;
    long i;
    long abi = 0;
    char *const envp[] = {
        (char *)"PATH=/usr/bin:/sbin:/usr/sbin:/bin",
        (char *)"TERM=linux",
        NULL
    };

    for (i = 1; i < argc; i++) {
        if (nx_strcmp(argv[i], "--") == 0) {
            if (i + 1 < argc)
                prog_index = (int)(i + 1);
            break;
        }
        if (nx_strcmp(argv[i], "--ro") == 0 && i + 1 < argc) {
            if (ro_count >= NX_MAX_RO) {
                nx_puts_fd(2, "nexora-sandbox: too many --ro paths\n");
                exit_now(2);
            }
            ro[ro_count++] = argv[++i];
        } else if (nx_strcmp(argv[i], "--rw") == 0 && i + 1 < argc) {
            if (rw_count >= NX_MAX_RW) {
                nx_puts_fd(2, "nexora-sandbox: too many --rw paths\n");
                exit_now(2);
            }
            rw[rw_count++] = argv[++i];
        } else {
            usage();
        }
    }
    if (prog_index < 0 || argv[prog_index][0] != '/')
        usage();

    if (install_landlock(ro, ro_count, rw, rw_count, &abi) != 0)
        exit_now(126);
    if (install_seccomp() != 0)
        exit_now(126);

    nx_puts_fd(1, "NEXORA-SANDBOX: policy applied landlock_abi=");
    nx_put_ulong_fd(1, (unsigned long)abi);
    nx_puts_fd(1, " seccomp=1 ro=");
    nx_put_ulong_fd(1, (unsigned long)ro_count);
    nx_puts_fd(1, " rw=");
    nx_put_ulong_fd(1, (unsigned long)rw_count);
    nx_puts_fd(1, " exec=");
    nx_puts_fd(1, argv[prog_index]);
    nx_puts_fd(1, "\n");

    (void)nx_execve(argv[prog_index], &argv[prog_index], envp);
    nx_puts_fd(2, "nexora-sandbox: exec failed: ");
    nx_puts_fd(2, argv[prog_index]);
    nx_puts_fd(2, "\n");
    exit_now(126);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call sandbox_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
