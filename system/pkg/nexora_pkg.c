/*
 * NEXORA OS - nexora-pkg (Phase 3)
 *
 * Freestanding package manager for the NEXORA .nxp package format.
 *
 * Format (all integers big-endian, deterministic/reproducible):
 *   header (60 bytes):
 *     0  magic[8]        "NXPKG1\n\0"
 *     8  name_len  u16
 *     10 version_len u16
 *     12 arch_len  u16
 *     14 reserved  u16 (0)
 *     16 file_count u32
 *     20 payload_len u64
 *     28 payload_digest[32]  BLAKE2b-256 of payload
 *   followed by name, version, arch bytes
 *   payload: file_count entries sorted by path:
 *     path_len u16, mode u16, data_len u64, path bytes, data bytes
 *
 * Integrity uses BLAKE2b-256 from the pinned PHC Argon2 reference source
 * (the same vetted upstream tree that provides Argon2id), not custom crypto.
 * Package signing and signed atomic updates are Phase 4 deliverables.
 *
 * Usage:
 *   nexora-pkg verify <file.nxp>
 *   nexora-pkg install <file.nxp>   (root only; extracts to /usr, /etc/nexora)
 *   nexora-pkg list
 */

#include "nexora_user.h"
#include <blake2.h>

#define PKG_MAGIC "NXPKG1\n\0"
#define PKG_MAGIC_LEN 8UL
#define PKG_HEADER_LEN 60UL
#define PKG_MAX_SIZE (16UL * 1024UL * 1024UL)
#define PKG_DB "/var/lib/nexora/packages.db"

