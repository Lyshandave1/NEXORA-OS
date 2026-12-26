/*
 * NEXORA OS - freestanding NXUI2 signed TypeScript UI bundle verifier (Phase 8)
 *
 * Verifies Ed25519 signature (pinned TweetNaCl) + BLAKE2b-256 payload digest
 * against /etc/nexora/update.pub and parses 8 accent themes, 4 layered
 * ribbon-wave wallpapers, and 10 System Settings categories with zero libc.
 */

#ifndef NEXORA_UIBUNDLE_H
#define NEXORA_UIBUNDLE_H

#include "nexora_user.h"
#include <blake2.h>
#include <tweetnacl.h>

#define NX_UI_SIG_LEN 64UL
#define NX_UI_HDR_LEN 64UL
#define NX_UI_MAX_SIZE 4096UL
#define NX_UI_THEMES 8U
#define NX_UI_WALLS 4U
#define NX_UI_CATS 10U
#define NX_UI_PUBKEY_PATH "/etc/nexora/update.pub"
#define NX_UI_DEFAULT_BUNDLE "/usr/share/nexora/ui/nexora-desktop.nxui"

struct nx_ui_theme {
    char name[16];
    unsigned int accent_rgb;
    unsigned int dim_rgb;
};

struct nx_ui_wallpaper {
    char name[24];
    unsigned int sky_top;
    unsigned int sky_bot;
    unsigned int wave1;
    unsigned int wave2;
    unsigned int wave3;
    unsigned int wave4;
};

struct nx_ui_category {
    char title[32];
    unsigned int icon_rgb;
};

struct nx_ui_bundle {
    int loaded;
    unsigned int ver_major;
    unsigned int ver_minor;
    struct nx_ui_theme themes[NX_UI_THEMES];
    struct nx_ui_wallpaper walls[NX_UI_WALLS];
    struct nx_ui_category cats[NX_UI_CATS];
};

void clear_internal_memory(void *v, size_t n)
{
    volatile unsigned char *p = (volatile unsigned char *)v;
    if (p == NULL)
        return;
    while (n-- > 0)
        *p++ = 0;
}

static inline unsigned int nx_ui_be32(const unsigned char *p)
{
    return ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) |
           ((unsigned int)p[2] << 8) | (unsigned int)p[3];
}

static inline int nx_ui_hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int nx_ui_load_pubkey(const char *path, unsigned char pk[32])
{
    char buf[96];
    nx_ulong len = nx_read_file(path, buf, sizeof(buf));
    int i;

    if (len < 64)
        return -1;
    for (i = 0; i < 32; i++) {
        int hi = nx_ui_hexval(buf[i * 2]);
        int lo = nx_ui_hexval(buf[i * 2 + 1]);
        if (hi < 0 || lo < 0)
            return -1;
        pk[i] = (unsigned char)((hi << 4) | lo);
    }
    return 0;
}

static int nx_ui_load_verified(const char *path, struct nx_ui_bundle *out)
{
    static unsigned char raw[NX_UI_MAX_SIZE];
    static unsigned char opened[NX_UI_MAX_SIZE];
    unsigned char pk[32];
    unsigned char digest[32];
    unsigned long long mlen = 0;
    int fd;
    long n;
    const unsigned char *hdr;
    const unsigned char *pay;
    unsigned int t_cnt, w_cnt, c_cnt, plen;
    unsigned int i;

    memset(out, 0, sizeof(*out));
    if (nx_ui_load_pubkey(NX_UI_PUBKEY_PATH, pk) != 0)
        return -1;

    fd = nx_open(path, NX_O_RDONLY | NX_O_CLOEXEC);
    if (fd < 0)
        return -1;
    n = nx_read(fd, raw, sizeof(raw));
    nx_close(fd);
    if (n < (long)(NX_UI_SIG_LEN + NX_UI_HDR_LEN))
        return -2;

    if (crypto_sign_open(opened, &mlen, raw, (unsigned long long)n, pk) != 0)
        return -3;
    if (mlen < NX_UI_HDR_LEN)
        return -4;

    hdr = opened;
    if (memcmp(hdr, "NXUI2\n\0\0", 8) != 0)
        return -4;

    out->ver_major = nx_ui_be32(hdr + 8);
    out->ver_minor = nx_ui_be32(hdr + 12);
    t_cnt = nx_ui_be32(hdr + 16);
    w_cnt = nx_ui_be32(hdr + 20);
    c_cnt = nx_ui_be32(hdr + 24);
    plen  = nx_ui_be32(hdr + 28);

    if (t_cnt != NX_UI_THEMES || w_cnt != NX_UI_WALLS || c_cnt != NX_UI_CATS ||
        plen != (NX_UI_THEMES * 24U + NX_UI_WALLS * 48U + NX_UI_CATS * 36U) ||
        mlen != (unsigned long long)(NX_UI_HDR_LEN + plen))
        return -4;

    pay = hdr + NX_UI_HDR_LEN;
    if (blake2b(digest, 32, pay, plen, NULL, 0) != 0)
        return -4;
    if (memcmp(digest, hdr + 32, 32) != 0)
        return -5;

    for (i = 0; i < NX_UI_THEMES; i++) {
        const unsigned char *r = pay + i * 24U;
        memcpy(out->themes[i].name, r, 16);
        out->themes[i].name[15] = '\0';
        out->themes[i].accent_rgb = nx_ui_be32(r + 16);
        out->themes[i].dim_rgb    = nx_ui_be32(r + 20);
    }
    pay += NX_UI_THEMES * 24U;

    for (i = 0; i < NX_UI_WALLS; i++) {
        const unsigned char *r = pay + i * 48U;
        memcpy(out->walls[i].name, r, 24);
        out->walls[i].name[23] = '\0';
        out->walls[i].sky_top = nx_ui_be32(r + 24);
        out->walls[i].sky_bot = nx_ui_be32(r + 28);
        out->walls[i].wave1   = nx_ui_be32(r + 32);
        out->walls[i].wave2   = nx_ui_be32(r + 36);
        out->walls[i].wave3   = nx_ui_be32(r + 40);
        out->walls[i].wave4   = nx_ui_be32(r + 44);
    }
    pay += NX_UI_WALLS * 48U;

    for (i = 0; i < NX_UI_CATS; i++) {
        const unsigned char *r = pay + i * 36U;
        memcpy(out->cats[i].title, r, 32);
        out->cats[i].title[31] = '\0';
        out->cats[i].icon_rgb  = nx_ui_be32(r + 32);
    }

    out->loaded = 1;
    return 0;
}

#endif /* NEXORA_UIBUNDLE_H */
