/*
 * NEXORA OS - shared Landlock filesystem policy helper (Phase 3/4)
 *
 * Freestanding wrapper around the upstream Linux Landlock LSM: create a
 * ruleset for the ABI-negotiated filesystem rights and grant only the paths
 * requested as read-only (--ro / ro=) or read-write (--rw / rw=). Requires
 * PR_SET_NO_NEW_PRIVS before landlock_restrict_self. Used by
 * nexora-sandbox (CLI policy foundation) and nexora-app (per-app profiles).
 *
 * Header-only, included by exactly one translation unit per binary
 * (nexora_user.h defines the shared mem/string helpers).
 */

#ifndef NEXORA_LANDLOCK_H
#define NEXORA_LANDLOCK_H

#include "nexora_user.h"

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

struct nx_landlock_ruleset_attr {
    unsigned long long handled_access_fs;
};

struct __attribute__((packed)) nx_landlock_path_beneath_attr {
    unsigned long long allowed_access;
    int parent_fd;
};

static inline int nx_ll_add_rule(int ruleset_fd, const char *path, int rw,
                                 unsigned long long handled, const char *who)
{
    int is_dir = nx_is_dir(path);
    int path_fd = nx_open(path, NX_O_PATH | NX_O_CLOEXEC);
    unsigned long long allowed;
    struct nx_landlock_path_beneath_attr attr;
    long ret;

    if (path_fd < 0) {
        nx_puts_fd(2, who);
        nx_puts_fd(2, ": cannot open rule path: ");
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
        nx_puts_fd(2, who);
        nx_puts_fd(2, ": landlock_add_rule failed for ");
        nx_puts_fd(2, path);
        nx_puts_fd(2, "\n");
        return -1;
    }
    return 0;
}

/* Returns 0 on success and writes the negotiated Landlock ABI to *abi_out. */
static inline int nx_ll_install(const char *const *ro, int ro_count,
                                const char *const *rw, int rw_count,
                                const char *who, long *abi_out)
{
    struct nx_landlock_ruleset_attr attr;
    unsigned long long handled;
    long abi;
    long ruleset_fd;
    int i;

    abi = nx_syscall3(NX_SYS_landlock_create_ruleset, 0, 0,
                      NX_LL_CREATE_RULESET_VERSION);
    if (abi < 1) {
        nx_puts_fd(2, who);
        nx_puts_fd(2, ": Landlock unavailable\n");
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
        nx_puts_fd(2, who);
        nx_puts_fd(2, ": landlock_create_ruleset failed\n");
        return -1;
    }
    for (i = 0; i < ro_count; i++) {
        if (nx_ll_add_rule((int)ruleset_fd, ro[i], 0, handled, who) != 0) {
            nx_close((int)ruleset_fd);
            return -1;
        }
    }
    for (i = 0; i < rw_count; i++) {
        if (nx_ll_add_rule((int)ruleset_fd, rw[i], 1, handled, who) != 0) {
            nx_close((int)ruleset_fd);
            return -1;
        }
    }

    if (nx_syscall5(NX_SYS_prctl, NX_PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
        nx_puts_fd(2, who);
        nx_puts_fd(2, ": prctl(PR_SET_NO_NEW_PRIVS) failed\n");
        nx_close((int)ruleset_fd);
        return -1;
    }
    if (nx_syscall2(NX_SYS_landlock_restrict_self, ruleset_fd, 0) < 0) {
        nx_puts_fd(2, who);
        nx_puts_fd(2, ": landlock_restrict_self failed\n");
        nx_close((int)ruleset_fd);
        return -1;
    }
    nx_close((int)ruleset_fd);
    *abi_out = abi;
    return 0;
}

#endif /* NEXORA_LANDLOCK_H */
