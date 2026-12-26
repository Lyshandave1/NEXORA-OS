/*
 * NEXORA OS - nexora-update (Phase 4)
 *
 * Freestanding signed atomic update tool. Verifies signed NXUPD1 update
 * bundles and embedded signed NXPKG2 packages against the root-owned
 * Ed25519 development public key (/etc/nexora/update.pub), then applies all
 * files as one all-or-nothing transaction with a rollback journal.
 *
 * NXUPD1 layout (big-endian, deterministic):
 *   64 bytes  Ed25519 signature covering the body
 *   body:
 *     magic[8] "NXUPD1\n\0"
 *     u16 version_len, u16 reserved(0), u32 package_count
 *     version bytes
 *     package_count entries sorted by file name:
 *       u32 name_len, u64 nxp_len, name bytes, signed NXPKG2 bytes
 *
 * Apply backs up every target into /var/lib/nexora/updates/txn before any
 * modification, atomically writes each file (temp + rename), updates the
 * package database and records the active version. Any error rolls the
 * transaction back. `rollback` restores the previous state; a transaction
 * remains pending until explicitly rolled back.
 *
 * Usage:
 *   nexora-update apply <file.nxu>     (root only)
 *   nexora-update rollback             (root only)
 *   nexora-update status
 */

#include "nexora_user.h"
#include "nexora_pkgfmt.h"

#define UPD_PUBKEY "/etc/nexora/update.pub"
#define UPD_STATE "/var/lib/nexora/updates/state"
#define UPD_TXN_DIR "/var/lib/nexora/updates/txn"
#define UPD_BACKUP_DIR "/var/lib/nexora/updates/txn/backups"
#define UPD_JOURNAL "/var/lib/nexora/updates/txn/journal"
#define PKG_DB "/var/lib/nexora/packages.db"
#define PKG_STORE "/var/lib/nexora/packages/"

#define UPD_MAGIC "NXUPD1\n\0"
#define UPD_MAGIC_LEN 8UL
#define UPD_MAX_SIZE (32UL * 1024UL * 1024UL)
#define UPD_MAX_PACKAGES 16
#define UPD_MAX_ACTIONS 160
#define UPD_MAX_PATH 256
#define UPD_MAX_JOURNAL 262144UL
#define UPD_MAX_DB 65536UL

#define NX_SYS_fstat 5

struct upd_stat {
    unsigned long st_dev;
    unsigned long st_ino;
    unsigned long st_nlink;
    unsigned int st_mode;
    unsigned int st_uid;
    unsigned int st_gid;
    unsigned int pad0;
    unsigned long st_rdev;
    long st_size;
    long st_blksize;
    long st_blocks;
    long st_atime;
    unsigned long st_atime_nsec;
    long st_mtime;
    unsigned long st_mtime_nsec;
    long st_ctime;
    unsigned long st_ctime_nsec;
    long unused[3];
};

struct upd_pkg {
    char filename[96];
    const unsigned char *nxp;
    nx_ulong nxp_len;
    unsigned char *body;
    nx_ulong body_size;
    struct nx_pkg_view view;
};

struct upd_bundle {
    unsigned char *file;
    nx_ulong file_size;
    unsigned char *body;
    nx_ulong body_size;
    char version[64];
    unsigned int package_count;
    struct upd_pkg packages[UPD_MAX_PACKAGES];
};

struct upd_action {
    char path[UPD_MAX_PATH];
    const unsigned char *data;
    nx_ulong len;
    int mode;
};

static struct upd_bundle bundle;
static struct upd_action actions[UPD_MAX_ACTIONS];
static unsigned int action_count;
static unsigned int payload_file_count;

static unsigned char new_db[UPD_MAX_DB];
static char new_state[96];
static char journal_buf[UPD_MAX_JOURNAL];

__attribute__((noreturn)) static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static void upd_error(const char *msg)
{
    nx_puts_fd(1, "NEXORA-UPDATE: error: ");
    nx_puts_fd(1, msg);
    nx_puts_fd(1, "\n");
}

