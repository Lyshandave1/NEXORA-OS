/*
 * NEXORA OS - nexora-login (Phase 3)
 *
 * Freestanding text-mode login program for the NEXORA serial console.
 * Reads account records from /etc/nexora/users.conf (root-owned, mode 0600)
 * and verifies passwords against standard PHC Argon2id strings using the
 * pinned PHC reference implementation (system/include/nexora_argon2.h).
 *
 * On success it drops to the account's gid/uid (setgid then setuid), changes
 * to the account's home directory and execs /usr/bin/nexora-sh. On failure
 * it logs a deterministic marker and prompts again.
 *
 * Account file format: <name>:<uid>:<gid>:<home>:<argon2id-phc>
 * Development credentials in the M3 image are documented in docs/security.md;
 * production credential enrollment belongs to the deferred installer.
 */

#include "nexora_argon2.h"

#define USERS_CONF "/etc/nexora/users.conf"
#define SHELL_PATH "/usr/bin/nexora-sh"

struct nx_account {
    char name[32];
    long uid;
    long gid;
    char home[128];
    char phc[NX_ARGON2_PHC_MAX];
};

static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static void wipe(void *p, nx_ulong n)
{
    volatile unsigned char *v = (volatile unsigned char *)p;

    while (n-- > 0)
        *v++ = 0;
}

static int split_field(char **cursor, char **field)
{
    char *p = *cursor;

    if (p == NULL || *p == '\0')
        return -1;
    *field = p;
    while (*p != '\0' && *p != ':') {
        if (*p == '\n' || *p == '\r') {
            *p = '\0';
            *cursor = p;
            return 0;
        }
        p++;
    }
    if (*p == ':') {
        *p = '\0';
        *cursor = p + 1;
    } else {
        *cursor = p;
    }
    return 0;
}

static int load_account(const char *name, struct nx_account *out)
{
    char file[4096];
    nx_ulong len;
    char *line;

    len = nx_read_file(USERS_CONF, file, sizeof(file));
    if (len == 0)
        return -1;

    line = file;
    while (*line != '\0') {
        char *line_end = line;
        char *cursor;
        char *f_name;
        char *f_uid;
        char *f_gid;
        char *f_home;
        char *f_phc;
        unsigned long uid;
        unsigned long gid;

        while (*line_end != '\0' && *line_end != '\n')
            line_end++;
        if (*line_end == '\n')
            *line_end++ = '\0';

        if (line[0] != '\0' && line[0] != '#') {
            cursor = line;
            if (split_field(&cursor, &f_name) == 0 &&
                split_field(&cursor, &f_uid) == 0 &&
                split_field(&cursor, &f_gid) == 0 &&
                split_field(&cursor, &f_home) == 0 &&
                split_field(&cursor, &f_phc) == 0 &&
                nx_strcmp(f_name, name) == 0 &&
                nx_parse_ulong(f_uid, &uid) == 0 &&
                nx_parse_ulong(f_gid, &gid) == 0) {
                (void)nx_strlcpy(out->name, f_name, sizeof(out->name));
                out->uid = (long)uid;
                out->gid = (long)gid;
                (void)nx_strlcpy(out->home, f_home, sizeof(out->home));
                (void)nx_strlcpy(out->phc, f_phc, sizeof(out->phc));
                wipe(file, sizeof(file));
                return 0;
            }
        }
        line = line_end;
    }
    wipe(file, sizeof(file));
    return -1;
}

static int open_console_tty(void)
{
    static const char *candidates[] = {
        "/dev/ttyS0", "/dev/tty0", "/dev/console"
    };
    int i;

    for (i = 0; i < (int)NX_ARRAY_LEN(candidates); i++) {
        int fd = nx_open(candidates[i], NX_O_RDWR | NX_O_NOCTTY | NX_O_CLOEXEC);

        if (fd >= 0)
            return fd;
    }
    return -1;
}

