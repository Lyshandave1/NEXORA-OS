/*
 * MAWAX OS - mawax-net (Phase 7)
 *
 * Freestanding connectivity & network policy manager:
 *   - Discovers network interfaces from /sys/class/net (Ethernet/Wi-Fi)
 *   - Reports Bluetooth hardware presence (/sys/class/bluetooth) gracefully
 *   - Reports Root CA trust store (/etc/mawax/certs/ca-bundle.crt) and
 *     hardware RTC (/sys/class/rtc/rtc0) status
 *   - Manages persistent /etc/mawax/network.conf (airplane mode, Ethernet
 *     mode, explicit per-app network allowlist) while preserving PID 1's
 *     default-deny seccomp-BPF network policy and zero-telemetry invariant
 *
 * Usage:
 *   mawax-net status
 *   mawax-net airplane <on|off>
 *   mawax-net policy <allow|deny> <app>
 *
 * Raw Linux x86_64 syscalls only; no libc.
 */

#include "mawax_user.h"

#define NET_CONF "/etc/mawax/network.conf"
#define CA_BUNDLE "/etc/mawax/certs/ca-bundle.crt"

struct nx_dirent64 {
    unsigned long d_ino;
    long d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[];
};

struct net_config {
    int airplane;
    char mode[16];
    char allow[256];
};

static void exit_now(int code)
{
    (void)nx_syscall1(NX_SYS_exit, code);
    for (;;)
        ;
}

static void load_config(struct net_config *cfg)
{
    char buf[1024];
    char *line;

    cfg->airplane = 0;
    (void)nx_strlcpy(cfg->mode, "dhcp", sizeof(cfg->mode));
    cfg->allow[0] = '\0';

    if (nx_read_file(NET_CONF, buf, sizeof(buf)) == 0)
        return;

    line = buf;
    while (*line != '\0') {
        char *end = line;
        while (*end != '\0' && *end != '\n')
            end++;
        if (*end == '\n')
            *end++ = '\0';

        if (nx_startswith(line, "airplane=")) {
            cfg->airplane = (line[9] == '1') ? 1 : 0;
        } else if (nx_startswith(line, "mode=")) {
            (void)nx_strlcpy(cfg->mode, line + 5, sizeof(cfg->mode));
        } else if (nx_startswith(line, "allow=")) {
            (void)nx_strlcpy(cfg->allow, line + 6, sizeof(cfg->allow));
        }
        line = end;
    }
}

static int save_config(const struct net_config *cfg)
{
    char buf[512];
    nx_ulong pos = 0;

    nx_append(buf, sizeof(buf), &pos, "# MAWAX OS network policy (Phase 7)\n");
    nx_append(buf, sizeof(buf), &pos, "policy=default-deny\n");
    nx_append(buf, sizeof(buf), &pos, "telemetry=off\n");
    nx_append(buf, sizeof(buf), &pos, "airplane=");
    nx_append(buf, sizeof(buf), &pos, cfg->airplane ? "1\n" : "0\n");
    nx_append(buf, sizeof(buf), &pos, "mode=");
    nx_append(buf, sizeof(buf), &pos, cfg->mode);
    nx_append(buf, sizeof(buf), &pos, "\nallow=");
    nx_append(buf, sizeof(buf), &pos, cfg->allow);
    nx_append(buf, sizeof(buf), &pos, "\n");

    if (nx_write_file_atomic(NET_CONF, buf, pos, 0644) != 0)
        return -1;
    nx_sync();
    return 0;
}

static int list_contains(const char *csv, const char *item)
{
    const char *p = csv;
    nx_ulong ilen = nx_strlen(item);

    while (*p != '\0') {
        const char *q = p;
        while (*q != '\0' && *q != ',')
            q++;
        if ((nx_ulong)(q - p) == ilen && nx_strncmp(p, item, ilen) == 0)
            return 1;
        p = (*q == ',') ? q + 1 : q;
    }
    return 0;
}

static void list_add(char *csv, nx_ulong cap, const char *item)
{
    nx_ulong pos;
    if (list_contains(csv, item))
        return;
    pos = nx_strlen(csv);
    if (pos > 0)
        nx_append(csv, cap, &pos, ",");
    nx_append(csv, cap, &pos, item);
}