static int require_root(const char *operation)
{
    if (nx_geteuid() == 0)
        return 0;
    nx_puts_fd(1, "NEXORA-UPDATE: error: ");
    nx_puts_fd(1, operation);
    nx_puts_fd(1, " requires root (uid=");
    nx_put_ulong_fd(1, (unsigned long)nx_getuid());
    nx_puts_fd(1, ")\n");
    return -1;
}

/* Absolute, printable path with no backslash or ".." component. */
static int upd_path_ok(const char *path)
{
    nx_ulong len = nx_strlen(path);
    nx_ulong i;

    if (len == 0 || len >= UPD_MAX_PATH || path[0] != '/')
        return 0;
    for (i = 0; i < len; i++) {
        if (path[i] <= 0x20 || path[i] >= 0x7f || path[i] == '\\')
            return 0;
        if (path[i] == '.' && i + 1 < len && path[i + 1] == '.' &&
            (i == 0 || path[i - 1] == '/') &&
            (i + 2 == len || path[i + 2] == '/'))
            return 0;
    }
    return 1;
}

static int package_filename_ok(const char *name)
{
    nx_ulong len = nx_strlen(name);
    nx_ulong i;

    if (len < 5 || len >= 96 || !nx_startswith(name, "nexora-"))
        return 0;
    if (!(name[len - 4] == '.' && name[len - 3] == 'n' &&
          name[len - 2] == 'x' && name[len - 1] == 'p'))
        return 0;
    for (i = 0; i < len; i++) {
        char c = name[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' ||
              c == '.'))
            return 0;
    }
    return 1;
}

static int version_ok(const char *version)
{
    nx_ulong len = nx_strlen(version);
    nx_ulong i;

    if (len == 0 || len >= 64)
        return 0;
    for (i = 0; i < len; i++) {
        char c = version[i];

        if (c < 0x20 || c >= 0x7f || c == ' ')
            return 0;
    }
    return 1;
}

static void close_bundle(void)
{
    unsigned int i;

    for (i = 0; i < bundle.package_count && i < UPD_MAX_PACKAGES; i++) {
        if (bundle.packages[i].body != NULL) {
            (void)nx_munmap(bundle.packages[i].body,
                            bundle.packages[i].body_size);
            bundle.packages[i].body = NULL;
        }
    }
    if (bundle.body != NULL) {
        (void)nx_munmap(bundle.body, bundle.body_size);
        bundle.body = NULL;
    }
    if (bundle.file != NULL) {
        (void)nx_munmap(bundle.file, bundle.file_size);
        bundle.file = NULL;
    }
    (void)memset(&bundle, 0, sizeof(bundle));
}

/*
 * Read, signature-check and structure-check a signed update bundle, and
 * signature/digest-check every embedded package.
 * Returns 0 on success; on failure prints the specific error and returns -1.
 */
