/*
 * MAWAX / Mawax OS - mawax-netd (Phase 7B)
 *
 * Freestanding privileged network daemon spawned by PID 1 immediately BEFORE
 * PID 1 installs the userland default-deny seccomp-BPF filter:
 *   - Discovers non-loopback Ethernet interfaces in /sys/class/net
 *   - Respects /etc/mawax/network.conf (airplane=1 disables interfaces)
 *   - Brings interface up via SIOCSIFFLAGS
 *   - Runs RFC 2131 DHCPv4 (DISCOVER -> OFFER -> REQUEST -> ACK)
 *   - Configures IPv4 address (SIOCSIFADDR), netmask (SIOCSIFNETMASK),
 *     default gateway (SIOCADDRT), /etc/resolv.conf, and /run/mawax/net.state
 *   - Services IPC requests in /run/mawax/net.cmd ("renew", "resolve <host>")
 *     using a real RFC 1035 UDP DNS A-record resolver, writing results to
 *     /run/mawax/net.reply
 *
 * Raw Linux x86_64 syscalls only; no libc.
 */

#include "mawax_user.h"

#define NET_CONF   "/etc/mawax/network.conf"
#define NET_STATE  "/run/mawax/net.state"
#define NET_CMD    "/run/mawax/net.cmd"
#define NET_REPLY  "/run/mawax/net.reply"
#define NET_FETCH  "/run/mawax/net.fetch"
#define RESOLV_CNF "/etc/resolv.conf"

#define NX_AF_INET       2
#define NX_SOCK_STREAM   1
#define NX_SOCK_DGRAM    2
#define NX_IPPROTO_TCP   6
#define NX_IPPROTO_UDP   17
#define NX_SOL_SOCKET    1
#define NX_SO_REUSEADDR  2
#define NX_SO_BROADCAST  6
#define NX_SO_BINDTODEV  25

#define NX_SIOCADDRT       0x890BUL
#define NX_SIOCGIFFLAGS    0x8913UL
#define NX_SIOCSIFFLAGS    0x8914UL
#define NX_SIOCSIFADDR     0x8916UL
#define NX_SIOCSIFNETMASK  0x891CUL

#define NX_IFF_UP          0x0001
#define NX_IFF_RUNNING     0x0040
#define NX_RTF_UP          0x0001
#define NX_RTF_GATEWAY     0x0002

struct nx_dirent64 {
    unsigned long d_ino;
    long d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[];
};

struct nx_sockaddr_in {
    uint16_t sin_family;
    uint16_t sin_port;
    uint32_t sin_addr;
    unsigned char sin_zero[8];
};

struct nx_ifreq {
    char ifr_name[16];
    union {
        struct nx_sockaddr_in addr;
        short flags;
        unsigned char pad[24];
    } u;
};

/* Linux x86_64 struct rtentry */
struct nx_rtentry {
    unsigned long rt_pad1;
    struct nx_sockaddr_in rt_dst;
    struct nx_sockaddr_in rt_gateway;
    struct nx_sockaddr_in rt_genmask;
    unsigned short rt_flags;
    short rt_pad2;
    unsigned long rt_pad3;
    unsigned char rt_tos;
    unsigned char rt_class;
    short rt_pad4[3];
    short rt_metric;
    char *rt_dev;
    unsigned long rt_mtu;
    unsigned long rt_window;
    unsigned short rt_irtt;
};

static uint16_t htons16(uint16_t v)
{
    return (uint16_t)((v >> 8) | (v << 8));
}

static uint32_t htonl32(uint32_t v)
{
    return ((v & 0x000000FFU) << 24) |
           ((v & 0x0000FF00U) << 8) |
           ((v & 0x00FF0000U) >> 8) |
           ((v & 0xFF000000U) >> 24);
}

