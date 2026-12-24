/*
 * NEXORA OS - Argon2id authentication helper (Phase 3)
 *
 * Thin freestanding wrapper around the pinned PHC Argon2 reference
 * implementation (third_party/argon2.lock). NEXORA does not implement any
 * cryptographic primitive itself: the reference library performs Argon2id,
 * and NEXORA only formats/parses the standard PHC string and compares the
 * resulting tag in constant time.
 *
 * Default cost for low-end targets: m=16384 KiB (16 MiB), t=2, p=1,
 * 16-byte salt, 32-byte tag.
 */

#ifndef NEXORA_ARGON2_H
#define NEXORA_ARGON2_H

#include "nexora_user.h"
#include <argon2.h>

#define NX_ARGON2_DEFAULT_M_KIB 16384U
#define NX_ARGON2_DEFAULT_T 2U
#define NX_ARGON2_DEFAULT_P 1U
#define NX_ARGON2_SALT_LEN 16U
#define NX_ARGON2_HASH_LEN 32U

#define NX_ARGON2_PHC_MAX 256

static int nx_argon2_alloc(uint8_t **memory, size_t bytes)
{
    long ret = nx_mmap_anon(bytes);

    if (ret < 0 && ret > -4096)
        return -1;
    *memory = (uint8_t *)ret;
    return 0;
}

static void nx_argon2_free(uint8_t *memory, size_t bytes)
{
    (void)nx_munmap(memory, bytes);
}

static int nx_argon2id_raw(const char *password, nx_ulong password_len,
                           const unsigned char *salt, nx_ulong salt_len,
                           unsigned int m_kib, unsigned int t_cost,
                           unsigned int parallelism,
                           unsigned char *out, nx_ulong out_len)
{
    argon2_context ctx;

    if (out_len < 4)
        return -1;
    (void)memset(&ctx, 0, sizeof(ctx));
    ctx.out = out;
    ctx.outlen = (uint32_t)out_len;
    ctx.pwd = (uint8_t *)(nx_ulong)password;
    ctx.pwdlen = (uint32_t)password_len;
    ctx.salt = (uint8_t *)(nx_ulong)salt;
    ctx.saltlen = (uint32_t)salt_len;
    ctx.t_cost = t_cost;
    ctx.m_cost = m_kib;
    ctx.lanes = parallelism;
    ctx.threads = parallelism;
    ctx.version = ARGON2_VERSION_13;
    ctx.allocate_cbk = nx_argon2_alloc;
    ctx.free_cbk = nx_argon2_free;
    ctx.flags = ARGON2_DEFAULT_FLAGS;
    return argon2_ctx(&ctx, Argon2_id) == ARGON2_OK ? 0 : -1;
}

/* Standard PHC base64 without padding. */
static nx_ulong nx_b64_encode(char *dst, nx_ulong cap, const unsigned char *src,
                              nx_ulong len)
{
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    nx_ulong out = 0;
    nx_ulong i = 0;

    if (cap == 0)
        return 0;
    while (i < len && out + 5 <= cap) {
        unsigned int v = (unsigned int)src[i++] << 16;
        int bytes = 1;

        if (i < len) {
            v |= (unsigned int)src[i++] << 8;
            bytes = 2;
        }
        if (i < len) {
            v |= src[i++];
            bytes = 3;
        }
        dst[out++] = alphabet[(v >> 18) & 63];
        dst[out++] = alphabet[(v >> 12) & 63];
        if (bytes >= 2)
            dst[out++] = alphabet[(v >> 6) & 63];
        if (bytes == 3)
            dst[out++] = alphabet[v & 63];
    }
    dst[out] = '\0';
    return out;
}

static int nx_b64_value(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    if (c == '+')
        return 62;
    if (c == '/')
        return 63;
    return -1;
}

static int nx_b64_decode(unsigned char *dst, nx_ulong cap, const char *src,
                         nx_ulong *out_len)
{
    nx_ulong len = 0;
    nx_ulong out = 0;
    nx_ulong i = 0;

    while (src[len] != '\0' && src[len] != '$')
        len++;
    while (len > 0 && src[len - 1] == '=')
        len--;
    if (len == 0 || (len % 4) == 1)
        return -1;
    while (i < len) {
        nx_ulong remain = len - i;
        int a, b, c = -1, d = -1;
        unsigned int v;

        if (remain < 2)
            return -1;
        a = nx_b64_value(src[i]);
        b = nx_b64_value(src[i + 1]);
        if (a < 0 || b < 0)
            return -1;
        if (remain >= 3) {
            c = nx_b64_value(src[i + 2]);
            if (c < 0)
                return -1;
        }
        if (remain >= 4) {
            d = nx_b64_value(src[i + 3]);
            if (d < 0)
                return -1;
        }
        v = ((unsigned int)a << 18) | ((unsigned int)b << 12);
        if (c >= 0)
            v |= (unsigned int)c << 6;
        if (d >= 0)
            v |= (unsigned int)d;
        if (out >= cap)
            return -1;
        dst[out++] = (unsigned char)(v >> 16);
        if (remain >= 3) {
            if (out >= cap)
                return -1;
            dst[out++] = (unsigned char)(v >> 8);
        }
        if (remain >= 4) {
            if (out >= cap)
                return -1;
            dst[out++] = (unsigned char)v;
        }
        i += 4;
    }
    *out_len = out;
    return 0;
}