static int load_bundle(const char *path)
{
    unsigned char pk[32];
    unsigned long long mlen = 0;
    nx_ulong pos;
    nx_ulong version_len;
    unsigned int count;
    unsigned int i;

    (void)memset(&bundle, 0, sizeof(bundle));
    (void)memset(&actions, 0, sizeof(actions));
    action_count = 0;
    payload_file_count = 0;
    new_state[0] = '\0';
    journal_buf[0] = '\0';

    if (nx_pkg_load_pubkey(UPD_PUBKEY, pk) != 0) {
        upd_error("cannot load update public key");
        return -1;
    }
    if (nx_read_whole_file(path, &bundle.file, &bundle.file_size,
                           UPD_MAX_SIZE) != 0) {
        upd_error("cannot read update bundle");
        return -1;
    }
    if (bundle.file_size <= NX_PKG_SIG_LEN) {
        upd_error("signature verification failed");
        return -1;
    }
    {
        long map = nx_mmap_anon(bundle.file_size);

        if (map < 0 && map > -4096) {
            upd_error("out of memory");
            return -1;
        }
        bundle.body = (unsigned char *)map;
    }
    bundle.body_size = bundle.file_size;

    if (crypto_sign_open(bundle.body, &mlen, bundle.file,
                         (unsigned long long)bundle.file_size, pk) != 0 ||
        mlen != (unsigned long long)(bundle.file_size - NX_PKG_SIG_LEN)) {
        upd_error("signature verification failed");
        return -1;
    }
    if (mlen < 16ULL || memcmp(bundle.body, UPD_MAGIC, UPD_MAGIC_LEN) != 0) {
        upd_error("malformed update bundle");
        return -1;
    }
    version_len = nx_be16(bundle.body + 8);
    if (version_len == 0 || version_len >= sizeof(bundle.version) ||
        nx_be16(bundle.body + 10) != 0) {
        upd_error("malformed update bundle");
        return -1;
    }
    count = (unsigned int)nx_be32(bundle.body + 12);
    if (count == 0 || count > UPD_MAX_PACKAGES ||
        16UL + version_len > (nx_ulong)mlen) {
        upd_error("malformed update bundle");
        return -1;
    }
    (void)memcpy(bundle.version, bundle.body + 16, version_len);
    bundle.version[version_len] = '\0';
    if (!version_ok(bundle.version)) {
        upd_error("malformed update bundle");
        return -1;
    }
    bundle.package_count = count;
    pos = 16 + version_len;

    for (i = 0; i < count; i++) {
        struct upd_pkg *pkg = &bundle.packages[i];
        nx_ulong name_len;
        unsigned long long nxp_len;
        long map;
        int ret;
        char expected[128];
        nx_ulong epos = 0;

        if (pos + 12 > (nx_ulong)mlen) {
            upd_error("malformed update bundle");
            return -1;
        }
        name_len = nx_be32(bundle.body + pos);
        nxp_len = nx_be64(bundle.body + pos + 4);
        pos += 12;
        if (name_len == 0 || name_len >= sizeof(pkg->filename) ||
            nxp_len < 128ULL || nxp_len > (unsigned long long)(mlen - pos) ||
            name_len > (nx_ulong)mlen - pos) {
            upd_error("malformed update bundle");
            return -1;
        }
        (void)memcpy(pkg->filename, bundle.body + pos, name_len);
        pkg->filename[name_len] = '\0';
        pos += name_len;
        if (!package_filename_ok(pkg->filename)) {
            upd_error("malformed update bundle");
            return -1;
        }
        pkg->nxp = bundle.body + pos;
        pkg->nxp_len = (nx_ulong)nxp_len;
        pos += (nx_ulong)nxp_len;

        map = nx_mmap_anon(pkg->nxp_len);
        if (map < 0 && map > -4096) {
            upd_error("out of memory");
            return -1;
        }
        pkg->body = (unsigned char *)map;
        pkg->body_size = pkg->nxp_len;
        ret = nx_pkg_verify_signed(pkg->nxp, pkg->nxp_len, pk, pkg->body,
                                   pkg->body_size, &pkg->view);
        if (ret == NX_PKG_ERR_SIGNATURE) {
            upd_error("package signature verification failed");
            return -1;
        }
        if (ret != NX_PKG_OK) {
            upd_error("package format-or-digest check failed");
            return -1;
        }
        nx_append(expected, sizeof(expected), &epos, pkg->view.name);
        nx_append(expected, sizeof(expected), &epos, "-");
        nx_append(expected, sizeof(expected), &epos, pkg->view.version);
        nx_append(expected, sizeof(expected), &epos, ".nxp");
        if (nx_strcmp(expected, pkg->filename) != 0) {
            upd_error("package name does not match filename");
            return -1;
        }
    }
    if (pos != (nx_ulong)mlen) {
        upd_error("trailing data in update bundle");
        return -1;
    }
    return 0;
}

static int add_action(const char *path, const unsigned char *data,
                      nx_ulong len, int mode)
{
    unsigned int i;

    if (action_count >= UPD_MAX_ACTIONS) {
        upd_error("too many files in update");
        return -1;
    }
    if (!upd_path_ok(path) || nx_strlen(path) >= UPD_MAX_PATH) {
        upd_error("unsafe target path in update");
        return -1;
    }
    for (i = 0; i < action_count; i++) {
        if (nx_strcmp(actions[i].path, path) == 0) {
            upd_error("duplicate target path in update");
            return -1;
        }
    }
    (void)nx_strlcpy(actions[action_count].path, path, UPD_MAX_PATH);
    actions[action_count].data = data;
    actions[action_count].len = len;
    actions[action_count].mode = mode;
    action_count++;
    return 0;
}