struct nx_pkg_view {
    const unsigned char *data;
    nx_ulong size;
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
 * this wipe helper, which normally lives in Argon2's core.o. nexora-pkg
 * links only BLAKE2b, so it provides the same volatile wipe here.
 */
void clear_internal_memory(void *v, size_t n)
{
    volatile unsigned char *p = (volatile unsigned char *)v;

    if (p == NULL)
        return;
    while (n-- > 0)
        *p++ = 0;
}

__attribute__((noreturn)) static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static unsigned int be16(const unsigned char *p)
{
    return ((unsigned int)p[0] << 8) | (unsigned int)p[1];
}

static unsigned long be32(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

static unsigned long long be64(const unsigned char *p)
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

static int read_whole_file(const char *path, unsigned char **data_out,
                           nx_ulong *size_out)
{
    long fd = nx_syscall3(NX_SYS_open, (long)path,
                          NX_O_RDONLY | NX_O_CLOEXEC, 0);
    long size;
    long map;
    nx_ulong done = 0;

    if (fd < 0)
        return -1;
    size = nx_syscall3(NX_SYS_lseek, fd, 0, 2);
    if (size <= 0 || (unsigned long)size > PKG_MAX_SIZE ||
        nx_syscall3(NX_SYS_lseek, fd, 0, 0) != 0) {
        nx_close((int)fd);
        return -1;
    }
    map = nx_mmap_anon((nx_ulong)size);
    if (map < 0 && map > -4096) {
        nx_close((int)fd);
        return -1;
    }
    while (done < (nx_ulong)size) {
        long r = nx_syscall3(NX_SYS_read, fd, map + (long)done,
                             (long)((nx_ulong)size - done));

        if (r == -NX_EINTR)
            continue;
        if (r <= 0) {
            (void)nx_munmap((void *)map, (nx_ulong)size);
            nx_close((int)fd);
            return -1;
        }
        done += (nx_ulong)r;
    }
    nx_close((int)fd);
    *data_out = (unsigned char *)map;
    *size_out = (nx_ulong)size;
    return 0;
}

static int parse_package(const char *path, struct nx_pkg_view *view)
{
    unsigned char *data = NULL;
    nx_ulong size = 0;
    unsigned int name_len;
    unsigned int version_len;
    unsigned int arch_len;
    unsigned long long payload_len;
    nx_ulong meta_end;
    unsigned char actual[32];

    (void)memset(view, 0, sizeof(*view));
    if (read_whole_file(path, &data, &size) != 0)
        return -1;
    view->data = data;
    view->size = size;

    if (size < PKG_HEADER_LEN ||
        memcmp(data, PKG_MAGIC, PKG_MAGIC_LEN) != 0)
        return -1;
    name_len = be16(data + 8);
    version_len = be16(data + 10);
    arch_len = be16(data + 12);
    view->file_count = (unsigned int)be32(data + 16);
    payload_len = be64(data + 20);
    (void)memcpy(view->digest, data + 28, 32);

    if (name_len == 0 || name_len >= sizeof(view->name) ||
        version_len == 0 || version_len >= sizeof(view->version) ||
        arch_len == 0 || arch_len >= sizeof(view->arch) ||
        view->file_count == 0 || view->file_count > 256 ||
        payload_len < 12ULL * view->file_count ||
        payload_len > (unsigned long long)size)
        return -1;

    meta_end = PKG_HEADER_LEN + name_len + version_len + arch_len;
    if (meta_end > size || (unsigned long long)payload_len != size - meta_end)
        return -1;

    (void)memcpy(view->name, data + PKG_HEADER_LEN, name_len);
    view->name[name_len] = '\0';
    (void)memcpy(view->version, data + PKG_HEADER_LEN + name_len, version_len);
    view->version[version_len] = '\0';
    (void)memcpy(view->arch, data + PKG_HEADER_LEN + name_len + version_len,
                 arch_len);
    view->arch[arch_len] = '\0';

    view->payload = data + meta_end;
    view->payload_len = (nx_ulong)payload_len;

    if (blake2b(actual, 32, view->payload, view->payload_len, NULL, 0) != 0)
        return -1;
    if (memcmp(actual, view->digest, 32) != 0)
        return -1;
    return 0;
}

static int path_is_safe(const char *path)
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

static int pkg_verify_only(const char *path)
{
    struct nx_pkg_view view;
    int parsed = parse_package(path, &view);

    if (parsed != 0) {
        nx_puts_fd(1, "NEXORA-PKG: verify failed path=");
        nx_puts_fd(1, path);
        nx_puts_fd(1, "\n");
        if (view.data != NULL)
            (void)nx_munmap((void *)view.data, view.size);
        return 1;
    }
    nx_puts_fd(1, "NEXORA-PKG: verify ok name=");
    nx_puts_fd(1, view.name);
    nx_puts_fd(1, " version=");
    nx_puts_fd(1, view.version);
    nx_puts_fd(1, " arch=");
    nx_puts_fd(1, view.arch);
    nx_puts_fd(1, " files=");
    nx_put_ulong_fd(1, (unsigned long)view.file_count);
    nx_puts_fd(1, " digest=");
    put_hex(view.digest, 32);
    nx_puts_fd(1, "\n");
    (void)nx_munmap((void *)view.data, view.size);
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
    struct nx_pkg_view view;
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
    if (parse_package(path, &view) != 0) {
        nx_puts_fd(1, "NEXORA-PKG: install failed path=");
        nx_puts_fd(1, path);
        nx_puts_fd(1, " reason=invalid-or-digest-mismatch\n");
        if (view.data != NULL)
            (void)nx_munmap((void *)view.data, view.size);
        return 1;
    }

    nx_puts_fd(1, "NEXORA-PKG: verify ok name=");
    nx_puts_fd(1, view.name);
    nx_puts_fd(1, " version=");
    nx_puts_fd(1, view.version);
    nx_puts_fd(1, " digest=");
    put_hex(view.digest, 32);
    nx_puts_fd(1, "\n");

    db_len = nx_read_file(PKG_DB, db, sizeof(db));
    if (db_len == sizeof(db) - 1)
        db_len = 0;
    if (db_has_package(db, db_len, view.name, view.version)) {
        nx_puts_fd(1, "NEXORA-PKG: already installed name=");
        nx_puts_fd(1, view.name);
        nx_puts_fd(1, " version=");
        nx_puts_fd(1, view.version);
        nx_puts_fd(1, "\n");
        (void)nx_munmap((void *)view.data, view.size);
        return 0;
    }

    for (i = 0; i < view.file_count; i++) {
        unsigned int path_len;
        unsigned int mode;
        unsigned long long data_len;
        char file_path[256];
        char dir[256];
        const unsigned char *fdata;
        nx_ulong dlen;
        int slash = -1;

        if (view.payload_len - off < 12)
            goto corrupt;
        path_len = be16(view.payload + off);
        mode = be16(view.payload + off + 2);
        data_len = be64(view.payload + off + 4);
        off += 12;
        if (path_len == 0 || path_len >= sizeof(file_path) ||
            data_len > view.payload_len - off)
            goto corrupt;
        (void)memcpy(file_path, view.payload + off, path_len);
        file_path[path_len] = '\0';
        off += path_len;
        fdata = view.payload + off;
        dlen = (nx_ulong)data_len;
        off += dlen;
        if (!path_is_safe(file_path)) {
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
    nx_append(newline, sizeof(newline), &newline_len, view.name);
    nx_append(newline, sizeof(newline), &newline_len, " ");
    nx_append(newline, sizeof(newline), &newline_len, view.version);
    nx_append(newline, sizeof(newline), &newline_len, " ");
    {
        static const char hex[] = "0123456789abcdef";
        char pair[2];

        pair[1] = '\0';
        for (j = 0; j < 32; j++) {
            pair[0] = hex[(view.digest[j] >> 4) & 0xf];
            nx_append(newline, sizeof(newline), &newline_len, pair);
            pair[0] = hex[view.digest[j] & 0xf];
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
    nx_puts_fd(1, view.name);
    nx_puts_fd(1, " version=");
    nx_puts_fd(1, view.version);
    nx_puts_fd(1, " files=");
    nx_put_ulong_fd(1, (unsigned long)view.file_count);
    nx_puts_fd(1, "\n");
    (void)nx_munmap((void *)view.data, view.size);
    return 0;

corrupt:
    pkg_error("corrupt package payload", path);
fail:
    (void)nx_munmap((void *)view.data, view.size);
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
