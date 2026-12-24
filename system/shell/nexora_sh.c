/*
 * NEXORA OS - nexora-sh (Phase 3)
 *
 * Minimal freestanding interactive shell for the NEXORA text console.
 * Built-in utilities cover the base userland CLI: help, echo, id, whoami,
 * uname, pwd, cd, ls, cat, mkdir, rm and exit. Any other command is resolved
 * along PATH and executed with fork/execve.
 *
 * Started by nexora-login after Argon2id authentication and the gid/uid drop;
 * argv[1] is the authenticated user name, argv[2] the home directory.
 */

#include "nexora_user.h"

struct nx_shell_state {
    const char *user;
    const char *home;
};

struct nx_dirent64 {
    unsigned long d_ino;
    long d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[];
};

static const char *err_text(long err)
{
    switch (-err) {
    case NX_EACCES: return "Permission denied";
    case NX_ENOENT: return "No such file or directory";
    case NX_ENOTDIR: return "Not a directory";
    case NX_EISDIR: return "Is a directory";
    case NX_EPERM: return "Operation not permitted";
    case NX_ENOTEMPTY: return "Directory not empty";
    case NX_EEXIST: return "File exists";
    case NX_EBADF: return "Bad file descriptor";
    case NX_EINVAL: return "Invalid argument";
    case NX_ENOMEM: return "Out of memory";
    default: return "error";
    }
}

static void print_err(const char *prefix, const char *arg, long err)
{
    nx_puts_fd(1, prefix);
    if (arg != NULL) {
        nx_puts_fd(1, ": ");
        nx_puts_fd(1, arg);
    }
    nx_puts_fd(1, ": ");
    nx_puts_fd(1, err_text(err));
    nx_puts_fd(1, "\n");
}

static void print_num(const char *label, long value)
{
    nx_puts_fd(1, label);
    nx_put_ulong_fd(1, (unsigned long)value);
}

static int cmd_echo(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        if (i > 1)
            nx_puts_fd(1, " ");
        nx_puts_fd(1, argv[i]);
    }
    nx_puts_fd(1, "\n");
    return 0;
}

static int cmd_id(const struct nx_shell_state *sh, int argc)
{
    (void)argc;
    print_num("uid=", nx_getuid());
    print_num(" gid=", nx_getgid());
    nx_puts_fd(1, " user=");
    nx_puts_fd(1, sh->user);
    nx_puts_fd(1, "\n");
    return 0;
}

static int cmd_uname(void)
{
    struct nx_utsname uts;

    if (nx_syscall1(NX_SYS_uname, (long)&uts) != 0) {
        nx_puts_fd(1, "uname: failed\n");
        return 1;
    }
    nx_puts_fd(1, uts.sysname);
    nx_puts_fd(1, " ");
    nx_puts_fd(1, uts.release);
    nx_puts_fd(1, " ");
    nx_puts_fd(1, uts.machine);
    nx_puts_fd(1, "\n");
    return 0;
}

static int cmd_cat(int argc, char **argv)
{
    int i;
    int status = 0;

    if (argc < 2) {
        nx_puts_fd(1, "usage: cat <file>...\n");
        return 1;
    }
    for (i = 1; i < argc; i++) {
        long fd = nx_syscall3(NX_SYS_open, (long)argv[i],
                              NX_O_RDONLY | NX_O_CLOEXEC, 0);
        char buf[512];

        if (fd < 0) {
            print_err("cat", argv[i], fd);
            status = 1;
            continue;
        }
        for (;;) {
            long r = nx_syscall3(NX_SYS_read, fd, (long)buf, (long)sizeof(buf));

            if (r == -NX_EINTR)
                continue;
            if (r < 0) {
                print_err("cat", argv[i], r);
                status = 1;
                break;
            }
            if (r == 0)
                break;
            if (nx_write_all(1, buf, (nx_ulong)r) != 0) {
                status = 1;
                break;
            }
        }
        nx_close((int)fd);
    }
    return status;
}