static void append_hex32(char *dst, nx_ulong cap, nx_ulong *pos,
                         const unsigned char digest[32])
{
    nx_ulong i;

    for (i = 0; i < 32; i++) {
        nx_append_hex(dst, cap, pos, (unsigned long)digest[i], 2);
    }
}

static int db_has_package(const unsigned char *db, nx_ulong db_len,
                          const char *name, const char *version)
{
    nx_ulong i = 0;

    while (i < db_len) {
        nx_ulong start = i;
        nx_ulong end;
        char line[256];
        nx_ulong pos = 0;
        char *tok[3];
        nx_ulong p;
        int t = 0;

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
                line[pos++] = (char)db[j];
        }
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
        if (t >= 2 && nx_strcmp(tok[0], name) == 0 &&
            nx_strcmp(tok[1], version) == 0)
            return 1;
    }
    return 0;
}

/* Collect all update actions: package copies, package files, DB, state. */
static int build_plan(void)
{
    unsigned char *old_db = NULL;
    nx_ulong old_db_len = 0;
    nx_ulong db_len = 0;
    nx_ulong i;
    int db_changed = 0;
    nx_ulong st_len = 0;

    action_count = 0;
    payload_file_count = 0;

    for (i = 0; i < bundle.package_count; i++) {
        const struct upd_pkg *pkg = &bundle.packages[i];
        const struct nx_pkg_view *view = &pkg->view;
        char store_path[UPD_MAX_PATH];
        nx_ulong sp_len = 0;
        nx_ulong off = 0;
        unsigned int f;

        sp_len = 0;
        nx_append(store_path, sizeof(store_path), &sp_len, PKG_STORE);
        nx_append(store_path, sizeof(store_path), &sp_len, pkg->filename);
        if (add_action(store_path, pkg->nxp, pkg->nxp_len, 0644) != 0)
            return -1;

        for (f = 0; f < view->file_count; f++) {
            unsigned int path_len;
            unsigned int mode;
            unsigned long long data_len;
            char file_path[UPD_MAX_PATH];
            const unsigned char *fdata;
            nx_ulong dlen;

            if (view->payload_len - off < 12) {
                upd_error("corrupt package payload");
                return -1;
            }
            path_len = nx_be16(view->payload + off);
            mode = nx_be16(view->payload + off + 2);
            data_len = nx_be64(view->payload + off + 4);
            off += 12;
            if (path_len == 0 || path_len >= sizeof(file_path) ||
                path_len > view->payload_len - off) {
                upd_error("corrupt package payload");
                return -1;
            }
            (void)memcpy(file_path, view->payload + off, path_len);
            file_path[path_len] = '\0';
            off += path_len;
            if (data_len > (unsigned long long)(view->payload_len - off)) {
                upd_error("corrupt package payload");
                return -1;
            }
            fdata = view->payload + off;
            dlen = (nx_ulong)data_len;
            off += dlen;
            if (!nx_pkg_path_is_safe(file_path)) {
                upd_error("unsafe package path");
                return -1;
            }
            mode &= 0777;
            if (mode == 0)
                mode = 0644;
            if (add_action(file_path, fdata, dlen, (int)mode) != 0)
                return -1;
            payload_file_count++;
        }
        if (off != view->payload_len) {
            upd_error("corrupt package payload");
            return -1;
        }
    }

    if (nx_read_whole_file(PKG_DB, &old_db, &old_db_len, UPD_MAX_DB) != 0) {
        old_db = NULL;
        old_db_len = 0;
    }
    if (old_db_len >= UPD_MAX_DB) {
        if (old_db != NULL)
            (void)nx_munmap(old_db, old_db_len);
        upd_error("package database too large");
        return -1;
    }
    if (old_db_len > 0) {
        (void)memcpy(new_db, old_db, old_db_len);
        db_len = old_db_len;
    }
    if (old_db != NULL)
        (void)nx_munmap(old_db, old_db_len);

    if (db_len > 0 && new_db[db_len - 1] != '\n') {
        if (db_len + 1 >= sizeof(new_db)) {
            upd_error("package database too large");
            return -1;
        }
        new_db[db_len++] = '\n';
    }
    for (i = 0; i < bundle.package_count; i++) {
        const struct nx_pkg_view *view = &bundle.packages[i].view;
        nx_ulong before;

        if (db_has_package(new_db, db_len, view->name, view->version))
            continue;
        before = db_len;
        {
            nx_ulong pos = db_len;

            nx_append((char *)new_db, sizeof(new_db), &pos, view->name);
            nx_append((char *)new_db, sizeof(new_db), &pos, " ");
            nx_append((char *)new_db, sizeof(new_db), &pos, view->version);
            nx_append((char *)new_db, sizeof(new_db), &pos, " ");
            append_hex32((char *)new_db, sizeof(new_db), &pos, view->digest);
            nx_append((char *)new_db, sizeof(new_db), &pos, "\n");
            db_len = pos;
        }
        if (db_len >= sizeof(new_db) - 1 || db_len <= before) {
            upd_error("package database too large");
            return -1;
        }
        db_changed = 1;
    }
    if (db_changed) {
        if (add_action(PKG_DB, new_db, db_len, 0644) != 0)
            return -1;
    }

    nx_append(new_state, sizeof(new_state), &st_len, "version=");
    nx_append(new_state, sizeof(new_state), &st_len, bundle.version);
    nx_append(new_state, sizeof(new_state), &st_len, "\n");
    if (add_action(UPD_STATE, (const unsigned char *)new_state, st_len,
                   0644) != 0)
        return -1;

    return 0;
}

