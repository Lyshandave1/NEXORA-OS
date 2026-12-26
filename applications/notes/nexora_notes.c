/*
 * NEXORA OS - External Sandboxed GUI App: Notes (Phase 8 Surface IPC)
 *
 * Compiled with the NEXORA SDK (freestanding, zero libc) and launched under
 * nexora-app Landlock + seccomp confinement. Proves the app has NO direct
 * /dev/fb0, /etc/nexora/users.conf, or network socket access, and renders
 * its UI surface into $HOME/.local/share/nexora-ipc/notes.surface for the
 * desktop compositor to display in a Liquid-Glass window.
 */

#include "nexora_app.h"

static const char *find_home(char **envp)
{
    int i;
    for (i = 0; envp && envp[i] != NULL; i++) {
        if (nx_startswith(envp[i], "HOME="))
            return envp[i] + 5;
    }
    return "/tmp";
}

static void notes_exit(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;) ;
}

__attribute__((used)) static void notes_main(long argc, char **argv, char **envp)
{
    const char *home = find_home(envp);
    char surf_path[200];
    char note_buf[128];
    char out[768];
    nx_ulong pos = 0;
    int fb_fd, usr_fd;
    long sock_rc;

    (void)argc;
    (void)argv;

    fb_fd = nx_open("/dev/fb0", NX_O_RDWR | NX_O_CLOEXEC);
    if (fb_fd >= 0) nx_close(fb_fd);

    usr_fd = nx_open("/etc/nexora/users.conf", NX_O_RDONLY | NX_O_CLOEXEC);
    if (usr_fd >= 0) nx_close(usr_fd);

    sock_rc = nx_syscall3(NX_SYS_socket, 2, 1, 0); /* AF_INET, SOCK_STREAM */

    if (nx_read_file("/usr/share/nexora/apps/notes/note.txt", note_buf, sizeof(note_buf)) > 0)
        (void)nx_trim_trailing(note_buf, nx_strlen(note_buf));
    else
        (void)nx_strlcpy(note_buf, "NEXORA Notes", sizeof(note_buf));

    pos = 0;
    nx_append(surf_path, sizeof(surf_path), &pos, home);
    nx_append(surf_path, sizeof(surf_path), &pos, "/.local/share/nexora-ipc/notes.surface");

    pos = 0;
    nx_append(out, sizeof(out), &pos, "NXSURF1\n");
    nx_append(out, sizeof(out), &pos, "title=Notes (External Sandboxed GUI)\n");
    nx_append(out, sizeof(out), &pos, "line=");
    nx_append(out, sizeof(out), &pos, note_buf);
    nx_append(out, sizeof(out), &pos, "\nline=Direct /dev/fb0 access: ");
    nx_append(out, sizeof(out), &pos, fb_fd < 0 ? "BLOCKED (Landlock)" : "ALLOWED");
    nx_append(out, sizeof(out), &pos, "\nline=Direct /etc/nexora/users.conf: ");
    nx_append(out, sizeof(out), &pos, usr_fd < 0 ? "BLOCKED (Landlock)" : "ALLOWED");
    nx_append(out, sizeof(out), &pos, "\nline=Network socket(AF_INET): ");
    nx_append(out, sizeof(out), &pos, sock_rc == -NX_EPERM ? "BLOCKED (seccomp EPERM)" : "ALLOWED");
    nx_append(out, sizeof(out), &pos, "\nline=Composited safely via NEXORA Surface IPC\n");

    if (nx_write_file_atomic(surf_path, out, pos, 0644) != 0) {
        nx_puts_fd(2, "NEXORA-NOTES-GUI: error: failed to write surface\n");
        notes_exit(1);
    }

    nx_puts_fd(1, "NEXORA-NOTES-GUI: surface written fb0=");
    nx_puts_fd(1, fb_fd < 0 ? "blocked" : "allowed");
    nx_puts_fd(1, " users=");
    nx_puts_fd(1, usr_fd < 0 ? "blocked" : "allowed");
    nx_puts_fd(1, " socket=");
    nx_puts_fd(1, sock_rc == -NX_EPERM ? "blocked" : "allowed");
    nx_puts_fd(1, "\n");
    notes_exit((fb_fd < 0 && usr_fd < 0 && sock_rc == -NX_EPERM) ? 0 : 1);
}

NEXORA_APP_ENTRY(notes_main)
