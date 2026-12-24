/*
 * NEXORA OS - nexora-pkg (Phase 4)
 *
 * Freestanding package manager for signed NEXORA .nxp packages.
 *
 * NXPKG2 container (all integers big-endian, deterministic/reproducible):
 *   64 bytes  Ed25519 signature (RFC 8032) covering the body
 *   body:
 *     60-byte header:
 *       0  magic[8]        "NXPKG2\n\0"
 *       8  name_len  u16, version_len u16, arch_len u16, reserved u16 (0)
 *       16 file_count u32
 *       20 payload_len u64
 *       28 payload_digest[32]  BLAKE2b-256 of payload
 *     name, version, arch bytes
 *     payload: file_count entries sorted by path:
 *       path_len u16, mode u16, data_len u64, path bytes, data bytes
 *
 * Signature verification uses pinned TweetNaCl (public domain Ed25519),
 * payload hashing uses the pinned PHC Argon2 tree's BLAKE2b, and the
 * trusted development public key is /etc/nexora/update.pub.
 *
 * Usage:
 *   nexora-pkg verify <file.nxp>
 *   nexora-pkg install <file.nxp>   (root only; extracts to /usr, /etc/nexora)
 *   nexora-pkg list
 */

#include "nexora_pkgfmt.h"

#define PKG_PUBKEY "/etc/nexora/update.pub"
#define PKG_DB "/var/lib/nexora/packages.db"

struct nx_signed_pkg {
    unsigned char *file;
    nx_ulong file_size;
    unsigned char *body;
    nx_ulong body_size;
    struct nx_pkg_view view;
};

__attribute__((noreturn)) static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static void put_hex(const unsigned char *buf, nx_ulong len)
{
    static const char hex[] = "0123456789abcdef";
    char out[2];

    out[1] = '\0';
    for (nx_ulong i = 0; i < len; i++) {
        out[0] = hex[(buf[i] >> 4) & 0xf];
        nx_puts_fd(1, out);
        out[0] = hex[buf[i] & 0xf];
        nx_puts_fd(1, out);
    }
}

static void pkg_error(const char *what, const char *path)
{
    nx_puts_fd(1, "NEXORA-PKG: error: ");
    nx_puts_fd(1, what);
    if (path != NULL) {
        nx_puts_fd(1, ": ");
        nx_puts_fd(1, path);
    }
    nx_puts_fd(1, "\n");
}

static const char *reason_text(nx_ulong reason)
{
    switch ((int)reason) {
    case -NX_PKG_ERR_SIGNATURE: return "signature";
    case -NX_PKG_ERR_FORMAT: return "format-or-digest";
    default: return "io-or-pubkey";
    }
}

static void close_signed(struct nx_signed_pkg *sp)
{
    if (sp->file != NULL)
        (void)nx_munmap(sp->file, sp->file_size);
    if (sp->body != NULL)
        (void)nx_munmap(sp->body, sp->body_size);
    (void)memset(sp, 0, sizeof(*sp));
}

static int open_signed(const char *path, struct nx_signed_pkg *sp,
                       nx_ulong *reason)
{
    unsigned char pk[32];
    long map;
    int ret;

    (void)memset(sp, 0, sizeof(*sp));
    *reason = (nx_ulong)(-NX_PKG_ERR_IO);
    if (nx_pkg_load_pubkey(PKG_PUBKEY, pk) != 0)
        return -1;
    if (nx_read_whole_file(path, &sp->file, &sp->file_size,
                           NX_PKG_MAX_SIZE) != 0)
        return -1;
    if (sp->file_size == 0) {
        *reason = (nx_ulong)(-NX_PKG_ERR_FORMAT);
        return -1;
    }
    map = nx_mmap_anon(sp->file_size);
    if (map < 0 && map > -4096)
        return -1;
    sp->body = (unsigned char *)map;
    sp->body_size = sp->file_size;
    ret = nx_pkg_verify_signed(sp->file, sp->file_size, pk, sp->body,
                               sp->body_size, &sp->view);
    if (ret != NX_PKG_OK) {
        *reason = (nx_ulong)(-ret);
        return -1;
    }
    return 0;
}

static void print_verified(const struct nx_pkg_view *view)
{
    nx_puts_fd(1, "NEXORA-PKG: verify ok name=");
    nx_puts_fd(1, view->name);
    nx_puts_fd(1, " version=");
    nx_puts_fd(1, view->version);
    nx_puts_fd(1, " arch=");
    nx_puts_fd(1, view->arch);
    nx_puts_fd(1, " files=");
    nx_put_ulong_fd(1, (unsigned long)view->file_count);
    nx_puts_fd(1, " digest=");
    put_hex(view->digest, 32);
    nx_puts_fd(1, " signed=ed25519\n");
}

