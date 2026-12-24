/*
 * NEXORA OS - shared signed-package format helpers (Phase 4)
 *
 * Freestanding helpers for the NXPKG2 signed package container, shared by
 * nexora-pkg and nexora-update. Included by exactly one translation unit per
 * binary (nexora_user.h defines the shared mem/string helpers).
 *
 * Container layout (all integers big-endian, deterministic):
 *   64 bytes  Ed25519 signature (RFC 8032) over everything after it
 *   body:
 *     60-byte header:
 *       0  magic[8] "NXPKG2\n\0"
 *       8  name_len u16, version_len u16, arch_len u16, reserved u16 (0)
 *       16 file_count u32
 *       20 payload_len u64
 *       28 payload_digest[32] BLAKE2b-256 of payload
 *     name, version, arch bytes
 *     payload: file_count entries sorted by path:
 *       path_len u16, mode u16, data_len u64, path bytes, data bytes
 *
 * Signature verification uses the pinned TweetNaCl reference implementation
 * (public domain) and payload hashing uses the pinned PHC Argon2 tree's
 * BLAKE2b; NEXORA implements no cryptography of its own.
 */

#ifndef NEXORA_PKGFMT_H
#define NEXORA_PKGFMT_H

#include "nexora_user.h"
#include <blake2.h>
#include <tweetnacl.h>

#define NX_PKG_SIG_LEN 64UL
#define NX_PKG_MAGIC "NXPKG2\n\0"
#define NX_PKG_MAGIC_LEN 8UL
#define NX_PKG_HEADER_LEN 60UL
#define NX_PKG_MAX_SIZE (32UL * 1024UL * 1024UL)

#define NX_PKG_OK 0
#define NX_PKG_ERR_IO (-1)
#define NX_PKG_ERR_SIGNATURE (-3)
#define NX_PKG_ERR_FORMAT (-4)

struct nx_pkg_view {
    const unsigned char *body;
    nx_ulong body_size;
    char name[64];
    char version[32];
    char arch[32];
    const unsigned char *payload;
    nx_ulong payload_len;
    unsigned int file_count;
    unsigned char digest[32];
};

/*
 * Upstream blake2b.o (compiled from the pinned PHC Argon2 tree) references
 * this wipe helper, which normally lives in Argon2's core.o. Binaries that
 * link only BLAKE2b provide the same volatile wipe here.
 */
void clear_internal_memory(void *v, size_t n)
{
    volatile unsigned char *p = (volatile unsigned char *)v;

    if (p == NULL)
        return;
    while (n-- > 0)
        *p++ = 0;
}

static inline unsigned int nx_be16(const unsigned char *p)
{
    return ((unsigned int)p[0] << 8) | (unsigned int)p[1];
}