static int write_action(const struct upd_action *a)
{
    char dir[UPD_MAX_PATH];
    nx_ulong len = nx_strlcpy(dir, a->path, sizeof(dir));
    long slash = -1;
    nx_ulong i;
    const char *data = (const char *)a->data;

    if (len == 0 || len >= sizeof(dir))
        return -1;
    for (i = 0; i < len; i++) {
        if (dir[i] == '/')
            slash = (long)i;
    }
    if (slash > 0) {
        dir[slash] = '\0';
        if (nx_mkdir_p(dir) != 0)
            return -1;
    }
    if (data == NULL)
        data = "";
    return nx_write_file_atomic(a->path, data, a->len, a->mode);
}

static void backup_path(char *out, nx_ulong cap, nx_ulong slot)
{
    nx_ulong pos = 0;

    nx_append(out, cap, &pos, UPD_BACKUP_DIR);
    nx_append(out, cap, &pos, "/");
    nx_append_ulong(out, cap, &pos, (unsigned long)slot);
}

static int journal_line(unsigned int existed, int mode, nx_ulong slot,
                        const char *path)
{
    nx_ulong pos = nx_strlen(journal_buf);

    if (nx_strlen(path) + 64 >= sizeof(journal_buf) - pos)
        return -1;
    nx_append(journal_buf, sizeof(journal_buf), &pos,
              existed ? "1 " : "0 ");
    nx_append_ulong(journal_buf, sizeof(journal_buf), &pos,
                    (unsigned long)mode);
    nx_append(journal_buf, sizeof(journal_buf), &pos, " ");
    nx_append_ulong(journal_buf, sizeof(journal_buf), &pos,
                    (unsigned long)slot);
    nx_append(journal_buf, sizeof(journal_buf), &pos, " ");
    nx_append(journal_buf, sizeof(journal_buf), &pos, path);
    nx_append(journal_buf, sizeof(journal_buf), &pos, "\n");
    return 0;
}

static void cleanup_txn_artifacts(unsigned int backup_count)
{
    char path[UPD_MAX_PATH];
    char tmp[UPD_MAX_PATH + 8];
    unsigned int i;

    for (i = 0; i < backup_count; i++) {
        nx_ulong pos = 0;

        backup_path(path, sizeof(path), (nx_ulong)i);
        (void)nx_unlink(path);
        tmp[0] = '\0';
        nx_append(tmp, sizeof(tmp), &pos, path);
        nx_append(tmp, sizeof(tmp), &pos, ".tmp");
        (void)nx_unlink(tmp);
    }
    (void)nx_unlink(UPD_JOURNAL);
    (void)nx_rmdir(UPD_BACKUP_DIR);
    (void)nx_rmdir(UPD_TXN_DIR);
}