static void ip_to_str(uint32_t ip_net, char *out, nx_ulong cap)
{
    unsigned char *b = (unsigned char *)&ip_net;
    nx_ulong pos = 0;
    out[0] = '\0';
    nx_append_ulong(out, cap, &pos, b[0]); nx_append(out, cap, &pos, ".");
    nx_append_ulong(out, cap, &pos, b[1]); nx_append(out, cap, &pos, ".");
    nx_append_ulong(out, cap, &pos, b[2]); nx_append(out, cap, &pos, ".");
    nx_append_ulong(out, cap, &pos, b[3]);
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static int parse_mac(const char *s, unsigned char mac[6])
{
    int i;
    for (i = 0; i < 6; i++) {
        int hi = hex_val(s[i * 3]);
        int lo = hex_val(s[i * 3 + 1]);
        if (hi < 0 || lo < 0) return -1;
        mac[i] = (unsigned char)((hi << 4) | lo);
    }
    return 0;
}

static int is_airplane_on(void)
{
    char buf[512];
    char *p;
    if (nx_read_file(NET_CONF, buf, sizeof(buf)) == 0)
        return 0;
    p = buf;
    while (*p) {
        char *e = p;
        while (*e && *e != '\n') e++;
        if (*e == '\n') *e++ = '\0';
        if (nx_startswith(p, "airplane="))
            return (p[9] == '1') ? 1 : 0;
        p = e;
    }
    return 0;
}

static int find_eth_iface(char *name_out, nx_ulong cap, unsigned char mac_out[6])
{
    char dents[2048];
    int dir_fd = nx_open("/sys/class/net", NX_O_RDONLY | NX_O_DIRECTORY | NX_O_CLOEXEC);
    if (dir_fd < 0) return -1;

    for (;;) {
        long n = nx_syscall3(NX_SYS_getdents64, dir_fd, (long)dents, sizeof(dents));
        long off = 0;
        if (n <= 0) break;
        while (off < n) {
            struct nx_dirent64 *d = (struct nx_dirent64 *)(dents + off);
            const char *nm = d->d_name;
            off += d->d_reclen;
            if (d->d_reclen == 0) break;
            if (nm[0] == '.' || nx_strcmp(nm, "lo") == 0 ||
                nx_startswith(nm, "hwsim") || nx_startswith(nm, "wlan"))
                continue;
            {
                char wpath[128], mpath[128], mbuf[32];
                nx_ulong p = 0;
                nx_append(wpath, sizeof(wpath), &p, "/sys/class/net/");
                nx_append(wpath, sizeof(wpath), &p, nm);
                nx_append(wpath, sizeof(wpath), &p, "/wireless");
                if (nx_is_dir(wpath)) continue; /* skip Wi-Fi for wired DHCP */

                p = 0;
                nx_append(mpath, sizeof(mpath), &p, "/sys/class/net/");
                nx_append(mpath, sizeof(mpath), &p, nm);
                nx_append(mpath, sizeof(mpath), &p, "/address");
                if (nx_read_file(mpath, mbuf, sizeof(mbuf)) >= 17 &&
                    parse_mac(mbuf, mac_out) == 0) {
                    (void)nx_strlcpy(name_out, nm, cap);
                    nx_close(dir_fd);
                    return 0;
                }
            }
        }
    }
    nx_close(dir_fd);
    return -1;
}

static int set_iface_up(const char *iface, int up)
{
    struct nx_ifreq ifr;
    int s = (int)nx_syscall3(NX_SYS_socket, NX_AF_INET, NX_SOCK_DGRAM, 0);
    if (s < 0) return -1;
    memset(&ifr, 0, sizeof(ifr));
    (void)nx_strlcpy(ifr.ifr_name, iface, sizeof(ifr.ifr_name));
    if (nx_ioctl(s, NX_SIOCGIFFLAGS, (unsigned long)&ifr) == 0) {
        if (up) ifr.u.flags |= (NX_IFF_UP | NX_IFF_RUNNING);
        else ifr.u.flags &= (short)~NX_IFF_UP;
        (void)nx_ioctl(s, NX_SIOCSIFFLAGS, (unsigned long)&ifr);
    }
    nx_close(s);
    return 0;
}

static int configure_ipv4(const char *iface, uint32_t ip, uint32_t mask, uint32_t gw)
{
    struct nx_ifreq ifr;
    struct nx_rtentry rt;
    int s = (int)nx_syscall3(NX_SYS_socket, NX_AF_INET, NX_SOCK_DGRAM, 0);
    if (s < 0) return -1;

    memset(&ifr, 0, sizeof(ifr));
    (void)nx_strlcpy(ifr.ifr_name, iface, sizeof(ifr.ifr_name));
    ifr.u.addr.sin_family = NX_AF_INET;
    ifr.u.addr.sin_addr = ip;
    if (nx_ioctl(s, NX_SIOCSIFADDR, (unsigned long)&ifr) < 0) {
        nx_close(s);
        return -1;
    }

    memset(&ifr, 0, sizeof(ifr));
    (void)nx_strlcpy(ifr.ifr_name, iface, sizeof(ifr.ifr_name));
    ifr.u.addr.sin_family = NX_AF_INET;
    ifr.u.addr.sin_addr = mask ? mask : htonl32(0xFFFFFF00U);
    (void)nx_ioctl(s, NX_SIOCSIFNETMASK, (unsigned long)&ifr);

    if (gw != 0) {
        memset(&rt, 0, sizeof(rt));
        rt.rt_dst.sin_family = NX_AF_INET;
        rt.rt_genmask.sin_family = NX_AF_INET;
        rt.rt_gateway.sin_family = NX_AF_INET;
        rt.rt_gateway.sin_addr = gw;
        rt.rt_flags = NX_RTF_UP | NX_RTF_GATEWAY;
        rt.rt_dev = (char *)iface;
        (void)nx_ioctl(s, NX_SIOCADDRT, (unsigned long)&rt);
    }

    nx_close(s);
    return 0;
}

struct dhcp_lease {
    uint32_t ip;
    uint32_t mask;
    uint32_t gw;
    uint32_t dns;
    uint32_t server_id;
};

static int parse_dhcp_options(const unsigned char *pkt, long len,
                              uint8_t *msg_type, struct dhcp_lease *lease)
{
    long i = 240;
    *msg_type = 0;
    if (len < 244) return -1;
    if (pkt[236] != 99 || pkt[237] != 130 || pkt[238] != 83 || pkt[239] != 99)
        return -1;

    while (i < len) {
        uint8_t opt = pkt[i++];
        if (opt == 0) continue;
        if (opt == 255) break;
        if (i >= len) break;
        {
            uint8_t olen = pkt[i++];
            if (i + olen > len) break;
            if (opt == 53 && olen >= 1) {
                *msg_type = pkt[i];
            } else if (opt == 1 && olen >= 4) {
                memcpy(&lease->mask, pkt + i, 4);
            } else if (opt == 3 && olen >= 4) {
                memcpy(&lease->gw, pkt + i, 4);
            } else if (opt == 6 && olen >= 4) {
                memcpy(&lease->dns, pkt + i, 4);
            } else if (opt == 54 && olen >= 4) {
                memcpy(&lease->server_id, pkt + i, 4);
            }
            i += olen;
        }
    }
    return 0;
}

static int run_dhcp(const char *iface, const unsigned char mac[6], struct dhcp_lease *out)
{
    int s, one = 1, attempt;
    struct nx_sockaddr_in local, bcast;
    unsigned char tx[300], rx[600];
    uint32_t xid = 0x4D575801U;

    memset(out, 0, sizeof(*out));
    (void)nx_getrandom(&xid, sizeof(xid));

    s = (int)nx_syscall3(NX_SYS_socket, NX_AF_INET, NX_SOCK_DGRAM, NX_IPPROTO_UDP);
    if (s < 0) return -1;

    (void)nx_syscall5(NX_SYS_setsockopt, s, NX_SOL_SOCKET, NX_SO_REUSEADDR,
                      (long)&one, sizeof(one));
    (void)nx_syscall5(NX_SYS_setsockopt, s, NX_SOL_SOCKET, NX_SO_BROADCAST,
                      (long)&one, sizeof(one));
    (void)nx_syscall5(NX_SYS_setsockopt, s, NX_SOL_SOCKET, NX_SO_BINDTODEV,
                      (long)iface, (long)nx_strlen(iface) + 1);

    memset(&local, 0, sizeof(local));
    local.sin_family = NX_AF_INET;
    local.sin_port = htons16(68);
    local.sin_addr = 0;
    if (nx_syscall3(NX_SYS_bind, s, (long)&local, sizeof(local)) < 0) {
        nx_close(s);
        return -1;
    }

    memset(&bcast, 0, sizeof(bcast));
    bcast.sin_family = NX_AF_INET;
    bcast.sin_port = htons16(67);
    bcast.sin_addr = 0xFFFFFFFFU;

    /* Step 1: DHCPDISCOVER -> DHCPOFFER */
    for (attempt = 0; attempt < 3; attempt++) {
        struct nx_pollfd pf;
        int opt = 240;
        memset(tx, 0, sizeof(tx));
        tx[0] = 1; /* BOOTREQUEST */
        tx[1] = 1; /* Ethernet */
        tx[2] = 6; /* MAC len */
        memcpy(tx + 4, &xid, 4);
        tx[10] = 0x80; /* Broadcast flag */
        memcpy(tx + 28, mac, 6);
        tx[236] = 99; tx[237] = 130; tx[238] = 83; tx[239] = 99;
        tx[opt++] = 53; tx[opt++] = 1; tx[opt++] = 1; /* DISCOVER */
        tx[opt++] = 55; tx[opt++] = 3; tx[opt++] = 1; tx[opt++] = 3; tx[opt++] = 6;
        tx[opt++] = 255;

        (void)nx_syscall6(NX_SYS_sendto, s, (long)tx, sizeof(tx), 0,
                          (long)&bcast, sizeof(bcast));

        pf.fd = s;
        pf.events = NX_POLLIN;
        if (nx_poll(&pf, 1, 1200) > 0) {
            long n = nx_syscall6(NX_SYS_recvfrom, s, (long)rx, sizeof(rx), 0, 0, 0);
            uint8_t mtype = 0;
            uint32_t rxid = 0;
            if (n >= 244) {
                memcpy(&rxid, rx + 4, 4);
                if (rx[0] == 2 && rxid == xid &&
                    parse_dhcp_options(rx, n, &mtype, out) == 0 && mtype == 2) {
                    memcpy(&out->ip, rx + 16, 4);
                    break;
                }
            }
        }
    }

    if (out->ip == 0) {
        nx_close(s);
        return -1;
    }

    /* Step 2: DHCPREQUEST -> DHCPACK */
    for (attempt = 0; attempt < 3; attempt++) {
        struct nx_pollfd pf;
        int opt = 240;
        memset(tx, 0, sizeof(tx));
        tx[0] = 1; tx[1] = 1; tx[2] = 6;
        memcpy(tx + 4, &xid, 4);
        tx[10] = 0x80;
        memcpy(tx + 28, mac, 6);
        tx[236] = 99; tx[237] = 130; tx[238] = 83; tx[239] = 99;
        tx[opt++] = 53; tx[opt++] = 1; tx[opt++] = 3; /* REQUEST */
        tx[opt++] = 50; tx[opt++] = 4; memcpy(tx + opt, &out->ip, 4); opt += 4;
        if (out->server_id != 0) {
            tx[opt++] = 54; tx[opt++] = 4; memcpy(tx + opt, &out->server_id, 4); opt += 4;
        }
        tx[opt++] = 55; tx[opt++] = 3; tx[opt++] = 1; tx[opt++] = 3; tx[opt++] = 6;
        tx[opt++] = 255;

        (void)nx_syscall6(NX_SYS_sendto, s, (long)tx, sizeof(tx), 0,
                          (long)&bcast, sizeof(bcast));

        pf.fd = s;
        pf.events = NX_POLLIN;
        if (nx_poll(&pf, 1, 1200) > 0) {
            long n = nx_syscall6(NX_SYS_recvfrom, s, (long)rx, sizeof(rx), 0, 0, 0);
            uint8_t mtype = 0;
            uint32_t rxid = 0;
            if (n >= 244) {
                memcpy(&rxid, rx + 4, 4);
                if (rx[0] == 2 && rxid == xid &&
                    parse_dhcp_options(rx, n, &mtype, out) == 0 && mtype == 5) {
                    memcpy(&out->ip, rx + 16, 4);
                    nx_close(s);
                    return 0;
                }
            }
        }
    }

    nx_close(s);
    return -1;
}

static int dns_resolve_a(uint32_t dns_ip, const char *host, uint32_t *ip_out)
{
    unsigned char q[256], r[512];
    struct nx_sockaddr_in dst;
    struct nx_pollfd pf;
    int s, qlen = 12, qdcount, ancount, i;
    const char *p = host;
    long n;

    if (dns_ip == 0 || !host || !host[0]) return -1;

    memset(q, 0, sizeof(q));
    q[0] = 0x4D; q[1] = 0x57; /* ID */
    q[2] = 0x01; q[3] = 0x00; /* Standard query, RD=1 */
    q[5] = 1;                 /* QDCOUNT=1 */

    while (*p) {
        const char *dot = p;
        int llen;
        while (*dot && *dot != '.') dot++;
        llen = (int)(dot - p);
        if (llen <= 0 || llen > 63 || qlen + 1 + llen + 6 >= (int)sizeof(q))
            return -1;
        q[qlen++] = (unsigned char)llen;
        memcpy(q + qlen, p, (nx_ulong)llen);
        qlen += llen;
        p = (*dot == '.') ? dot + 1 : dot;
    }
    q[qlen++] = 0;
    q[qlen++] = 0; q[qlen++] = 1; /* QTYPE=A */
    q[qlen++] = 0; q[qlen++] = 1; /* QCLASS=IN */

    s = (int)nx_syscall3(NX_SYS_socket, NX_AF_INET, NX_SOCK_DGRAM, NX_IPPROTO_UDP);
    if (s < 0) return -1;

    memset(&dst, 0, sizeof(dst));
    dst.sin_family = NX_AF_INET;
    dst.sin_port = htons16(53);
    dst.sin_addr = dns_ip;

    if (nx_syscall6(NX_SYS_sendto, s, (long)q, qlen, 0, (long)&dst, sizeof(dst)) < 0) {
        nx_close(s);
        return -1;
    }

    pf.fd = s;
    pf.events = NX_POLLIN;
    if (nx_poll(&pf, 1, 2000) <= 0) {
        nx_close(s);
        return -1;
    }
    n = nx_syscall6(NX_SYS_recvfrom, s, (long)r, sizeof(r), 0, 0, 0);
    nx_close(s);
    if (n < 12 || r[0] != 0x4D || r[1] != 0x57) return -1;
    if ((r[3] & 0x0F) != 0) return -1; /* RCODE != NOERROR */

    qdcount = ((int)r[4] << 8) | r[5];
    ancount = ((int)r[6] << 8) | r[7];
    {
        long off = 12;
        for (i = 0; i < qdcount; i++) {
            while (off < n && r[off] != 0) {
                if ((r[off] & 0xC0) == 0xC0) { off += 2; goto q_done; }
                off += 1 + r[off];
            }
            off++;
q_done:
            off += 4;
            if (off > n) return -1;
        }
        for (i = 0; i < ancount && off + 12 <= n; i++) {
            uint16_t rtype, rclass, rdlen;
            while (off < n && r[off] != 0) {
                if ((r[off] & 0xC0) == 0xC0) { off += 2; goto a_name_done; }
                off += 1 + r[off];
            }
            off++;
a_name_done:
            if (off + 10 > n) return -1;
            rtype = (uint16_t)(((uint16_t)r[off] << 8) | r[off + 1]);
            rclass = (uint16_t)(((uint16_t)r[off + 2] << 8) | r[off + 3]);
            rdlen = (uint16_t)(((uint16_t)r[off + 8] << 8) | r[off + 9]);
            off += 10;
            if (off + rdlen > n) return -1;
            if (rtype == 1 && rclass == 1 && rdlen == 4) {
                memcpy(ip_out, r + off, 4);
                return 0;
            }
            off += rdlen;
        }
    }
    return -1;
}

static int parse_ipv4(const char *s, uint32_t *out)
{
    unsigned char oct[4];
    int idx = 0;
    const char *p = s;
    for (idx = 0; idx < 4; idx++) {
        unsigned int v = 0;
        int any = 0;
        while (*p >= '0' && *p <= '9') {
            v = v * 10U + (unsigned int)(*p - '0');
            if (v > 255U) return -1;
            p++;
            any = 1;
        }
        if (!any) return -1;
        oct[idx] = (unsigned char)v;
        if (idx < 3) {
            if (*p != '.') return -1;
            p++;
        }
    }
    if (*p != '\0') return -1;
    memcpy(out, oct, 4);
    return 0;
}

static int http_fetch_tcp(uint32_t dns_ip, const char *host, uint16_t port,
                          const char *path, char *status_out, nx_ulong status_cap)
{
    static char rxbuf[8192];
    char req[384];
    struct nx_sockaddr_in dst;
    uint32_t ip = 0;
    nx_ulong rpos = 0, total = 0;
    int s, rounds = 0;

    if (parse_ipv4(host, &ip) != 0) {
        if (dns_ip == 0 || dns_resolve_a(dns_ip, host, &ip) != 0)
            return -1;
    }

    s = (int)nx_syscall3(NX_SYS_socket, NX_AF_INET, NX_SOCK_STREAM, NX_IPPROTO_TCP);
    if (s < 0) return -2;

    memset(&dst, 0, sizeof(dst));
    dst.sin_family = NX_AF_INET;
    dst.sin_port = htons16(port ? port : 80);
    dst.sin_addr = ip;

    if (nx_syscall3(NX_SYS_connect, s, (long)&dst, sizeof(dst)) < 0) {
        nx_close(s);
        return -3;
    }

    req[0] = '\0';
    nx_append(req, sizeof(req), &rpos, "GET ");
    nx_append(req, sizeof(req), &rpos, (path && path[0]) ? path : "/");
    nx_append(req, sizeof(req), &rpos, " HTTP/1.1\r\nHost: ");
    nx_append(req, sizeof(req), &rpos, host);
    nx_append(req, sizeof(req), &rpos, "\r\nUser-Agent: MawaxOS/1.0\r\nConnection: close\r\n\r\n");
    if (nx_write_all(s, req, rpos) != 0) {
        nx_close(s);
        return -4;
    }

    while (total + 1 < sizeof(rxbuf) && rounds++ < 30) {
        struct nx_pollfd pf;
        pf.fd = s;
        pf.events = NX_POLLIN;
        if (nx_poll(&pf, 1, 500) <= 0) break;
        {
            long n = nx_read(s, rxbuf + total, sizeof(rxbuf) - 1 - total);
            if (n <= 0) break;
            total += (nx_ulong)n;
        }
    }
    nx_close(s);
    rxbuf[total] = '\0';

    if (total == 0) return -5;
    (void)nx_write_file_atomic(NET_FETCH, rxbuf, total, 0644);
    {
        nx_ulong i = 0;
        while (i < total && i + 1 < status_cap && rxbuf[i] != '\r' && rxbuf[i] != '\n') {
            status_out[i] = rxbuf[i];
            i++;
        }
        status_out[i] = '\0';
    }
    return (int)total;
}

static void write_state(const char *status, const char *iface,
                        const struct dhcp_lease *lease)
{
    char buf[256], ip_s[24], mask_s[24], gw_s[24], dns_s[24];
    nx_ulong pos = 0;

    buf[0] = '\0';
    nx_append(buf, sizeof(buf), &pos, "status=");
    nx_append(buf, sizeof(buf), &pos, status);
    nx_append(buf, sizeof(buf), &pos, "\n");
    if (iface && iface[0]) {
        nx_append(buf, sizeof(buf), &pos, "iface=");
        nx_append(buf, sizeof(buf), &pos, iface);
        nx_append(buf, sizeof(buf), &pos, "\n");
    }
    if (lease && lease->ip != 0) {
        ip_to_str(lease->ip, ip_s, sizeof(ip_s));
        ip_to_str(lease->mask ? lease->mask : htonl32(0xFFFFFF00U), mask_s, sizeof(mask_s));
        nx_append(buf, sizeof(buf), &pos, "ip="); nx_append(buf, sizeof(buf), &pos, ip_s); nx_append(buf, sizeof(buf), &pos, "\n");
        nx_append(buf, sizeof(buf), &pos, "mask="); nx_append(buf, sizeof(buf), &pos, mask_s); nx_append(buf, sizeof(buf), &pos, "\n");
        if (lease->gw != 0) {
            ip_to_str(lease->gw, gw_s, sizeof(gw_s));
            nx_append(buf, sizeof(buf), &pos, "gw="); nx_append(buf, sizeof(buf), &pos, gw_s); nx_append(buf, sizeof(buf), &pos, "\n");
        }
        if (lease->dns != 0) {
            char rbuf[64];
            nx_ulong rpos = 0;
            ip_to_str(lease->dns, dns_s, sizeof(dns_s));
            nx_append(buf, sizeof(buf), &pos, "dns="); nx_append(buf, sizeof(buf), &pos, dns_s); nx_append(buf, sizeof(buf), &pos, "\n");
            rbuf[0] = '\0';
            nx_append(rbuf, sizeof(rbuf), &rpos, "nameserver ");
            nx_append(rbuf, sizeof(rbuf), &rpos, dns_s);
            nx_append(rbuf, sizeof(rbuf), &rpos, "\n");
            (void)nx_write_file_atomic(RESOLV_CNF, rbuf, rpos, 0644);
        }
    }
    (void)nx_write_file_atomic(NET_STATE, buf, pos, 0644);
}

static void bring_up_and_dhcp(char *iface, nx_ulong cap, struct dhcp_lease *lease)
{
    unsigned char mac[6];
    iface[0] = '\0';
    memset(lease, 0, sizeof(*lease));

    if (is_airplane_on()) {
        if (find_eth_iface(iface, cap, mac) == 0)
            (void)set_iface_up(iface, 0);
        write_state("airplane-off", iface, NULL);
        return;
    }
    if (find_eth_iface(iface, cap, mac) != 0) {
        write_state("no-nic", NULL, NULL);
        return;
    }
    (void)set_iface_up(iface, 1);
    nx_sleep_ms(150);
    if (run_dhcp(iface, mac, lease) == 0 &&
        configure_ipv4(iface, lease->ip, lease->mask, lease->gw) == 0) {
        write_state("connected", iface, lease);
    } else {
        write_state("dhcp-failed", iface, NULL);
    }
}

static void netd_log(const char *msg)
{
    int fd = nx_open("/dev/console", NX_O_WRONLY | NX_O_NOCTTY | NX_O_CLOEXEC);
    if (fd >= 0) {
        nx_puts_fd(fd, "mawax-netd: ");
        nx_puts_fd(fd, msg);
        nx_puts_fd(fd, "\n");
        nx_close(fd);
    }
}

__attribute__((used)) void mawax_main(long argc, char **argv)
{
    char iface[32];
    struct dhcp_lease lease;

    (void)argc;
    (void)argv;
    (void)nx_setsid();
    (void)nx_mkdir("/run", 0755);
    (void)nx_mkdir("/run/mawax", 0777);
    (void)nx_syscall2(NX_SYS_chmod, (long)"/run/mawax", 0777);

    netd_log("starting dhcp/dns service");
    bring_up_and_dhcp(iface, sizeof(iface), &lease);
    if (lease.ip != 0) {
        char msg[96], ip_s[24];
        nx_ulong pos = 0;
        ip_to_str(lease.ip, ip_s, sizeof(ip_s));
        msg[0] = '\0';
        nx_append(msg, sizeof(msg), &pos, "dhcp connected iface=");
        nx_append(msg, sizeof(msg), &pos, iface);
        nx_append(msg, sizeof(msg), &pos, " ip=");
        nx_append(msg, sizeof(msg), &pos, ip_s);
        netd_log(msg);
    } else {
        netd_log(iface[0] ? "dhcp not acquired (waiting)" : "no ethernet nic");
    }

    for (;;) {
        char cmd[128];
        if (nx_read_file(NET_CMD, cmd, sizeof(cmd)) > 0) {
            (void)nx_unlink(NET_CMD);
            (void)nx_trim_trailing(cmd, nx_strlen(cmd));
            if (nx_strcmp(cmd, "renew") == 0) {
                bring_up_and_dhcp(iface, sizeof(iface), &lease);
                (void)nx_write_file_atomic(NET_REPLY, "OK renewed\n", 11, 0644);
            } else if (nx_startswith(cmd, "resolve ")) {
                const char *host = cmd + 8;
                uint32_t ans = 0;
                char rep[128];
                nx_ulong pos = 0;
                rep[0] = '\0';
                if (lease.dns != 0 && dns_resolve_a(lease.dns, host, &ans) == 0) {
                    char ip_s[24];
                    ip_to_str(ans, ip_s, sizeof(ip_s));
                    nx_append(rep, sizeof(rep), &pos, "OK ");
                    nx_append(rep, sizeof(rep), &pos, host);
                    nx_append(rep, sizeof(rep), &pos, " ");
                    nx_append(rep, sizeof(rep), &pos, ip_s);
                    nx_append(rep, sizeof(rep), &pos, "\n");
                } else {
                    nx_append(rep, sizeof(rep), &pos, "ERR resolve failed\n");
                }
                (void)nx_write_file_atomic(NET_REPLY, rep, pos, 0644);
            } else if (nx_startswith(cmd, "fetch ")) {
                char host[96], path[128], stline[80], rep[192];
                uint16_t port = 80;
                const char *p = cmd + 6;
                nx_ulong hi = 0, pi = 0, rpos = 0;
                int bytes;
                while (*p == ' ') p++;
                while (*p && *p != ' ' && hi + 1 < sizeof(host)) host[hi++] = *p++;
                host[hi] = '\0';
                while (*p == ' ') p++;
                if (*p >= '0' && *p <= '9') {
                    unsigned int pv = 0;
                    while (*p >= '0' && *p <= '9') { pv = pv * 10U + (unsigned int)(*p - '0'); p++; }
                    if (pv > 0 && pv <= 65535U) port = (uint16_t)pv;
                    while (*p == ' ') p++;
                }
                while (*p && *p != ' ' && pi + 1 < sizeof(path)) path[pi++] = *p++;
                path[pi] = '\0';
                stline[0] = '\0';
                bytes = http_fetch_tcp(lease.dns, host, port, path[0] ? path : "/", stline, sizeof(stline));
                rep[0] = '\0';
                if (bytes > 0) {
                    nx_append(rep, sizeof(rep), &rpos, "OK ");
                    nx_append_ulong(rep, sizeof(rep), &rpos, (unsigned long)bytes);
                    nx_append(rep, sizeof(rep), &rpos, " ");
                    nx_append(rep, sizeof(rep), &rpos, stline);
                    nx_append(rep, sizeof(rep), &rpos, "\n");
                } else {
                    nx_append(rep, sizeof(rep), &rpos, "ERR fetch failed\n");
                }
                (void)nx_write_file_atomic(NET_REPLY, rep, rpos, 0644);
            } else if (nx_startswith(cmd, "https ")) {
                char host[96], port_s[12], path[128], rep[192];
                const char *p = cmd + 6;
                nx_ulong hi = 0, pi = 0, pti = 0;
                int insecure = 0, pfd[2];
                long pid;
                while (*p == ' ') p++;
                while (*p && *p != ' ' && hi + 1 < sizeof(host)) host[hi++] = *p++;
                host[hi] = '\0';
                while (*p == ' ') p++;
                while (*p >= '0' && *p <= '9' && pti + 1 < sizeof(port_s)) port_s[pti++] = *p++;
                port_s[pti] = '\0';
                if (!port_s[0]) (void)nx_strlcpy(port_s, "443", sizeof(port_s));
                while (*p == ' ') p++;
                while (*p && *p != ' ' && pi + 1 < sizeof(path)) path[pi++] = *p++;
                path[pi] = '\0';
                if (!path[0]) (void)nx_strlcpy(path, "/", sizeof(path));
                while (*p == ' ') p++;
                if (nx_strcmp(p, "--insecure-test") == 0) insecure = 1;

                if (nx_path_exists("/opt/mawax-runtime/bin/mawazos-https") &&
                    nx_pipe2(pfd, NX_O_CLOEXEC) == 0) {
                    pid = nx_fork();
                    if (pid == 0) {
                        char *argv[7];
                        char *envp[2] = { "PATH=/usr/bin:/bin", NULL };
                        argv[0] = "/opt/mawax-runtime/bin/mawazos-https";
                        argv[1] = host;
                        argv[2] = port_s;
                        argv[3] = path;
                        argv[4] = NET_FETCH;
                        argv[5] = insecure ? "--insecure-test" : NULL;
                        argv[6] = NULL;
                        if (pfd[1] != 1) (void)nx_dup2(pfd[1], 1);
                        if (pfd[1] != 2) (void)nx_dup2(pfd[1], 2);
                        (void)nx_syscall3(NX_SYS_fcntl, 1, NX_F_SETFD, 0);
                        (void)nx_syscall3(NX_SYS_fcntl, 2, NX_F_SETFD, 0);
                        if (pfd[0] > 2) nx_close(pfd[0]);
                        if (pfd[1] > 2) nx_close(pfd[1]);
                        (void)nx_execve(argv[0], argv, envp);
                        (void)nx_syscall1(NX_SYS_exit, 127);
                        for (;;) ;
                    }
                    nx_close(pfd[1]);
                    if (pid > 0) {
                        struct nx_pollfd pf;
                        int st = 0;
                        long n = 0;
                        pf.fd = pfd[0];
                        pf.events = NX_POLLIN;
                        if (nx_poll(&pf, 1, 8000) > 0)
                            n = nx_read(pfd[0], rep, sizeof(rep) - 1);
                        nx_close(pfd[0]);
                        (void)nx_wait4(pid, &st, 0);
                        if (n > 0) {
                            rep[n] = '\0';
                            (void)nx_write_file_atomic(NET_REPLY, rep, (nx_ulong)n, 0644);
                        } else {
                            (void)nx_write_file_atomic(NET_REPLY, "ERR https no output\n", 20, 0644);
                        }
                    } else {
                        nx_close(pfd[0]);
                        (void)nx_write_file_atomic(NET_REPLY, "ERR fork failed\n", 16, 0644);
                    }
                } else {
                    (void)nx_write_file_atomic(NET_REPLY, "ERR mawazos-https missing\n", 26, 0644);
                }
            }
        }
        nx_sleep_ms(iface[0] ? 250 : 1000);
    }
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