static int pkg_verify_only(const char *path)
{
    struct nx_signed_pkg sp;
    nx_ulong reason = 0;

    if (open_signed(path, &sp, &reason) != 0) {
        nx_puts_fd(1, "NEXORA-PKG: verify failed path=");
        nx_puts_fd(1, path);
        nx_puts_fd(1, " reason=");
        nx_puts_fd(1, reason_text(reason));
        nx_puts_fd(1, "\n");
        close_signed(&sp);
        return 1;
    }
    print_verified(&sp.view);
    close_signed(&sp);
    return 0;
}

static int db_has_package(const char *db, nx_ulong db_len,
                          const char *name, const char *version)
{
    nx_ulong i = 0;

    while (i < db_len) {
        nx_ulong start = i;
        nx_ulong end;
        char line[256];
        nx_ulong pos = 0;

        while (i < db_len && db[i] != '\n')
            i++;
        end = i;
        if (i < db_len)
            i++;
        if (end - start >= sizeof(line))
            continue;
        {
            nx_ulong j;

            for (j = start; j < end && pos + 1 < sizeof(line); j++)
                line[pos++] = db[j];
        }
        line[pos] = '\0';
        {
            char *tok[3];
            nx_ulong p = 0;
            int t = 0;

            while (p < pos && t < 3) {
                while (p < pos && line[p] == ' ')
                    p++;
                if (p >= pos)
                    break;
                tok[t++] = &line[p];
                while (p < pos && line[p] != ' ')
                    p++;
                if (p < pos)
                    line[p++] = '\0';
            }
            if (t >= 2 && nx_strcmp(tok[0], name) == 0 &&
                nx_strcmp(tok[1], version) == 0)
                return 1;
        }
    }
    return 0;
}

static int pkg_install(const char *path)
{
    struct nx_signed_pkg sp;
    const struct nx_pkg_view *view = &sp.view;
    nx_ulong reason = 0;
    nx_ulong off = 0;
    unsigned int i;
    nx_ulong j;
    char db[2048];
    nx_ulong db_len;
    char newline[160];
    nx_ulong newline_len = 0;

    if (nx_geteuid() != 0) {
        nx_puts_fd(1, "NEXORA-PKG: error: install requires root (uid=");
        nx_put_ulong_fd(1, (unsigned long)nx_getuid());
        nx_puts_fd(1, ")\n");
        return 1;
    }
    if (open_signed(path, &sp, &reason) != 0) {
        nx_puts_fd(1, "NEXORA-PKG: install failed path=");
        nx_puts_fd(1, path);
        nx_puts_fd(1, " reason=");
        nx_puts_fd(1, reason_text(reason));
        nx_puts_fd(1, "\n");
        close_signed(&sp);
        return 1;
    }

    nx_puts_fd(1, "NEXORA-PKG: verify ok name=");
    nx_puts_fd(1, view->name);
    nx_puts_fd(1, " version=");
    nx_puts_fd(1, view->version);
    nx_puts_fd(1, " arch=");
    nx_puts_fd(1, view->arch);
    nx_puts_fd(1, " files=");
    nx_put_ulong_fd(1, (unsigned long)view->file_count);
    nx_puts_fd(1, " digest=");
    put_hex(view->digest, 32);
    nx_puts_fd(1, " signed=ed25519\n");

    db_len = nx_read_file(PKG_DB, db, sizeof(db));
    if (db_len == sizeof(db) - 1)
        db_len = 0;
    if (db_has_package(db, db_len, view->name, view->version)) {
        nx_puts_fd(1, "NEXORA-PKG: already installed name=");
        nx_puts_fd(1, view->name);
        nx_puts_fd(1, " version=");
        nx_puts_fd(1, view->version);
        nx_puts_fd(1, "\n");
        close_signed(&sp);
        return 0;
    }

    for (i = 0; i < view->file_count; i++) {
        unsigned int path_len;
        unsigned int mode;
        unsigned long long data_len;
        char file_path[256];
        char dir[256];
        const unsigned char *fdata;
        nx_ulong dlen;
        int slash = -1;

        if (view->payload_len - off < 12)
            goto corrupt;
        path_len = nx_be16(view->payload + off);
        mode = nx_be16(view->payload + off + 2);
        data_len = nx_be64(view->payload + off + 4);
        off += 12;
        if (path_len == 0 || path_len >= sizeof(file_path) ||
            data_len > view->payload_len - off)
            goto corrupt;
        (void)memcpy(file_path, view->payload + off, path_len);
        file_path[path_len] = '\0';
        off += path_len;
        fdata = view->payload + off;
        dlen = (nx_ulong)data_len;
        off += dlen;
        if (!nx_pkg_path_is_safe(file_path)) {
            pkg_error("unsafe package path", file_path);
            goto fail;
        }
        mode &= 0777;
        if (mode == 0)
            mode = 0644;

        (void)nx_strlcpy(dir, file_path, sizeof(dir));
        for (j = 0; dir[j] != '\0'; j++) {
            if (dir[j] == '/')
                slash = (int)j;
        }
        if (slash > 0) {
            dir[slash] = '\0';
            if (nx_mkdir_p(dir) != 0) {
                pkg_error("cannot create directory", dir);
                goto fail;
            }
        }
        if (nx_write_file_atomic(file_path, (const char *)fdata, dlen,
                                 (int)mode) != 0) {
            pkg_error("cannot write file", file_path);
            goto fail;
        }
        nx_puts_fd(1, "NEXORA-PKG: extracted ");
        nx_puts_fd(1, file_path);
        nx_puts_fd(1, "\n");
    }

    if (db_len > 0 && db[db_len - 1] != '\n') {
        if (db_len + 1 < sizeof(db))
            db[db_len++] = '\n';
    }
    nx_append(newline, sizeof(newline), &newline_len, view->name);
    nx_append(newline, sizeof(newline), &newline_len, " ");
    nx_append(newline, sizeof(newline), &newline_len, view->version);
    nx_append(newline, sizeof(newline), &newline_len, " ");
    {
        static const char hex[] = "0123456789abcdef";
        char pair[2];

        pair[1] = '\0';
        for (j = 0; j < 32; j++) {
            pair[0] = hex[(view->digest[j] >> 4) & 0xf];
            nx_append(newline, sizeof(newline), &newline_len, pair);
            pair[0] = hex[view->digest[j] & 0xf];
            nx_append(newline, sizeof(newline), &newline_len, pair);
        }
    }
    nx_append(newline, sizeof(newline), &newline_len, "\n");
    if (db_len + newline_len >= sizeof(db)) {
        pkg_error("package database full", PKG_DB);
        goto fail;
    }
    (void)memcpy(db + db_len, newline, newline_len);
    db_len += newline_len;
    if (nx_write_file_atomic(PKG_DB, db, db_len, 0644) != 0) {
        pkg_error("cannot update package database", PKG_DB);
        goto fail;
    }

    nx_puts_fd(1, "NEXORA-PKG: installed name=");
    nx_puts_fd(1, view->name);
    nx_puts_fd(1, " version=");
    nx_puts_fd(1, view->version);
    nx_puts_fd(1, " files=");
    nx_put_ulong_fd(1, (unsigned long)view->file_count);
    nx_puts_fd(1, "\n");
    close_signed(&sp);
    return 0;

corrupt:
    pkg_error("corrupt package payload", path);
fail:
    close_signed(&sp);
    return 1;
}

