/*
 * NEXORA OS SDK - freestanding application entry helpers (Phase 4)
 *
 * Header-only helpers for NEXORA applications compiled with the SDK against
 * the NEXORA userspace runtime (nexora_user.h). Applications are freestanding
 * static ELF64 binaries with raw Linux syscalls and no C library; they run
 * inside the per-application Landlock + seccomp sandbox applied by
 * /usr/bin/nexora-app.
 *
 * NEXORA_APP_VERSION is set by tools/nexora-sdk/build_app.py from the app
 * manifest at build time. Include exactly one translation unit per binary.
 */

#ifndef NEXORA_APP_H
#define NEXORA_APP_H

#include "nexora_user.h"

#ifndef NEXORA_APP_VERSION
#define NEXORA_APP_VERSION "1.0"
#endif

static inline const char *nx_env_get(char *const envp[], const char *key)
{
    nx_ulong key_len = nx_strlen(key);
    int i;

    if (envp == NULL)
        return NULL;
    for (i = 0; envp[i] != NULL; i++) {
        if (nx_strncmp(envp[i], key, key_len) == 0 &&
            envp[i][key_len] == '=')
            return &envp[i][key_len + 1];
    }
    return NULL;
}

/*
 * Define the process entry point. fn must be __attribute__((used, noreturn))
 * with the signature void fn(long argc, char **argv, char **envp).
 */
#define NEXORA_APP_ENTRY(fn) \
    __attribute__((naked, noreturn)) void _start(void) \
    { \
        __asm__ __volatile__( \
            "xor %%rbp, %%rbp\n" \
            "mov (%%rsp), %%rdi\n" \
            "lea 8(%%rsp), %%rsi\n" \
            "lea 16(%%rsp,%%rdi,8), %%rdx\n" \
            "and $-16, %%rsp\n" \
            "call " #fn "\n" \
            "1: jmp 1b\n" \
            : \
            : \
            : "rdi", "rsi", "rdx"); \
    }

#endif /* NEXORA_APP_H */