static int capture_target(const char *path, unsigned char **data,
                          nx_ulong *len, int *mode, int *exists)
{
    long fd;
    struct upd_stat st;
    long ret;

    *data = NULL;
    *len = 0;
    *mode = 0;
    *exists = 0;
    fd = nx_syscall3(NX_SYS_open, (long)path,
                     NX_O_RDONLY | NX_O_CLOEXEC | NX_O_NOFOLLOW, 0);
    if (fd < 0) {
        if (fd == -NX_ENOENT)
            return 0;
        return -1;
    }
    ret = nx_syscall2(NX_SYS_fstat, fd, (long)&st);
    nx_close((int)fd);
    if (ret < 0)
        return -1;
    if ((st.st_mode & 0170000U) != 0100000U)
        return -1;
    *exists = 1;
    *mode = (int)(st.st_mode & 07777U);
    if (nx_read_whole_file(path, data, len, UPD_MAX_SIZE) != 0)
        return -1;
    return 0;
}

/*
 * Restore files listed in the journal (existed targets from backups, new
 * targets removed), then remove the transaction directory. Returns 0 on
 * success, -1 on parse/restore failure (transaction kept for retry).
 */
static int rollback_transaction(void)
{
    unsigned char *jdata = NULL;
    nx_ulong jlen = 0;
    nx_ulong i = 0;
    nx_ulong restored = 0;
    int failed = 0;

    if (!nx_path_exists(UPD_JOURNAL)) {
        upd_error("no transaction to roll back");
        return -1;
    }
    if (nx_read_whole_file(UPD_JOURNAL, &jdata, &jlen, UPD_MAX_JOURNAL) != 0 ||
        jlen == 0) {
        upd_error("cannot read rollback journal");
        return -1;
    }

    while (i < jlen && !failed) {
        nx_ulong start = i;
        nx_ulong end;
        char line[UPD_MAX_PATH + 96];
        nx_ulong lpos = 0;
        nx_ulong p;
        char *tok[4];
        int t = 0;
        unsigned long existed = 0;
        unsigned long mode = 0;
        unsigned long slot = 0;
        char path[UPD_MAX_PATH];

        while (i < jlen && jdata[i] != '\n')
            i++;
        end = i;
        if (i < jlen)
            i++;
        if (end == start)
            continue;
        if (end - start >= sizeof(line)) {
            failed = 1;
            break;
        }
        for (p = start; p < end; p++)
            line[lpos++] = (char)jdata[p];
        line[lpos] = '\0';
        p = 0;
        while (p < lpos && t < 4) {
            while (p < lpos && line[p] == ' ')
                p++;
            if (p >= lpos)
                break;
            tok[t++] = &line[p];
            while (p < lpos && line[p] != ' ')
                p++;
            if (p < lpos)
                line[p++] = '\0';
        }
        if (t != 4 || nx_parse_ulong(tok[0], &existed) != 0 ||
            nx_parse_ulong(tok[1], &mode) != 0 ||
            nx_parse_ulong(tok[2], &slot) != 0 ||
            nx_strlcpy(path, tok[3], sizeof(path)) >= sizeof(path) ||
            !upd_path_ok(path) || existed > 1 || mode > 07777UL) {
            failed = 1;
            break;
        }
        if (existed) {
            char backup[UPD_MAX_PATH];
            unsigned char *bdata = NULL;
            nx_ulong blen = 0;

            backup_path(backup, sizeof(backup), (nx_ulong)slot);
            if (nx_read_whole_file(backup, &bdata, &blen, UPD_MAX_SIZE) != 0) {
                failed = 1;
                break;
            }
            {
                struct upd_action act;

                (void)memset(&act, 0, sizeof(act));
                (void)nx_strlcpy(act.path, path, sizeof(act.path));
                act.data = bdata;
                act.len = blen;
                act.mode = (int)mode;
                if (write_action(&act) != 0)
                    failed = 1;
            }
            if (bdata != NULL)
                (void)nx_munmap(bdata, blen);
            if (failed)
                break;
        } else {
            (void)nx_unlink(path);
        }
        restored++;
    }

    if (!failed) {
        /* All targets restored; remove backups, journal and transaction dir. */
        nx_ulong k = 0;

        while (k < jlen) {
            nx_ulong start = k;
            nx_ulong end;
            char line[UPD_MAX_PATH + 96];
            nx_ulong lpos = 0;
            nx_ulong p;
            char *tok[4];
            int t = 0;
            unsigned long existed = 0;
            unsigned long mode = 0;
            unsigned long slot = 0;
            nx_ulong q;

            while (k < jlen && jdata[k] != '\n')
                k++;
            end = k;
            if (k < jlen)
                k++;
            if (end == start || end - start >= sizeof(line))
                continue;
            for (q = start; q < end; q++)
                line[lpos++] = (char)jdata[q];
            line[lpos] = '\0';
            p = 0;
            while (p < lpos && t < 4) {
                while (p < lpos && line[p] == ' ')
                    p++;
                if (p >= lpos)
                    break;
                tok[t++] = &line[p];
                while (p < lpos && line[p] != ' ')
                    p++;
                if (p < lpos)
                    line[p++] = '\0';
            }
            (void)mode;
            if (t == 4 && nx_parse_ulong(tok[0], &existed) == 0 &&
                nx_parse_ulong(tok[1], &mode) == 0 && existed == 1 &&
                nx_parse_ulong(tok[2], &slot) == 0) {
                char backup[UPD_MAX_PATH];

                backup_path(backup, sizeof(backup), (nx_ulong)slot);
                (void)nx_unlink(backup);
            }
        }
        (void)nx_unlink(UPD_JOURNAL);
        (void)nx_rmdir(UPD_BACKUP_DIR);
        (void)nx_rmdir(UPD_TXN_DIR);
    }

    if (jdata != NULL)
        (void)nx_munmap(jdata, jlen);
    if (failed) {
        upd_error("rollback failed; transaction kept");
        return -1;
    }
    nx_puts_fd(1, "NEXORA-UPDATE: rolled back files=");
    nx_put_ulong_fd(1, (unsigned long)restored);
    nx_puts_fd(1, "\n");
    return 0;
}