static inline unsigned long nx_be32(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

static inline unsigned long long nx_be64(const unsigned char *p)
{
    return ((unsigned long long)p[0] << 56) |
           ((unsigned long long)p[1] << 48) |
           ((unsigned long long)p[2] << 40) |
           ((unsigned long long)p[3] << 32) |
           ((unsigned long long)p[4] << 24) |
           ((unsigned long long)p[5] << 16) |
           ((unsigned long long)p[6] << 8) |
           (unsigned long long)p[7];
}

static inline int nx_hexval(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* Load the raw 32-byte Ed25519 public key stored as 64 hex chars. */
static inline int nx_pkg_load_pubkey(const char *path, unsigned char pk[32])
{
    char buf[96];
    nx_ulong len = nx_read_file(path, buf, sizeof(buf));
    int i;

    if (len < 64)
        return -1;
    for (i = 0; i < 32; i++) {
        int hi = nx_hexval(buf[i * 2]);
        int lo = nx_hexval(buf[i * 2 + 1]);

        if (hi < 0 || lo < 0)
            return -1;
        pk[i] = (unsigned char)((hi << 4) | lo);
    }
    return 0;
}

/* Read a whole file into an anonymous mapping (max bytes). */
static inline int nx_read_whole_file(const char *path, unsigned char **data,
                                     nx_ulong *size, nx_ulong max)
{
    long fd;
    long end;
    long map;
    nx_ulong total;
    nx_ulong done = 0;

    *data = NULL;
    *size = 0;
    fd = nx_syscall3(NX_SYS_open, (long)path, NX_O_RDONLY | NX_O_CLOEXEC, 0);
    if (fd < 0)
        return -1;
    end = nx_syscall3(NX_SYS_lseek, fd, 0, 2);
    if (end < 0 || (unsigned long)end > max ||
        nx_syscall3(NX_SYS_lseek, fd, 0, 0) != 0) {
        nx_close((int)fd);
        return -1;
    }
    total = (nx_ulong)end;
    if (total == 0) {
        nx_close((int)fd);
        return 0;
    }
    map = nx_mmap_anon(total);
    if (map < 0 && map > -4096) {
        nx_close((int)fd);
        return -1;
    }
    while (done < total) {
        long r = nx_syscall3(NX_SYS_read, fd, map + (long)done,
                             (long)(total - done));

        if (r == -NX_EINTR)
            continue;
        if (r <= 0) {
            (void)nx_munmap((void *)map, total);
            nx_close((int)fd);
            return -1;
        }
        done += (nx_ulong)r;
    }
    nx_close((int)fd);
    *data = (unsigned char *)map;
    *size = total;
    return 0;
}

static inline int nx_pkg_path_is_safe(const char *path)
{
    nx_ulong len = nx_strlen(path);
    nx_ulong i;
    int allowed = 0;

    if (len < 6 || path[0] != '/')
        return 0;
    if (nx_startswith(path, "/usr/") || nx_startswith(path, "/etc/nexora/"))
        allowed = 1;
    if (!allowed)
        return 0;
    for (i = 0; i < len; i++) {
        if (path[i] < 0x20 || path[i] == 0x7f || path[i] == '\\')
            return 0;
        if (path[i] == '.' && i + 1 < len && path[i + 1] == '.' &&
            (i == 0 || path[i - 1] == '/') &&
            (i + 2 == len || path[i + 2] == '/'))
            return 0;
    }
    return 1;
}

/*
 * Parse and digest-check an unsigned NXPKG2 body. On success view points
 * into body; on failure returns NX_PKG_ERR_FORMAT.
 */
static inline int nx_pkg_parse_body(const unsigned char *body, nx_ulong size,
                                    struct nx_pkg_view *view)
{
    unsigned int name_len;
    unsigned int version_len;
    unsigned int arch_len;
    unsigned long long payload_len;
    nx_ulong meta_end;
    unsigned char actual[32];

    (void)memset(view, 0, sizeof(*view));
    view->body = body;
    view->body_size = size;
    if (size < NX_PKG_HEADER_LEN ||
        memcmp(body, NX_PKG_MAGIC, NX_PKG_MAGIC_LEN) != 0)
        return NX_PKG_ERR_FORMAT;

    name_len = nx_be16(body + 8);
    version_len = nx_be16(body + 10);
    arch_len = nx_be16(body + 12);
    view->file_count = (unsigned int)nx_be32(body + 16);
    payload_len = nx_be64(body + 20);
    (void)memcpy(view->digest, body + 28, 32);

    if (name_len == 0 || name_len >= sizeof(view->name) ||
        version_len == 0 || version_len >= sizeof(view->version) ||
        arch_len == 0 || arch_len >= sizeof(view->arch) ||
        view->file_count == 0 || view->file_count > 256 ||
        payload_len < 12ULL * view->file_count ||
        payload_len > (unsigned long long)size)
        return NX_PKG_ERR_FORMAT;

    meta_end = NX_PKG_HEADER_LEN + name_len + version_len + arch_len;
    if (meta_end > size ||
        payload_len != (unsigned long long)(size - meta_end))
        return NX_PKG_ERR_FORMAT;

    (void)memcpy(view->name, body + NX_PKG_HEADER_LEN, name_len);
    view->name[name_len] = '\0';
    (void)memcpy(view->version, body + NX_PKG_HEADER_LEN + name_len,
                 version_len);
    view->version[version_len] = '\0';
    (void)memcpy(view->arch, body + NX_PKG_HEADER_LEN + name_len + version_len,
                 arch_len);
    view->arch[arch_len] = '\0';

    view->payload = body + meta_end;
    view->payload_len = (nx_ulong)payload_len;

    if (blake2b(actual, 32, view->payload, view->payload_len, NULL, 0) != 0)
        return NX_PKG_ERR_FORMAT;
    if (memcmp(actual, view->digest, 32) != 0)
        return NX_PKG_ERR_FORMAT;
    return NX_PKG_OK;
}

/*
 * Verify a signed package blob (64-byte signature || body) with Ed25519.
 * body_out must hold at least blob_size bytes (message is blob_size - 64).
 * Returns NX_PKG_OK, NX_PKG_ERR_SIGNATURE or NX_PKG_ERR_FORMAT.
 */
static inline int nx_pkg_verify_signed(const unsigned char *blob,
                                       nx_ulong blob_size,
                                       const unsigned char pk[32],
                                       unsigned char *body_out,
                                       nx_ulong body_cap,
                                       struct nx_pkg_view *view)
{
    unsigned long long mlen = 0;

    if (blob_size <= NX_PKG_SIG_LEN || body_cap < blob_size)
        return NX_PKG_ERR_SIGNATURE;
    if (crypto_sign_open(body_out, &mlen, blob,
                         (unsigned long long)blob_size, pk) != 0)
        return NX_PKG_ERR_SIGNATURE;
    if (mlen != (unsigned long long)(blob_size - NX_PKG_SIG_LEN))
        return NX_PKG_ERR_SIGNATURE;
    return nx_pkg_parse_body(body_out, (nx_ulong)mlen, view);
}

#endif /* NEXORA_PKGFMT_H */