static void list_remove(char *csv, nx_ulong cap, const char *item)
{
    char out[256];
    nx_ulong pos = 0;
    const char *p = csv;
    nx_ulong ilen = nx_strlen(item);

    out[0] = '\0';
    while (*p != '\0') {
        const char *q = p;
        while (*q != '\0' && *q != ',')
            q++;
        if (!((nx_ulong)(q - p) == ilen && nx_strncmp(p, item, ilen) == 0)) {
            if (pos > 0)
                nx_append(out, sizeof(out), &pos, ",");
            {
                char tok[64];
                nx_ulong n = (nx_ulong)(q - p);
                if (n >= sizeof(tok))
                    n = sizeof(tok) - 1;
                memcpy(tok, p, n);
                tok[n] = '\0';
                nx_append(out, sizeof(out), &pos, tok);
            }
        }
        p = (*q == ',') ? q + 1 : q;
    }
    (void)nx_strlcpy(csv, out, cap);
}

static void cmd_status(void)
{
    struct net_config cfg;
    char dents[4096];
    int dir_fd;
    int nic_count = 0;
    int wifi_count = 0;
    char rtc_date[32];
    char rtc_time[32];

    load_config(&cfg);
    nx_puts_fd(1, "MAWAX-NET: policy=default-deny telemetry=off airplane=");
    nx_puts_fd(1, cfg.airplane ? "on" : "off");
    nx_puts_fd(1, " mode=");
    nx_puts_fd(1, cfg.mode);
    nx_puts_fd(1, " allow=");
    nx_puts_fd(1, cfg.allow[0] ? cfg.allow : "none");
    nx_puts_fd(1, "\n");

    dir_fd = nx_open("/sys/class/net", NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
    if (dir_fd >= 0) {
        for (;;) {
            long n = nx_syscall3(NX_SYS_getdents64, dir_fd, (long)dents, sizeof(dents));
            long off = 0;
            if (n <= 0)
                break;
            while (off < n) {
                struct nx_dirent64 *d = (struct nx_dirent64 *)(dents + off);
                const char *name = d->d_name;
                off += d->d_reclen;
                if (name[0] == '.' || nx_strcmp(name, "lo") == 0)
                    continue;
                {
                    char p_state[128], p_mac[128], p_wifi[128];
                    char state[32], mac[32];
                    nx_ulong pos;
                    int is_wifi;

                    pos = 0;
                    nx_append(p_state, sizeof(p_state), &pos, "/sys/class/net/");
                    nx_append(p_state, sizeof(p_state), &pos, name);
                    nx_append(p_state, sizeof(p_state), &pos, "/operstate");
                    if (nx_read_file(p_state, state, sizeof(state)) > 0)
                        (void)nx_trim_trailing(state, nx_strlen(state));
                    else
                        (void)nx_strlcpy(state, "unknown", sizeof(state));

                    pos = 0;
                    nx_append(p_mac, sizeof(p_mac), &pos, "/sys/class/net/");
                    nx_append(p_mac, sizeof(p_mac), &pos, name);
                    nx_append(p_mac, sizeof(p_mac), &pos, "/address");
                    if (nx_read_file(p_mac, mac, sizeof(mac)) > 0)
                        (void)nx_trim_trailing(mac, nx_strlen(mac));
                    else
                        (void)nx_strlcpy(mac, "00:00:00:00:00:00", sizeof(mac));

                    pos = 0;
                    nx_append(p_wifi, sizeof(p_wifi), &pos, "/sys/class/net/");
                    nx_append(p_wifi, sizeof(p_wifi), &pos, name);
                    nx_append(p_wifi, sizeof(p_wifi), &pos, "/wireless");
                    is_wifi = nx_is_dir(p_wifi);
                    if (is_wifi)
                        wifi_count++;

                    nx_puts_fd(1, "MAWAX-NET: iface=");
                    nx_puts_fd(1, name);
                    nx_puts_fd(1, " type=");
                    nx_puts_fd(1, is_wifi ? "wifi" : "ethernet");
                    nx_puts_fd(1, " state=");
                    nx_puts_fd(1, cfg.airplane ? "airplane-off" : state);
                    nx_puts_fd(1, " mac=");
                    nx_puts_fd(1, mac);
                    nx_puts_fd(1, "\n");
                    nic_count++;
                }
            }
        }
        nx_close(dir_fd);
    }

    if (nic_count == 0)
        nx_puts_fd(1, "MAWAX-NET: iface=none\n");

    {
        char nstate[256];
        if (nx_read_file("/run/mawax/net.state", nstate, sizeof(nstate)) > 0) {
            char *p = nstate;
            nx_puts_fd(1, "MAWAX-NET: dhcp");
            while (*p) {
                char *e = p;
                while (*e && *e != '\n') e++;
                if (*e == '\n') *e++ = '\0';
                if (*p) {
                    nx_puts_fd(1, " ");
                    nx_puts_fd(1, p);
                }
                p = e;
            }
            nx_puts_fd(1, "\n");
        }
    }

    nx_puts_fd(1, "MAWAX-NET: wifi=");
    nx_puts_fd(1, wifi_count > 0 ? "available" : "unavailable");
    nx_puts_fd(1, " bluetooth=");
    nx_puts_fd(1, nx_is_dir("/sys/class/bluetooth/hci0") ? "available" : "unavailable");
    nx_puts_fd(1, " ca_store=");
    nx_puts_fd(1, nx_path_exists(CA_BUNDLE) ? "present" : "missing");

    if (nx_read_file("/sys/class/rtc/rtc0/date", rtc_date, sizeof(rtc_date)) > 0 &&
        nx_read_file("/sys/class/rtc/rtc0/time", rtc_time, sizeof(rtc_time)) > 0) {
        (void)nx_trim_trailing(rtc_date, nx_strlen(rtc_date));
        (void)nx_trim_trailing(rtc_time, nx_strlen(rtc_time));
        nx_puts_fd(1, " rtc=");
        nx_puts_fd(1, rtc_date);
        nx_puts_fd(1, "T");
        nx_puts_fd(1, rtc_time);
        nx_puts_fd(1, "Z\n");
    } else {
        nx_puts_fd(1, " rtc=unavailable\n");
    }
}

__attribute__((used)) void mawax_main(long argc, char **argv)
{
    struct net_config cfg;

    if (argc < 2 || nx_strcmp(argv[1], "status") == 0) {
        cmd_status();
        exit_now(0);
    }

    if (nx_strcmp(argv[1], "renew") == 0) {
        char rep[128];
        int waited = 0;
        (void)nx_unlink("/run/mawax/net.reply");
        if (nx_write_file_atomic("/run/mawax/net.cmd", "renew\n", 6, 0666) != 0) {
            nx_puts_fd(2, "MAWAX-NET: error: cannot contact mawax-netd\n");
            exit_now(1);
        }
        while (waited++ < 40) {
            nx_sleep_ms(100);
            if (nx_read_file("/run/mawax/net.reply", rep, sizeof(rep)) > 0) {
                nx_puts_fd(1, "MAWAX-NET: ");
                nx_puts_fd(1, rep);
                exit_now(0);
            }
        }
        nx_puts_fd(2, "MAWAX-NET: error: renew timed out\n");
        exit_now(1);
    }

    if (nx_strcmp(argv[1], "resolve") == 0 && argc == 3) {
        char req[128], rep[128];
        nx_ulong pos = 0;
        int waited = 0;
        req[0] = '\0';
        nx_append(req, sizeof(req), &pos, "resolve ");
        nx_append(req, sizeof(req), &pos, argv[2]);
        nx_append(req, sizeof(req), &pos, "\n");
        (void)nx_unlink("/run/mawax/net.reply");
        if (nx_write_file_atomic("/run/mawax/net.cmd", req, pos, 0666) != 0) {
            nx_puts_fd(2, "MAWAX-NET: error: cannot contact mawax-netd\n");
            exit_now(1);
        }
        while (waited++ < 25) {
            nx_sleep_ms(100);
            if (nx_read_file("/run/mawax/net.reply", rep, sizeof(rep)) > 0) {
                nx_puts_fd(1, "MAWAX-NET: ");
                nx_puts_fd(1, rep);
                exit_now(nx_startswith(rep, "OK ") ? 0 : 1);
            }
        }
        nx_puts_fd(2, "MAWAX-NET: error: dns resolve timed out\n");
        exit_now(1);
    }

    if (nx_strcmp(argv[1], "https") == 0 && argc >= 3) {
        char req[256], rep[256];
        nx_ulong pos = 0;
        int waited = 0;
        long i;
        req[0] = '\0';
        nx_append(req, sizeof(req), &pos, "https");
        for (i = 2; i < argc; i++) {
            nx_append(req, sizeof(req), &pos, " ");
            nx_append(req, sizeof(req), &pos, argv[i]);
        }
        nx_append(req, sizeof(req), &pos, "\n");
        (void)nx_unlink("/run/mawax/net.reply");
        if (nx_write_file_atomic("/run/mawax/net.cmd", req, pos, 0666) != 0) {
            nx_puts_fd(2, "MAWAX-NET: error: cannot contact mawax-netd\n");
            exit_now(1);
        }
        while (waited++ < 90) {
            nx_sleep_ms(100);
            if (nx_read_file("/run/mawax/net.reply", rep, sizeof(rep)) > 0) {
                nx_puts_fd(1, "MAWAX-NET: ");
                nx_puts_fd(1, rep);
                exit_now(nx_startswith(rep, "OK ") ? 0 : 1);
            }
        }
        nx_puts_fd(2, "MAWAX-NET: error: https timed out\n");
        exit_now(1);
    }

    if (nx_strcmp(argv[1], "fetch") == 0 && argc >= 3) {
        char req[256], rep[256];
        nx_ulong pos = 0;
        int waited = 0;
        req[0] = '\0';
        nx_append(req, sizeof(req), &pos, "fetch ");
        nx_append(req, sizeof(req), &pos, argv[2]);
        if (argc >= 4) { nx_append(req, sizeof(req), &pos, " "); nx_append(req, sizeof(req), &pos, argv[3]); }
        if (argc >= 5) { nx_append(req, sizeof(req), &pos, " "); nx_append(req, sizeof(req), &pos, argv[4]); }
        nx_append(req, sizeof(req), &pos, "\n");
        (void)nx_unlink("/run/mawax/net.reply");
        if (nx_write_file_atomic("/run/mawax/net.cmd", req, pos, 0666) != 0) {
            nx_puts_fd(2, "MAWAX-NET: error: cannot contact mawax-netd\n");
            exit_now(1);
        }
        while (waited++ < 50) {
            nx_sleep_ms(100);
            if (nx_read_file("/run/mawax/net.reply", rep, sizeof(rep)) > 0) {
                nx_puts_fd(1, "MAWAX-NET: ");
                nx_puts_fd(1, rep);
                exit_now(nx_startswith(rep, "OK ") ? 0 : 1);
            }
        }
        nx_puts_fd(2, "MAWAX-NET: error: fetch timed out\n");
        exit_now(1);
    }

    if (nx_strcmp(argv[1], "airplane") == 0 && argc == 3) {
        if (nx_geteuid() != 0) {
            nx_puts_fd(2, "MAWAX-NET: error: airplane mode requires root\n");
            exit_now(1);
        }
        load_config(&cfg);
        if (nx_strcmp(argv[2], "on") == 0)
            cfg.airplane = 1;
        else if (nx_strcmp(argv[2], "off") == 0)
            cfg.airplane = 0;
        else {
            nx_puts_fd(2, "MAWAX-NET: error: expected on or off\n");
            exit_now(2);
        }
        if (save_config(&cfg) != 0) {
            nx_puts_fd(2, "MAWAX-NET: error: cannot write network.conf\n");
            exit_now(1);
        }
        nx_puts_fd(1, "MAWAX-NET: airplane=");
        nx_puts_fd(1, cfg.airplane ? "on\n" : "off\n");
        exit_now(0);
    }

    if (nx_strcmp(argv[1], "policy") == 0 && argc == 4) {
        if (nx_geteuid() != 0) {
            nx_puts_fd(2, "MAWAX-NET: error: policy change requires root\n");
            exit_now(1);
        }
        load_config(&cfg);
        if (nx_strcmp(argv[2], "allow") == 0) {
            list_add(cfg.allow, sizeof(cfg.allow), argv[3]);
        } else if (nx_strcmp(argv[2], "deny") == 0) {
            list_remove(cfg.allow, sizeof(cfg.allow), argv[3]);
        } else {
            nx_puts_fd(2, "MAWAX-NET: error: expected allow or deny\n");
            exit_now(2);
        }
        if (save_config(&cfg) != 0) {
            nx_puts_fd(2, "MAWAX-NET: error: cannot write network.conf\n");
            exit_now(1);
        }
        nx_puts_fd(1, "MAWAX-NET: policy updated allow=");
        nx_puts_fd(1, cfg.allow[0] ? cfg.allow : "none");
        nx_puts_fd(1, "\n");
        exit_now(0);
    }

    nx_puts_fd(2, "usage: mawax-net status\n"
                  "       mawax-net airplane <on|off>\n"
                  "       mawax-net policy <allow|deny> <app>\n");
    exit_now(2);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ __volatile__(
        "xor %%rbp, %%rbp\n"
        "mov (%%rsp), %%rdi\n"
        "lea 8(%%rsp), %%rsi\n"
        "and $-16, %%rsp\n"
        "call mawax_main\n"
        "1: jmp 1b\n"
        :
        :
        : "rdi", "rsi");
}