static int parse_ver_part(const char **p, unsigned long *val)
{
    unsigned long v = 0;
    int digits = 0;

    while (**p >= '0' && **p <= '9') {
        v = v * 10UL + (unsigned long)(**p - '0');
        (*p)++;
        digits = 1;
    }
    if (**p == '.')
        (*p)++;
    *val = v;
    return digits;
}

static int compare_versions(const char *a, const char *b)
{
    while (*a != '\0' || *b != '\0') {
        unsigned long va = 0;
        unsigned long vb = 0;
        (void)parse_ver_part(&a, &va);
        (void)parse_ver_part(&b, &vb);
        if (va < vb)
            return -1;
        if (va > vb)
            return 1;
    }
    return 0;
}

static int check_anti_rollback(const char *candidate)
{
    char state[96];
    nx_ulong len = nx_read_file(UPD_STATE, state, sizeof(state));

    if (len == 0)
        return 0;
    (void)nx_trim_trailing(state, len);
    if (!nx_startswith(state, "version="))
        return 0;
    if (compare_versions(candidate, state + 8) <= 0) {
        nx_puts_fd(2, "NEXORA-UPDATE: error: anti-rollback rejected version=");
        nx_puts_fd(2, candidate);
        nx_puts_fd(2, " (active=");
        nx_puts_fd(2, state + 8);
        nx_puts_fd(2, ")\n");
        return -1;
    }
    return 0;
}