static int cmd_ls(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : ".";
    long fd = nx_syscall3(NX_SYS_open, (long)path,
                          NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC, 0);
    char buf[1024];

    if (fd < 0) {
        print_err("ls", path, fd);
        return 1;
    }
    for (;;) {
        long n = nx_syscall3(NX_SYS_getdents64, fd, (long)buf, (long)sizeof(buf));
        long off = 0;

        if (n == -NX_EINTR)
            continue;
        if (n < 0) {
            print_err("ls", path, n);
            nx_close((int)fd);
            return 1;
        }
        if (n == 0)
            break;
        while (off < n) {
            struct nx_dirent64 *d = (struct nx_dirent64 *)(buf + off);

            if (d->d_reclen == 0)
                break;
            if (nx_strcmp(d->d_name, ".") != 0 && nx_strcmp(d->d_name, "..") != 0) {
                nx_puts_fd(1, d->d_name);
                nx_puts_fd(1, "\n");
            }
            off += (long)d->d_reclen;
        }
    }
    nx_close((int)fd);
    return 0;
}

static int cmd_mkdir(int argc, char **argv)
{
    int i;
    int status = 0;

    if (argc < 2) {
        nx_puts_fd(1, "usage: mkdir <dir>...\n");
        return 1;
    }
    for (i = 1; i < argc; i++) {
        long r = nx_mkdir(argv[i], 0755);

        if (r != 0) {
            print_err("mkdir", argv[i], -NX_EEXIST);
            status = 1;
        }
    }
    return status;
}

static int cmd_rm(int argc, char **argv)
{
    int i;
    int status = 0;

    if (argc < 2) {
        nx_puts_fd(1, "usage: rm <file>...\n");
        return 1;
    }
    for (i = 1; i < argc; i++) {
        long r = nx_syscall1(NX_SYS_unlink, (long)argv[i]);

        if (r < 0) {
            print_err("rm", argv[i], r);
            status = 1;
        }
    }
    return status;
}

static int run_builtin(const struct nx_shell_state *sh, int argc, char **argv,
                       int *should_exit)
{
    const char *cmd = argv[0];

    *should_exit = 0;
    if (nx_strcmp(cmd, "exit") == 0 || nx_strcmp(cmd, "logout") == 0) {
        *should_exit = 1;
        return 0;
    }
    if (nx_strcmp(cmd, "help") == 0) {
        nx_puts_fd(1,
            "NEXORA shell built-ins:\n"
            "  help echo id whoami uname pwd cd ls cat mkdir rm clear exit\n"
            "External commands are resolved from /usr/bin, /sbin, /usr/sbin, /bin.\n");
        return 0;
    }
    if (nx_strcmp(cmd, "echo") == 0)
        return cmd_echo(argc, argv);
    if (nx_strcmp(cmd, "id") == 0)
        return cmd_id(sh, argc);
    if (nx_strcmp(cmd, "whoami") == 0) {
        nx_puts_fd(1, sh->user);
        nx_puts_fd(1, "\n");
        return 0;
    }
    if (nx_strcmp(cmd, "uname") == 0)
        return cmd_uname();
    if (nx_strcmp(cmd, "pwd") == 0) {
        char cwd[256];

        if (nx_getcwd(cwd, sizeof(cwd)) > 0) {
            nx_puts_fd(1, cwd);
            nx_puts_fd(1, "\n");
            return 0;
        }
        nx_puts_fd(1, "pwd: failed\n");
        return 1;
    }
    if (nx_strcmp(cmd, "cd") == 0) {
        const char *target = argc > 1 ? argv[1] : sh->home;
        long r = nx_chdir(target);

        if (r < 0) {
            print_err("cd", target, r);
            return 1;
        }
        return 0;
    }
    if (nx_strcmp(cmd, "ls") == 0)
        return cmd_ls(argc, argv);
    if (nx_strcmp(cmd, "cat") == 0)
        return cmd_cat(argc, argv);
    if (nx_strcmp(cmd, "mkdir") == 0)
        return cmd_mkdir(argc, argv);
    if (nx_strcmp(cmd, "rm") == 0)
        return cmd_rm(argc, argv);
    if (nx_strcmp(cmd, "clear") == 0) {
        nx_puts_fd(1, "\033[2J\033[H");
        return 0;
    }
    return -1;
}

static int has_slash(const char *s)
{
    while (*s != '\0') {
        if (*s == '/')
            return 1;
        s++;
    }
    return 0;
}