static void print_number(const char *label, long value, const char *suffix)
{
    nx_puts_fd(1, label);
    nx_put_ulong_fd(1, (unsigned long)value);
    nx_puts_fd(1, suffix);
}

__attribute__((noreturn)) void login_main(void)
{
    int tty;
    char username[40];
    char password[160];
    struct nx_account acct;

    tty = open_console_tty();
    if (tty < 0)
        exit_now(1);
    (void)nx_dup2(tty, 0);
    (void)nx_dup2(tty, 1);
    (void)nx_dup2(tty, 2);
    if (tty > 2)
        nx_close(tty);
    /* dup2(tty, tty) would leave FD_CLOEXEC set if open returned one of the
     * standard descriptors; always make sure stdio survives execve. */
    (void)nx_clear_cloexec(0);
    (void)nx_clear_cloexec(1);
    (void)nx_clear_cloexec(2);
    (void)nx_setsid();

    nx_puts_fd(1, "\nNEXORA-LOGIN: ready\n");

    for (;;) {
        int eof = 0;
        long ulen;
        int have_user = 0;

        nx_puts_fd(1, "\nnexora login: ");
        ulen = nx_read_line(0, username, sizeof(username), &eof);
        if (ulen <= 0) {
            if (eof)
                nx_sleep_ms(200);
            continue;
        }
        if (username[0] == '\0')
            continue;

        /* Disable tty echo before printing the prompt so input that arrives
         * immediately after the prompt cannot race the echo-off ioctl. */
        (void)nx_tty_set_echo(0, 0);
        nx_puts_fd(1, "Password: ");
        (void)nx_read_line(0, password, sizeof(password), &eof);
        (void)nx_tty_set_echo(0, 1);
        nx_puts_fd(1, "\n");

        if (load_account(username, &acct) == 0) {
            if (nx_argon2id_verify(acct.phc, password) == 1)
                have_user = 1;
        }
        wipe(password, sizeof(password));

        if (!have_user) {
            nx_puts_fd(1, "NEXORA-AUTH: login failed user=");
            nx_puts_fd(1, username);
            nx_puts_fd(1, "\nLogin incorrect\n");
            nx_sleep_ms(500);
            continue;
        }

        nx_puts_fd(1, "NEXORA-AUTH: login ok user=");
        nx_puts_fd(1, acct.name);
        print_number(" uid=", acct.uid, "");
        print_number(" gid=", acct.gid, "\n");

        if (nx_setgid(acct.gid) != 0) {
            nx_puts_fd(1, "NEXORA-LOGIN: error: setgid failed\n");
            nx_sleep_ms(500);
            continue;
        }
        if (nx_setuid(acct.uid) != 0) {
            nx_puts_fd(1, "NEXORA-LOGIN: error: setuid failed\n");
            exit_now(1);
        }
        if (nx_chdir(acct.home) != 0)
            (void)nx_chdir("/");

        {
            char home_env[160];
            char user_env[48];
            nx_ulong pos;

            pos = 0;
            nx_append(home_env, sizeof(home_env), &pos, "HOME=");
            nx_append(home_env, sizeof(home_env), &pos, acct.home);
            pos = 0;
            nx_append(user_env, sizeof(user_env), &pos, "USER=");
            nx_append(user_env, sizeof(user_env), &pos, acct.name);

            {
                char *const argv[] = {
                    (char *)"nexora-sh",
                    acct.name,
                    acct.home,
                    NULL
                };
                char *const envp[] = {
                    (char *)"PATH=/usr/bin:/sbin:/usr/sbin:/bin",
                    home_env,
                    user_env,
                    (char *)"SHELL=" SHELL_PATH,
                    (char *)"TERM=linux",
                    NULL
                };

                (void)nx_execve(SHELL_PATH, argv, envp);
            }
        }
        nx_puts_fd(2, "NEXORA-LOGIN: error: cannot exec " SHELL_PATH "\n");
        nx_sleep_ms(500);
    }
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "and $-16, %%rsp\n"
        "call login_main\n"
        "1: jmp 1b\n"
        :
        :
        : "memory");
}