static int upd_apply(const char *path)
{
    unsigned int i;
    int failed = 0;

    if (require_root("apply") != 0)
        return 1;
    if (load_bundle(path) != 0) {
        close_bundle();
        return 1;
    }
    if (check_anti_rollback(bundle.version) != 0) {
        close_bundle();
        return 1;
    }
    if (nx_path_exists(UPD_JOURNAL)) {
        upd_error("pending transaction exists; run rollback first");
        close_bundle();
        return 1;
    }
    if (build_plan() != 0) {
        close_bundle();
        return 1;
    }

    if (nx_mkdir_p(UPD_BACKUP_DIR) != 0) {
        upd_error("cannot create transaction directory");
        close_bundle();
        return 1;
    }

    /* Phase 1: back up every target before modifying anything. */
    for (i = 0; i < action_count && !failed; i++) {
        unsigned char *data = NULL;
        nx_ulong len = 0;
        int mode = 0;
        int exists = 0;

        if (capture_target(actions[i].path, &data, &len, &mode,
                           &exists) != 0) {
            upd_error("cannot read existing target");
            failed = 1;
            break;
        }
        if (exists) {
            char backup[UPD_MAX_PATH];

            backup_path(backup, sizeof(backup), (nx_ulong)i);
            if (nx_write_file_atomic(backup,
                                     (const char *)data, len, 0600) != 0) {
                upd_error("cannot write rollback backup");
                if (data != NULL)
                    (void)nx_munmap(data, len);
                failed = 1;
                break;
            }
        }
        if (data != NULL)
            (void)nx_munmap(data, len);
        if (journal_line((unsigned int)exists, mode, (nx_ulong)i,
                         actions[i].path) != 0) {
            upd_error("rollback journal too large");
            failed = 1;
            break;
        }
    }

    if (!failed) {
        if (nx_write_file_atomic(UPD_JOURNAL, journal_buf,
                                 nx_strlen(journal_buf), 0600) != 0) {
            upd_error("cannot write rollback journal");
            failed = 1;
        }
    }
    if (failed) {
        /* No target was modified yet: drop the prepared backups/journal. */
        cleanup_txn_artifacts(action_count);
        close_bundle();
        return 1;
    }

    /* Phase 2: atomically write every action; roll back on any failure. */
    for (i = 0; i < action_count; i++) {
        if (write_action(&actions[i]) != 0) {
            upd_error("failed to write update file");
            (void)rollback_transaction();
            close_bundle();
            return 1;
        }
    }
    (void)nx_syscall1(NX_SYS_sync, 0);

    nx_puts_fd(1, "NEXORA-UPDATE: applied version=");
    nx_puts_fd(1, bundle.version);
    nx_puts_fd(1, " packages=");
    nx_put_ulong_fd(1, (unsigned long)bundle.package_count);
    nx_puts_fd(1, " files=");
    nx_put_ulong_fd(1, (unsigned long)payload_file_count);
    nx_puts_fd(1, " rollback=available\n");
    close_bundle();
    return 0;
}

static int upd_status(void)
{
    char state[96];
    nx_ulong len = nx_read_file(UPD_STATE, state, sizeof(state));

    if (len > 0) {
        nx_trim_trailing(state, len);
        if (state[0] != '\0') {
            nx_puts_fd(1, "NEXORA-UPDATE: active ");
            nx_puts_fd(1, state);
            nx_puts_fd(1, " rollback=available\n");
            return 0;
        }
    }
    if (nx_path_exists(UPD_JOURNAL)) {
        nx_puts_fd(1, "NEXORA-UPDATE: pending transaction (run rollback)\n");
        return 0;
    }
    nx_puts_fd(1, "NEXORA-UPDATE: no active update\n");
    return 0;
}

__attribute__((used, noreturn)) void update_main(long argc, char **argv)
{
    if (argc == 3 && nx_strcmp(argv[1], "apply") == 0)
        exit_now(upd_apply(argv[2]));
    if (argc == 2 && nx_strcmp(argv[1], "rollback") == 0) {
        if (require_root("rollback") != 0)
            exit_now(1);
        exit_now(rollback_transaction() == 0 ? 0 : 1);
    }
    if (argc == 2 && nx_strcmp(argv[1], "status") == 0)
        exit_now(upd_status());

    nx_puts_fd(2,
        "usage: nexora-update apply <file.nxu>\n"
        "       nexora-update rollback\n"
        "       nexora-update status\n");
    exit_now(2);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call update_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