static int nx_argon2id_encode(char *dst, nx_ulong cap, unsigned int m_kib,
                              unsigned int t_cost, unsigned int parallelism,
                              const unsigned char *salt, nx_ulong salt_len,
                              const unsigned char *hash, nx_ulong hash_len)
{
    char salt_b64[64];
    char hash_b64[96];
    nx_ulong pos = 0;
    nx_ulong n;

    n = nx_b64_encode(salt_b64, sizeof(salt_b64), salt, salt_len);
    while (n > 0 && salt_b64[n - 1] == '=')
        salt_b64[--n] = '\0';
    n = nx_b64_encode(hash_b64, sizeof(hash_b64), hash, hash_len);
    while (n > 0 && hash_b64[n - 1] == '=')
        hash_b64[--n] = '\0';

    nx_append(dst, cap, &pos, "$argon2id$v=19$m=");
    nx_append_ulong(dst, cap, &pos, m_kib);
    nx_append(dst, cap, &pos, ",t=");
    nx_append_ulong(dst, cap, &pos, t_cost);
    nx_append(dst, cap, &pos, ",p=");
    nx_append_ulong(dst, cap, &pos, parallelism);
    nx_append(dst, cap, &pos, "$");
    nx_append(dst, cap, &pos, salt_b64);
    nx_append(dst, cap, &pos, "$");
    nx_append(dst, cap, &pos, hash_b64);
    return pos < cap ? 0 : -1;
}

static int __attribute__((unused))
nx_argon2id_hash(const char *password, const unsigned char *salt,
                            nx_ulong salt_len, unsigned int m_kib,
                            unsigned int t_cost, unsigned int parallelism,
                            char *phc, nx_ulong phc_cap)
{
    unsigned char hash[NX_ARGON2_HASH_LEN];

    if (nx_argon2id_raw(password, nx_strlen(password), salt, salt_len,
                        m_kib, t_cost, parallelism, hash, sizeof(hash)) != 0)
        return -1;
    if (nx_argon2id_encode(phc, phc_cap, m_kib, t_cost, parallelism,
                           salt, salt_len, hash, sizeof(hash)) != 0)
        return -1;
    return 0;
}

static int nx_parse_u32_until(const char **cursor, char end, unsigned int *out)
{
    const char *p = *cursor;
    unsigned long value = 0;
    int digits = 0;

    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (unsigned long)(*p - '0');
        digits++;
        if (value > 1000000UL)
            return -1;
        p++;
    }
    if (digits == 0 || *p != end)
        return -1;
    *out = (unsigned int)value;
    *cursor = p + 1;
    return 0;
}

/* Verify a standard PHC Argon2id string against a password. 1 = match. */
static int nx_argon2id_verify(const char *phc, const char *password)
{
    const char *p;
    unsigned int version = 0, m_kib = 0, t_cost = 0, parallelism = 0;
    char salt_b64[64];
    char hash_b64[96];
    unsigned char salt[64];
    unsigned char expected[64];
    unsigned char actual[64];
    nx_ulong salt_len = 0, hash_len = 0;
    nx_ulong n;
    unsigned char diff = 0;
    nx_ulong i;

    if (phc == NULL || password == NULL)
        return 0;
    if (nx_strncmp(phc, "$argon2id$v=", 12) != 0)
        return 0;
    p = phc + 12;
    if (nx_parse_u32_until(&p, '$', &version) != 0 || version != 19)
        return 0;
    if (nx_strncmp(p, "m=", 2) != 0)
        return 0;
    p += 2;
    if (nx_parse_u32_until(&p, ',', &m_kib) != 0 || m_kib < 8 || m_kib > 65536)
        return 0;
    if (nx_strncmp(p, "t=", 2) != 0)
        return 0;
    p += 2;
    if (nx_parse_u32_until(&p, ',', &t_cost) != 0 || t_cost < 1 || t_cost > 16)
        return 0;
    if (nx_strncmp(p, "p=", 2) != 0)
        return 0;
    p += 2;
    if (nx_parse_u32_until(&p, '$', &parallelism) != 0 ||
        parallelism < 1 || parallelism > 8)
        return 0;

    n = 0;
    while (p[n] != '\0' && p[n] != '$' && n + 1 < sizeof(salt_b64)) {
        salt_b64[n] = p[n];
        n++;
    }
    if (p[n] != '$' || n == 0)
        return 0;
    salt_b64[n] = '\0';
    p += n + 1;

    n = nx_strlcpy(hash_b64, p, sizeof(hash_b64));
    if (n == 0 || n >= sizeof(hash_b64) || hash_b64[n - 1] == '$')
        return 0;
    if (nx_b64_decode(salt, sizeof(salt), salt_b64, &salt_len) != 0 ||
        nx_b64_decode(expected, sizeof(expected), hash_b64, &hash_len) != 0)
        return 0;
    if (salt_len < 8 || hash_len < 16 || hash_len > sizeof(actual))
        return 0;

    if (nx_argon2id_raw(password, nx_strlen(password), salt, salt_len,
                        m_kib, t_cost, parallelism, actual, hash_len) != 0)
        return 0;
    for (i = 0; i < hash_len; i++)
        diff |= (unsigned char)(actual[i] ^ expected[i]);
    return diff == 0;
}

#endif /* NEXORA_ARGON2_H */
