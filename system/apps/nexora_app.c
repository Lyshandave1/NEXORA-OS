/*
 * NEXORA OS - nexora-app (Phase 4 application runtime)
 *
 * Freestanding per-application launcher. Reads the root-owned profile
 * /etc/nexora/apps/<app>.conf and executes the app inside the NEXORA sandbox:
 *
 *   name=<app id>
 *   exec=<absolute entry point>
 *   ro=<path>        read/execute grant (repeatable)
 *   rw=<path>        read/write/create grant (repeatable; directories created)
 *
 * A leading "~/" (or "~") in ro=/rw= expands to the invoking user's HOME.
 * The profile's exec path is automatically granted read/execute if no ro=
 * entry already covers it. Then Landlock (shared nexora_landlock.h) and the
 * seccomp-BPF deny list (shared nexora_seccomp.h) are applied with
 * no_new_privs; any failure exits 126 before executing the app.
 *
 * Usage:
 *   nexora-app run <app> [args...]
 *
 * Inherited from PID 1: the default-deny network seccomp filter (every
 * socket/io_uring syscall returns EPERM), so apps have no network access.
 */

#include "nexora_user.h"
#include "nexora_seccomp.h"
#include "nexora_landlock.h"

#define APP_PROFILE_DIR "/etc/nexora/apps/"
#define APP_MAX_RO 16
#define APP_MAX_RW 8
#define APP_NAME_MAX 32
#define APP_PATH_MAX 256

static const int app_blocked_syscalls[] = {
    41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 53, 54, 55,
    101, 165, 166, 169, 175, 176, 246, 248, 249, 250, 272,
    288, 298, 308, 310, 311, 313, 320, 321, 323, 425
};

__attribute__((noreturn)) static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static void usage(void)
{
    nx_puts_fd(2, "usage: nexora-app run <app> [args...]\n");
    exit_now(2);
}

static const char *env_value(char **envp, const char *key, nx_ulong key_len)
{
    int i;

    for (i = 0; envp != NULL && envp[i] != NULL; i++) {
        if (nx_strncmp(envp[i], key, key_len) == 0 && envp[i][key_len] == '=')
            return &envp[i][key_len + 1];
    }
    return NULL;
}

static char *trim(char *s)
{
    nx_ulong len;

    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
        s++;
    len = nx_strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n'))
        len--;
    s[len] = '\0';
    return s;
}

/* Expand a "~" or "~/..." profile path into out. Returns 0 on success. */
static int expand_path(const char *home, const char *path, char *out,
                       nx_ulong cap)
{
    nx_ulong expected;
    nx_ulong pos = 0;

    if (path[0] == '~' && (path[1] == '/' || path[1] == '\0')) {
        expected = nx_strlen(home) + nx_strlen(path + 1);
        if (expected >= cap)
            return -1;
        nx_append(out, cap, &pos, home);
        nx_append(out, cap, &pos, path + 1);
    } else {
        expected = nx_strlen(path);
        if (expected >= cap)
            return -1;
        nx_append(out, cap, &pos, path);
    }
    return expected == nx_strlen(out) && pos > 0 ? 0 : -1;
}

static int copy_path(char *dst, nx_ulong cap, const char *src)
{
    if (nx_strlen(src) >= cap)
        return -1;
    (void)nx_strlcpy(dst, src, cap);
    return 0;
}

static int path_covered_by(const char *prefix, const char *path)
{
    nx_ulong n = nx_strlen(prefix);

    if (nx_strncmp(prefix, path, n) != 0)
        return 0;
    return path[n] == '\0' || path[n] == '/';
}

static void profile_error(const char *what, const char *app)
{
    nx_puts_fd(2, "NEXORA-APP: error: ");
    nx_puts_fd(2, what);
    if (app != NULL) {
        nx_puts_fd(2, " app=");
        nx_puts_fd(2, app);
    }
    nx_puts_fd(2, "\n");
}

