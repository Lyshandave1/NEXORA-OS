/*
 * NEXORA OS - nexora-passwd (Phase 3)
 *
 * Freestanding Argon2id password helper built on the pinned PHC reference
 * implementation. Used at image build time to generate /etc/nexora/users.conf
 * and available as a NEXORA CLI tool.
 *
 * Usage:
 *   nexora-passwd hash [--salt <hex>] [--m <kib>] [--t <n>] [--p <n>] <password>
 *   nexora-passwd verify <phc-string> <password>
 */

#include "nexora_argon2.h"

__attribute__((noreturn)) static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int parse_hex(const char *hex, unsigned char *out, nx_ulong cap,
                     nx_ulong *out_len)
{
    nx_ulong len = nx_strlen(hex);
    nx_ulong i;

    if (len == 0 || (len % 2) != 0 || len / 2 > cap)
        return -1;
    for (i = 0; i < len / 2; i++) {
        int hi = hex_value(hex[i * 2]);
        int lo = hex_value(hex[i * 2 + 1]);

        if (hi < 0 || lo < 0)
            return -1;
        out[i] = (unsigned char)((hi << 4) | lo);
    }
    *out_len = len / 2;
    return 0;
}

static int fill_random(unsigned char *buf, nx_ulong len)
{
    nx_ulong done = 0;

    while (done < len) {
        long ret = nx_getrandom(buf + done, len - done);
        if (ret <= 0)
            return -1;
        done += (nx_ulong)ret;
    }
    return 0;
}

__attribute__((used)) void nexora_main(long argc, char **argv)
{
    char phc[NX_ARGON2_PHC_MAX];
    unsigned char salt[NX_ARGON2_SALT_LEN];
    nx_ulong salt_len = NX_ARGON2_SALT_LEN;
    unsigned int m_kib = NX_ARGON2_DEFAULT_M_KIB;
    unsigned int t_cost = NX_ARGON2_DEFAULT_T;
    unsigned int parallelism = NX_ARGON2_DEFAULT_P;
    int salt_fixed = 0;
    long i;

    if (argc >= 2 && nx_strcmp(argv[1], "hash") == 0) {
        const char *password = NULL;

        for (i = 2; i < argc; i++) {
            if (nx_strcmp(argv[i], "--salt") == 0 && i + 1 < argc) {
                if (parse_hex(argv[++i], salt, sizeof(salt), &salt_len) != 0) {
                    nx_puts_fd(2, "nexora-passwd: invalid --salt hex\n");
                    exit_now(2);
                }
                salt_fixed = 1;
            } else if (nx_strcmp(argv[i], "--m") == 0 && i + 1 < argc) {
                unsigned long v;
                if (nx_parse_ulong(argv[++i], &v) != 0 || v < 8 || v > 65536) {
                    nx_puts_fd(2, "nexora-passwd: invalid --m\n");
                    exit_now(2);
                }
                m_kib = (unsigned int)v;
            } else if (nx_strcmp(argv[i], "--t") == 0 && i + 1 < argc) {
                unsigned long v;
                if (nx_parse_ulong(argv[++i], &v) != 0 || v < 1 || v > 16) {
                    nx_puts_fd(2, "nexora-passwd: invalid --t\n");
                    exit_now(2);
                }
                t_cost = (unsigned int)v;
            } else if (nx_strcmp(argv[i], "--p") == 0 && i + 1 < argc) {
                unsigned long v;
                if (nx_parse_ulong(argv[++i], &v) != 0 || v < 1 || v > 8) {
                    nx_puts_fd(2, "nexora-passwd: invalid --p\n");
                    exit_now(2);
                }
                parallelism = (unsigned int)v;
            } else if (password == NULL) {
                password = argv[i];
            } else {
                nx_puts_fd(2, "nexora-passwd: unexpected argument\n");
                exit_now(2);
            }
        }
        if (password == NULL || password[0] == '\0') {
            nx_puts_fd(2, "nexora-passwd: missing password\n");
            exit_now(2);
        }
        if (!salt_fixed && fill_random(salt, salt_len) != 0) {
            nx_puts_fd(2, "nexora-passwd: getrandom failed\n");
            exit_now(1);
        }
        if (nx_argon2id_hash(password, salt, salt_len, m_kib, t_cost,
                             parallelism, phc, sizeof(phc)) != 0) {
            nx_puts_fd(2, "nexora-passwd: argon2id failed\n");
            exit_now(1);
        }
        nx_puts_fd(1, phc);
        nx_puts_fd(1, "\n");
        exit_now(0);
    }

    if (argc == 4 && nx_strcmp(argv[1], "verify") == 0) {
        int ok = nx_argon2id_verify(argv[2], argv[3]);

        nx_puts_fd(1, ok ? "NEXORA-AUTH: verify ok\n": "NEXORA-AUTH: verify failed\n");
        exit_now(ok ? 0 : 1);
    }

    nx_puts_fd(2, "usage: nexora-passwd hash [--salt HEX] [--m KIB] [--t N] [--p N] <password>\n"
                  "       nexora-passwd verify <phc> <password>\n");
    exit_now(2);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call nexora_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
