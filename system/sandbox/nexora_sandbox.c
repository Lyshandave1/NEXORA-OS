/*
 * NEXORA OS - nexora-sandbox (Phase 3/4)
 *
 * Freestanding sandbox-policy launcher built on two upstream Linux security
 * facilities (no custom security primitives):
 *
 *   - Landlock LSM: filesystem access control. Only paths explicitly granted
 *     with --ro (read/execute) or --rw (read/write/create/remove) are
 *     accessible to the target after exec (shared helper nexora_landlock.h).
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
#include "nexora_landlock.h"

#define NX_MAX_RO 16
#define NX_MAX_RW 8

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

    if (nx_ll_install(ro, ro_count, rw, rw_count, "nexora-sandbox", &abi) != 0)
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