static void run_external(const struct nx_shell_state *sh, int argc, char **argv)
{
    static const char *prefixes[] = {
        "/usr/bin/", "/sbin/", "/usr/sbin/", "/bin/"
    };
    long pid = nx_fork();
    int status = 0;

    if (pid == 0) {
        char home_env[160];
        char user_env[48];
        nx_ulong pos;

        pos = 0;
        nx_append(home_env, sizeof(home_env), &pos, "HOME=");
        nx_append(home_env, sizeof(home_env), &pos, sh->home);
        pos = 0;
        nx_append(user_env, sizeof(user_env), &pos, "USER=");
        nx_append(user_env, sizeof(user_env), &pos, sh->user);

        {
            char *const envp[] = {
                (char *)"PATH=/usr/bin:/sbin:/usr/sbin:/bin",
                home_env,
                user_env,
                (char *)"TERM=linux",
                NULL
            };
            char path[160];
            int i;

            if (has_slash(argv[0])) {
                (void)nx_execve(argv[0], argv, envp);
            } else {
                for (i = 0; i < (int)NX_ARRAY_LEN(prefixes); i++) {
                    nx_ulong p = 0;

                    nx_append(path, sizeof(path), &p, prefixes[i]);
                    nx_append(path, sizeof(path), &p, argv[0]);
                    (void)nx_execve(path, argv, envp);
                }
            }
        }
        (void)nx_syscall1(NX_SYS_exit, 127);
        for (;;)
            ;
    }
    (void)argc;
    if (pid < 0) {
        nx_puts_fd(1, "nexora-sh: fork failed\n");
        return;
    }
    for (;;) {
        long r = nx_wait4(pid, &status, 0);

        if (r == pid)
            break;
        if (r == -NX_EINTR)
            continue;
        break;
    }
    if (nx_wifexited(status) && nx_wexitstatus(status) == 127) {
        nx_puts_fd(1, "nexora-sh: ");
        nx_puts_fd(1, argv[0]);
        nx_puts_fd(1, ": command not found\n");
    }
}

static int split_args(char *line, char **argv, int max_args)
{
    int count = 0;
    char *p = line;

    while (*p != '\0' && count < max_args) {
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '\0')
            break;
        argv[count++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t')
            p++;
        if (*p != '\0')
            *p++ = '\0';
    }
    return count;
}

__attribute__((used, noreturn)) void sh_main(long argc, char **argv)
{
    const char *user = argc > 1 ? argv[1] : NULL;
    const char *home = argc > 2 ? argv[2] : "/";

    if (user == NULL || user[0] == '\0')
        user = nx_getuid() == 0 ? "root" : "user";
    if (home == NULL || home[0] == '\0')
        home = "/";

    {
        const struct nx_shell_state sh = { user, home };
        char line[512];
        char *tokens[16];

        nx_puts_fd(1, "NEXORA-SH: session user=");
        nx_puts_fd(1, user);
        print_num(" uid=", nx_getuid());
        print_num(" gid=", nx_getgid());
        nx_puts_fd(1, " cwd=");
        {
            char cwd[256];

            if (nx_getcwd(cwd, sizeof(cwd)) > 0)
                nx_puts_fd(1, cwd);
            else
                nx_puts_fd(1, home);
        }
        nx_puts_fd(1, "\n");

        for (;;) {
            char cwd[256];
            int count;
            int should_exit = 0;
            int rc;

            if (nx_getcwd(cwd, sizeof(cwd)) < 0)
                (void)nx_strlcpy(cwd, home, sizeof(cwd));
            nx_puts_fd(1, user);
            nx_puts_fd(1, "@nexora:");
            nx_puts_fd(1, cwd);
            nx_puts_fd(1, nx_getuid() == 0 ? "# " : "$ ");

            (void)nx_read_line_wait(0, line, sizeof(line));
            count = split_args(line, tokens, (int)NX_ARRAY_LEN(tokens) - 1);
            tokens[count] = NULL;
            if (count == 0)
                continue;

            rc = run_builtin(&sh, count, tokens, &should_exit);
            if (rc == -1)
                run_external(&sh, count, tokens);
            if (should_exit)
                break;
        }
        nx_puts_fd(1, "NEXORA-SH: session ended\n");
    }
    (void)nx_syscall1(NX_SYS_exit, 0);
    for (;;)
        ;
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call sh_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
