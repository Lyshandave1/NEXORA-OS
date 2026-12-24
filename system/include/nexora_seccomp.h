/*
 * NEXORA OS - shared seccomp-BPF filter builder (Phase 3)
 *
 * Uses the standard Linux seccomp-BPF mechanism (no custom security
 * primitive): PR_SET_NO_NEW_PRIVS followed by seccomp(SECCOMP_SET_MODE_FILTER)
 * with an audit-architecture check and a list of denied syscall numbers.
 * Every denied syscall returns EPERM (errno 1); all others are allowed.
 *
 * The filter is inherited across fork/exec, cannot be removed, and stacks
 * with filters installed later by child processes (for example
 * nexora-sandbox). A missing seccomp facility is treated as a hard failure
 * by callers (fail closed).
 */

#ifndef NEXORA_SECCOMP_H
#define NEXORA_SECCOMP_H

#include "nexora_user.h"

#define NX_SECCOMP_MAX_DENY 60

struct nx_sock_filter {
    unsigned short code;
    unsigned char jt;
    unsigned char jf;
    unsigned int k;
};

struct nx_sock_fprog {
    unsigned short len;
    struct nx_sock_filter *filter;
};

#define NX_BPF_LD_W_ABS 0x20
#define NX_BPF_JMP_JEQ_K 0x15
#define NX_BPF_RET_K 0x06
#define NX_SECCOMP_RET_KILL_PROCESS 0x80000000U
#define NX_SECCOMP_RET_ERRNO_EPERM 0x00050001U
#define NX_AUDIT_ARCH_X86_64 0xc000003eU

/* Returns 0 on success, -1 if no_new_privs or seccomp filter install failed. */
static int nx_seccomp_install_deny(const int *syscalls, unsigned int count)
{
    struct nx_sock_filter insns[NX_SECCOMP_MAX_DENY * 2 + 5];
    struct nx_sock_fprog prog;
    unsigned int n = 0;
    unsigned int i;

    if (count > NX_SECCOMP_MAX_DENY)
        return -1;

    insns[n++] = (struct nx_sock_filter){ NX_BPF_LD_W_ABS, 0, 0, 4 };
    insns[n++] = (struct nx_sock_filter){ NX_BPF_JMP_JEQ_K, 1, 0,
                                          NX_AUDIT_ARCH_X86_64 };
    insns[n++] = (struct nx_sock_filter){ NX_BPF_RET_K, 0, 0,
                                          NX_SECCOMP_RET_KILL_PROCESS };
    insns[n++] = (struct nx_sock_filter){ NX_BPF_LD_W_ABS, 0, 0, 0 };

    for (i = 0; i < count; i++) {
        insns[n++] = (struct nx_sock_filter){ NX_BPF_JMP_JEQ_K, 0, 1,
                                              (unsigned int)syscalls[i] };
        insns[n++] = (struct nx_sock_filter){ NX_BPF_RET_K, 0, 0,
                                              NX_SECCOMP_RET_ERRNO_EPERM };
    }
    insns[n++] = (struct nx_sock_filter){ NX_BPF_RET_K, 0, 0,
                                          NX_SECCOMP_RET_ALLOW };

    if (nx_syscall5(NX_SYS_prctl, NX_PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0)
        return -1;

    prog.len = (unsigned short)n;
    prog.filter = insns;
    if (nx_syscall3(NX_SYS_seccomp, NX_SECCOMP_SET_MODE_FILTER, 0,
                    (long)&prog) < 0)
        return -1;
    return 0;
}

#endif /* NEXORA_SECCOMP_H */
