/*
 * NEXORA OS - heartbeat daemon service (Phase 2)
 *
 * Supervised long-running service used to prove that the NEXORA system
 * manager starts, tracks and can restart daemons. Once per second it
 * rewrites /run/nexora/heartbeat with a tick counter and its PID.
 *
 * Raw Linux x86_64 system calls only; no libc.
 */

#include "nexora_user.h"

#define PREFIX "NEXORA-HEARTBEAT"
#define HEARTBEAT_DIR "/run/nexora"
#define HEARTBEAT_PATH "/run/nexora/heartbeat"

__attribute__((noreturn, used)) void _start(void)
{
    struct nx_console con;
    char message[160];
    char data[64];
    nx_ulong pos = 0;
    unsigned long ticks = 0;
    long pid = nx_syscall1(NX_SYS_getpid, 0);

    nx_console_init(&con);
    /* Keep daemon logs on serial only so graphical Login/Desktop on tty0 stay clean. */
    if (con.display >= 0) {
        nx_close(con.display);
        con.display = -1;
    }

    pos = 0;
    nx_append(message, sizeof(message), &pos, PREFIX ": started pid=");
    nx_append_ulong(message, sizeof(message), &pos, (unsigned long)pid);
    nx_append(message, sizeof(message), &pos, "\n");
    nx_console_write(&con, message);

    (void)nx_syscall2(NX_SYS_mkdir, (long)HEARTBEAT_DIR, 0755);

    for (;;) {
        nx_ulong dpos = 0;

        ticks++;
        nx_append(data, sizeof(data), &dpos, "ticks=");
        nx_append_ulong(data, sizeof(data), &dpos, ticks);
        nx_append(data, sizeof(data), &dpos, " pid=");
        nx_append_ulong(data, sizeof(data), &dpos, (unsigned long)pid);
        nx_append(data, sizeof(data), &dpos, "\n");
        (void)nx_write_file(HEARTBEAT_PATH, data, dpos, 0644);
        nx_sleep_ms(1000);
    }
}
