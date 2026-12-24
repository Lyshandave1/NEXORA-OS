/*
 * NEXORA OS sample application - welcome (Phase 4)
 *
 * Freestanding NEXORA app built with the NEXORA SDK and executed under the
 * per-app sandbox profile /etc/nexora/apps/welcome.conf via:
 *   nexora-app run welcome
 *
 * The profile grants read/execute to its own binary and message directory,
 * and read/write to ~/.local/share/welcome. The app verifies that:
 *   - its message file is readable;
 *   - /etc/nexora/users.conf is denied by Landlock (EACCES);
 *   - socket(AF_INET, SOCK_STREAM, 0) is denied by the inherited + app
 *     seccomp-BPF filters (EPERM);
 *   - a state file can be written in its per-user writable directory.
 */

#include "nexora_app.h"

#define WELCOME_MESSAGE "/usr/share/nexora/apps/welcome/message.txt"
#define WELCOME_DENIED "/etc/nexora/users.conf"

__attribute__((noreturn)) static void welcome_exit(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

__attribute__((used, noreturn)) void welcome_main(long argc, char **argv,
                                                  char **envp)
{
    char message[256];
    nx_ulong mlen;
    const char *home;
    long fd;
    int denied_ok;
    int socket_blocked;
    int state_written = 0;
    int code = 0;
    char state_dir[400];
    char state_path[400];
    char state_line[160];
    nx_ulong pos;

    (void)argc;
    (void)argv;

    mlen = nx_read_file(WELCOME_MESSAGE, message, sizeof(message));
    if (mlen == 0) {
        nx_puts_fd(1, "NEXORA-WELCOME: error: cannot read message\n");
        welcome_exit(1);
    }
    nx_trim_trailing(message, mlen);

    /* Must be denied by Landlock even for uid 0. */
    fd = nx_syscall3(NX_SYS_open, (long)WELCOME_DENIED,
                     NX_O_RDONLY | NX_O_CLOEXEC, 0);
    if (fd >= 0)
        nx_close((int)fd);
    denied_ok = fd == -NX_EACCES;

    /* Must be denied by the inherited + per-app seccomp-BPF filters. */
    fd = nx_syscall3(NX_SYS_socket, 2 /* AF_INET */, 1 /* SOCK_STREAM */, 0);
    if (fd >= 0)
        nx_close((int)fd);
    socket_blocked = fd == -NX_EPERM;

    home = nx_env_get(envp, "HOME");
    if (home == NULL || home[0] != '/')
        home = "/tmp";
    pos = 0;
    nx_append(state_dir, sizeof(state_dir), &pos, home);
    nx_append(state_dir, sizeof(state_dir), &pos, "/.local/share/welcome");
    pos = 0;
    nx_append(state_path, sizeof(state_path), &pos, state_dir);
    nx_append(state_path, sizeof(state_path), &pos, "/state.txt");
    pos = 0;
    nx_append(state_line, sizeof(state_line), &pos, "welcome ");
    nx_append(state_line, sizeof(state_line), &pos, NEXORA_APP_VERSION);
    nx_append(state_line, sizeof(state_line), &pos,
              " ran under NEXORA sandbox\n");
    if (nx_write_file_atomic(state_path, state_line, nx_strlen(state_line),
                             0644) == 0)
        state_written = 1;

    nx_puts_fd(1, "NEXORA-WELCOME: version=");
    nx_puts_fd(1, NEXORA_APP_VERSION);
    nx_puts_fd(1, " message=");
    nx_puts_fd(1, message);
    nx_puts_fd(1, " denied=");
    nx_puts_fd(1, denied_ok ? "ok" : "unexpected");
    nx_puts_fd(1, " socket=");
    nx_puts_fd(1, socket_blocked ? "blocked" : "unexpected");
    nx_puts_fd(1, " state=");
    nx_puts_fd(1, state_written ? "written" : "failed");
    nx_puts_fd(1, "\n");

    if (!denied_ok || !socket_blocked || !state_written)
        code = 1;
    welcome_exit(code);
}

NEXORA_APP_ENTRY(welcome_main)