static int pkg_list(void)
{
    char db[2048];
    nx_ulong len = nx_read_file(PKG_DB, db, sizeof(db));
    nx_ulong i = 0;
    int count = 0;

    while (i < len) {
        nx_ulong start = i;
        nx_ulong end;
        char line[256];
        nx_ulong pos = 0;
        char *tok[3];
        nx_ulong p;
        int t = 0;

        while (i < len && db[i] != '\n')
            i++;
        end = i;
        if (i < len)
            i++;
        if (end == start)
            continue;
        while (start < end && pos + 1 < sizeof(line))
            line[pos++] = db[start++];
        line[pos] = '\0';
        p = 0;
        while (p < pos && t < 3) {
            while (p < pos && line[p] == ' ')
                p++;
            if (p >= pos)
                break;
            tok[t++] = &line[p];
            while (p < pos && line[p] != ' ')
                p++;
            if (p < pos)
                line[p++] = '\0';
        }
        if (t >= 2) {
            nx_puts_fd(1, "NEXORA-PKG: installed name=");
            nx_puts_fd(1, tok[0]);
            nx_puts_fd(1, " version=");
            nx_puts_fd(1, tok[1]);
            if (t >= 3) {
                nx_puts_fd(1, " digest=");
                nx_puts_fd(1, tok[2]);
            }
            nx_puts_fd(1, "\n");
            count++;
        }
    }
    if (count == 0)
        nx_puts_fd(1, "NEXORA-PKG: no packages installed\n");
    return 0;
}

__attribute__((used, noreturn)) void pkg_main(long argc, char **argv)
{
    if (argc == 3 && nx_strcmp(argv[1], "verify") == 0)
        exit_now(pkg_verify_only(argv[2]));
    if (argc == 3 && nx_strcmp(argv[1], "install") == 0)
        exit_now(pkg_install(argv[2]));
    if (argc == 2 && nx_strcmp(argv[1], "list") == 0)
        exit_now(pkg_list());

    nx_puts_fd(2,
        "usage: nexora-pkg verify <file.nxp>\n"
        "       nexora-pkg install <file.nxp>\n"
        "       nexora-pkg list\n");
    exit_now(2);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call pkg_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
