/*
 * NEXORA OS - supervision probe daemon service (Phase 2)
 *
 * Proves that the NEXORA system manager supervises daemon services and
 * restarts them when they exit:
 *   - attempt 1 logs its start, waits briefly, then exits cleanly
 *   - the manager reaps it, logs the exit and restarts it
 *   - attempt 2 logs its start and sleeps forever as a stable daemon
 *
 * The attempt counter lives in tmpfs (/run) so the probe runs on every boot.
 * Raw Linux x86_64 system calls only; no libc.
 */

#include "nexora_user.h"

#define PREFIX "NEXORA-RESTART-PROBE"
#define STATE_DIR "/run/nexora"
#define COUNT_PATH "/run/nexora/restart-probe-count"

static void report(const struct nx_console *con, const char *message)
{
    char line[256];
    nx_ulong pos = 0;

    nx_append(line, sizeof(line), &pos, PREFIX ": ");
    nx_append(line, sizeof(line), &pos, message);
    nx_append(line, sizeof(line), &pos, "\n");
    nx_console_write(con, line);
}

static void log_attempt(const struct nx_console *con, unsigned long attempt,
                        long pid, const char *suffix)
{
    char message[160];
    nx_ulong pos = 0;

    nx_append(message, sizeof(message), &pos, "start attempt=");
    nx_append_ulong(message, sizeof(message), &pos, attempt);
    nx_append(message, sizeof(message), &pos, " pid=");
    nx_append_ulong(message, sizeof(message), &pos, (unsigned long)pid);
    nx_append(message, sizeof(message), &pos, suffix);
    report(con, message);
}

__attribute__((noreturn, used)) void _start(void)
{
    struct nx_console con;
    char buf[64];
    unsigned long attempt = 0;
    nx_ulong pos = 0;
    long pid = nx_syscall1(NX_SYS_getpid, 0);

    nx_console_init(&con);
    /* Keep daemon logs on serial only so graphical Login/Desktop on tty0 stay clean. */
    if (con.display >= 0) {
        nx_close(con.display);
        con.display = -1;
    }
    (void)nx_syscall2(NX_SYS_mkdir, (long)STATE_DIR, 0755);

    if (nx_read_file(COUNT_PATH, buf, sizeof(buf)) > 0)
        (void)nx_parse_ulong(buf, &attempt);
    attempt++;

    buf[0] = '\0';
    nx_append_ulong(buf, sizeof(buf), &pos, attempt);
    nx_append(buf, sizeof(buf), &pos, "\n");
    (void)nx_write_file(COUNT_PATH, buf, pos, 0644);

    log_attempt(&con, attempt, pid, "");

    if (attempt == 1) {
        nx_sleep_ms(300);
        report(&con, "simulating daemon exit for supervisor restart test");
        nx_console_close(&con);
        (void)nx_syscall1(NX_SYS_exit, 0);
    }

    report(&con, "running stable after supervisor restart");
    for (;;)
        nx_sleep_ms(60000);
}