__attribute__((used, noreturn)) void app_main(long argc, char **argv,
                                              char **envp)
{
    const char *app;
    char profile_path[APP_PATH_MAX];
    char buf[2048];
    char exec_buf[APP_PATH_MAX];
    char rule_buf[APP_MAX_RO + APP_MAX_RW][APP_PATH_MAX];
    char home_buf[160];
    char user_buf[48];
    char home_env_buf[176];
    char user_env_buf[64];
    const char *home_env;
    const char *user_env;
    const char *ro[APP_MAX_RO];
    const char *rw[APP_MAX_RW];
    int ro_count = 0;
    int rw_count = 0;
    int have_exec = 0;
    char *cursor;
    nx_ulong pos;
    long abi = 0;
    long i;

    if (argc < 3 || nx_strcmp(argv[1], "run") != 0)
        usage();
    app = argv[2];
    if (app[0] == '\0' || nx_strlen(app) >= APP_NAME_MAX) {
        profile_error("invalid application name", NULL);
        exit_now(2);
    }
    for (i = 0; app[i] != '\0'; i++) {
        char c = app[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) {
            profile_error("invalid application name", NULL);
            exit_now(2);
        }
    }

    home_env = env_value(envp, "HOME", 4);
    user_env = env_value(envp, "USER", 4);
    if (home_env == NULL || home_env[0] != '/' ||
        copy_path(home_buf, sizeof(home_buf), home_env) != 0)
        (void)copy_path(home_buf, sizeof(home_buf), "/");
    if (user_env == NULL || copy_path(user_buf, sizeof(user_buf), user_env) != 0)
        (void)copy_path(user_buf, sizeof(user_buf), "user");

    pos = 0;
    nx_append(profile_path, sizeof(profile_path), &pos, APP_PROFILE_DIR);
    nx_append(profile_path, sizeof(profile_path), &pos, app);
    nx_append(profile_path, sizeof(profile_path), &pos, ".conf");
    if (nx_read_file(profile_path, buf, sizeof(buf)) == 0) {
        profile_error("cannot read profile", app);
        exit_now(1);
    }

    cursor = buf;
    while (*cursor != '\0') {
        char *line = cursor;
        char *eq;
        char *key;
        char *value;

        while (*cursor != '\0' && *cursor != '\n')
            cursor++;
        if (*cursor == '\n')
            *cursor++ = '\0';
        key = trim(line);
        if (key[0] == '\0' || key[0] == '#')
            continue;
        eq = key;
        while (*eq != '\0' && *eq != '=')
            eq++;
        if (*eq != '=') {
            profile_error("malformed profile line", app);
            exit_now(1);
        }
        *eq = '\0';
        key = trim(key);
        value = trim(eq + 1);
        if (nx_strcmp(key, "name") == 0) {
            if (nx_strcmp(value, app) != 0) {
                profile_error("profile name mismatch", app);
                exit_now(1);
            }
        } else if (nx_strcmp(key, "exec") == 0) {
            if (value[0] != '/' ||
                copy_path(exec_buf, sizeof(exec_buf), value) != 0) {
                profile_error("exec must be an absolute path", app);
                exit_now(1);
            }
            have_exec = 1;
        } else if (nx_strcmp(key, "ro") == 0 ||
                   nx_strcmp(key, "rw") == 0) {
            int is_rw = key[1] == 'w';
            int slot;

            if (value[0] == '\0' ||
                (value[0] != '/' && value[0] != '~')) {
                profile_error("rule path must be absolute or ~/...", app);
                exit_now(1);
            }
            if (is_rw) {
                if (rw_count >= APP_MAX_RW) {
                    profile_error("too many rw paths", app);
                    exit_now(1);
                }
                slot = APP_MAX_RO + rw_count;
                if (expand_path(home_buf, value, rule_buf[slot],
                                sizeof(rule_buf[slot])) != 0) {
                    profile_error("rule path too long", app);
                    exit_now(1);
                }
                rw[rw_count++] = rule_buf[slot];
            } else {
                if (ro_count >= APP_MAX_RO) {
                    profile_error("too many ro paths", app);
                    exit_now(1);
                }
                slot = ro_count;
                if (expand_path(home_buf, value, rule_buf[slot],
                                sizeof(rule_buf[slot])) != 0) {
                    profile_error("rule path too long", app);
                    exit_now(1);
                }
                ro[ro_count++] = rule_buf[slot];
            }
        } else {
            profile_error("unknown profile key", app);
            exit_now(1);
        }
    }

    if (!have_exec) {
        profile_error("profile has no exec", app);
        exit_now(1);
    }

    /* Ensure the entry point itself is readable/executable. */
    {
        int covered = 0;

        for (i = 0; i < ro_count; i++) {
            if (path_covered_by(ro[i], exec_buf)) {
                covered = 1;
                break;
            }
        }
        if (!covered) {
            if (ro_count >= APP_MAX_RO) {
                profile_error("too many ro paths", app);
                exit_now(1);
            }
            ro[ro_count++] = exec_buf;
        }
    }

    /* Make sure writable directories exist (before Landlock is applied). */
    for (i = 0; i < rw_count; i++) {
        if (nx_mkdir_p(rw[i]) != 0) {
            profile_error("cannot create rw directory", app);
            exit_now(1);
        }
    }

    if (nx_ll_install((const char *const *)ro, ro_count,
                      (const char *const *)rw, rw_count,
                      "nexora-app", &abi) != 0)
        exit_now(126);
    if (nx_seccomp_install_deny(app_blocked_syscalls,
                                (unsigned int)NX_ARRAY_LEN(app_blocked_syscalls)) != 0) {
        nx_puts_fd(2, "nexora-app: seccomp filter install failed\n");
        exit_now(126);
    }

    nx_puts_fd(1, "NEXORA-APP: policy applied app=");
    nx_puts_fd(1, app);
    nx_puts_fd(1, " landlock_abi=");
    nx_put_ulong_fd(1, (unsigned long)abi);
    nx_puts_fd(1, " seccomp=1 ro=");
    nx_put_ulong_fd(1, (unsigned long)ro_count);
    nx_puts_fd(1, " rw=");
    nx_put_ulong_fd(1, (unsigned long)rw_count);
    nx_puts_fd(1, " exec=");
    nx_puts_fd(1, exec_buf);
    nx_puts_fd(1, "\n");

    pos = 0;
    nx_append(home_env_buf, sizeof(home_env_buf), &pos, "HOME=");
    nx_append(home_env_buf, sizeof(home_env_buf), &pos, home_buf);
    pos = 0;
    nx_append(user_env_buf, sizeof(user_env_buf), &pos, "USER=");
    nx_append(user_env_buf, sizeof(user_env_buf), &pos, user_buf);

    {
        char *targv[32];
        int targc = 0;
        char *const tenvp[] = {
            (char *)"PATH=/usr/bin:/sbin:/usr/sbin:/bin",
            home_env_buf,
            user_env_buf,
            (char *)"TERM=linux",
            NULL
        };

        targv[targc++] = exec_buf;
        for (i = 3; i < argc && targc < 31; i++)
            targv[targc++] = argv[i];
        targv[targc] = NULL;

        (void)nx_execve(exec_buf, targv, tenvp);
    }
    nx_puts_fd(2, "NEXORA-APP: exec failed app=");
    nx_puts_fd(2, app);
    nx_puts_fd(2, "\n");
    exit_now(126);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "lea 16(%%rsp,%%rdi,8), %%rdx\n"
        "and $-16, %%rsp\n"
        "call app_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi", "rdx");
}
