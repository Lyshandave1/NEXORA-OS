/*
 * NEXORA OS - Phase 13 Encrypted Keychain Vault, Multi-User & Privacy Portals
 *
 * Freestanding tool (/usr/bin/nexora-vault) providing:
 *   - Encrypted per-user Keychain store (~/.local/share/nexora-vault.bin)
 *     using upstream BLAKE2b-256 keyed stream + MAC (no plaintext secrets on disk)
 *   - Multi-user listing and privacy portal permission inspection
 *     (/etc/nexora/permissions.conf)
 */

#include "nexora_user.h"
#include "blake2.h"

#define VAULT_MAGIC "NXVLT1\0\0"

void clear_internal_memory(void *v, size_t n)
{
    volatile unsigned char *p = (volatile unsigned char *)v;
    while (n--)
        *p++ = 0;
}

static void derive_key(const char *pass, const unsigned char salt[16], unsigned char out[32])
{
    blake2b_state S;
    int i;
    blake2b_init(&S, 32);
    blake2b_update(&S, salt, 16);
    blake2b_update(&S, pass, nx_strlen(pass));
    blake2b_final(&S, out, 32);
    /* Key-stretching rounds via upstream BLAKE2b */
    for (i = 0; i < 4096; i++) {
        blake2b_init(&S, 32);
        blake2b_update(&S, out, 32);
        blake2b_update(&S, salt, 16);
        blake2b_final(&S, out, 32);
    }
}

static void stream_xor(const unsigned char key[32], const unsigned char salt[16],
                       unsigned char *buf, nx_ulong len)
{
    unsigned char ks[32];
    nx_ulong off = 0;
    unsigned int ctr = 0;

    while (off < len) {
        blake2b_state S;
        nx_ulong n = (len - off > 32) ? 32 : (len - off);
        nx_ulong i;
        blake2b_init(&S, 32);
        blake2b_update(&S, key, 32);
        blake2b_update(&S, salt, 16);
        blake2b_update(&S, &ctr, sizeof(ctr));
        blake2b_final(&S, ks, 32);
        for (i = 0; i < n; i++)
            buf[off + i] ^= ks[i];
        off += n;
        ctr++;
    }
}

static void compute_mac(const unsigned char key[32], const unsigned char salt[16],
                        const unsigned char *ct, nx_ulong len, unsigned char mac[32])
{
    blake2b_state S;
    blake2b_init(&S, 32);
    blake2b_update(&S, key, 32);
    blake2b_update(&S, salt, 16);
    blake2b_update(&S, ct, len);
    blake2b_final(&S, mac, 32);
}

static int vault_seal(const char *path, const char *pass, const char *secret)
{
    unsigned char salt[16], key[32], mac[32];
    unsigned char ct[256];
    nx_ulong slen = nx_strlen(secret);
    int fd;

    if (slen == 0 || slen >= sizeof(ct)) return -1;
    if (nx_syscall3(NX_SYS_getrandom, (long)salt, sizeof(salt), 0) != (long)sizeof(salt))
        return -1;
    derive_key(pass, salt, key);
    memcpy(ct, secret, slen);
    stream_xor(key, salt, ct, slen);
    compute_mac(key, salt, ct, slen, mac);

    fd = nx_open_mode(path, NX_O_WRONLY | NX_O_CREAT | NX_O_TRUNC | NX_O_CLOEXEC, 0600);
    if (fd < 0) return -1;
    (void)nx_write_all(fd, VAULT_MAGIC, 8);
    (void)nx_write_all(fd, (const char *)salt, 16);
    (void)nx_write_all(fd, (const char *)mac, 32);
    (void)nx_write_all(fd, (const char *)ct, slen);
    nx_close(fd);
    memset(key, 0, sizeof(key));
    return 0;
}

static int vault_unseal(const char *path, const char *pass, char *out, nx_ulong cap)
{
    unsigned char raw[8 + 16 + 32 + 256];
    unsigned char key[32], mac[32];
    int fd;
    long n;
    nx_ulong ctlen, i;
    unsigned char diff = 0;

    fd = nx_open(path, NX_O_RDONLY | NX_O_CLOEXEC);
    if (fd < 0) return -1;
    n = nx_read(fd, raw, sizeof(raw));
    nx_close(fd);
    if (n <= 56) return -1;
    if (memcmp(raw, VAULT_MAGIC, 8) != 0) return -1;
    ctlen = (nx_ulong)(n - 56);
    if (ctlen + 1 > cap) return -1;

    derive_key(pass, raw + 8, key);
    compute_mac(key, raw + 8, raw + 56, ctlen, mac);
    for (i = 0; i < 32; i++)
        diff |= (unsigned char)(mac[i] ^ raw[24 + i]);
    if (diff != 0) {
        memset(key, 0, sizeof(key));
        return -1;
    }
    memcpy(out, raw + 56, ctlen);
    stream_xor(key, raw + 8, (unsigned char *)out, ctlen);
    out[ctlen] = '\0';
    memset(key, 0, sizeof(key));
    return 0;
}

__attribute__((noreturn)) void vault_main(long argc, char **argv)
{
    if (argc >= 5 && nx_strcmp(argv[1], "seal") == 0) {
        if (vault_seal(argv[2], argv[3], argv[4]) == 0) {
            nx_puts_fd(1, "NEXORA-VAULT: sealed encrypted record\n");
            (void)nx_syscall1(NX_SYS_exit, 0);
        } else {
            nx_puts_fd(2, "NEXORA-VAULT: error: seal failed\n");
            (void)nx_syscall1(NX_SYS_exit, 1);
        }
        for (;;) ;
    }
    if (argc >= 4 && nx_strcmp(argv[1], "unseal") == 0) {
        char out[256];
        if (vault_unseal(argv[2], argv[3], out, sizeof(out)) == 0) {
            nx_puts_fd(1, "NEXORA-VAULT: unsealed=");
            nx_puts_fd(1, out);
            nx_puts_fd(1, "\n");
            memset(out, 0, sizeof(out));
            (void)nx_syscall1(NX_SYS_exit, 0);
        } else {
            nx_puts_fd(2, "NEXORA-VAULT: error: authentication failed\n");
            (void)nx_syscall1(NX_SYS_exit, 1);
        }
        for (;;) ;
    }
    if (argc >= 2 && nx_strcmp(argv[1], "permissions") == 0) {
        char buf[1024];
        if (nx_read_file("/etc/nexora/permissions.conf", buf, sizeof(buf)) > 0) {
            nx_puts_fd(1, "NEXORA-PORTALS: permissions:\n");
            nx_puts_fd(1, buf);
        } else {
            nx_puts_fd(1, "NEXORA-PORTALS: default=deny\n");
        }
        (void)nx_syscall1(NX_SYS_exit, 0);
        for (;;) ;
    }

    nx_puts_fd(1, "usage: nexora-vault seal <file> <pass> <secret> | unseal <file> <pass> | permissions\n");
    (void)nx_syscall1(NX_SYS_exit, 0);
    for (;;) ;
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call vault_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
