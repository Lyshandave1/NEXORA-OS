/*
 * NEXORA OS - freestanding software framebuffer graphics (Phase 5)
 *
 * Header-only graphics helpers for NEXORA-owned freestanding programs.
 * Uses /dev/fb0 through the Linux fbdev ioctls (FBIOGET_VSCREENINFO /
 * FBIOGET_FSCREENINFO) and a shared mmap of the EFI/linear framebuffer.
 * All drawing is software rendering: no GPU, DRM, libc or third-party
 * graphics library is involved. Pixels are packed according to the
 * framebuffer bitfield description for 16/24/32 bpp modes.
 *
 * Included by exactly one translation unit per binary (nexora_user.h defines
 * the shared mem/string helpers).
 */

#ifndef NEXORA_GFX_H
#define NEXORA_GFX_H

#include "nexora_user.h"
#include "nexora_font5x7.h"

#ifndef NX_MAP_SHARED
#define NX_MAP_SHARED 0x01
#endif

#define NX_FBIOGET_VSCREENINFO 0x4600
#define NX_FBIOGET_FSCREENINFO 0x4602

struct nx_fb_bitfield {
    unsigned int offset;
    unsigned int length;
    unsigned int msb_right;
};

struct nx_fb_var_screeninfo {
    unsigned int xres;
    unsigned int yres;
    unsigned int xres_virtual;
    unsigned int yres_virtual;
    unsigned int xoffset;
    unsigned int yoffset;
    unsigned int bits_per_pixel;
    unsigned int grayscale;
    struct nx_fb_bitfield red;
    struct nx_fb_bitfield green;
    struct nx_fb_bitfield blue;
    struct nx_fb_bitfield transp;
    unsigned int nonstd;
    unsigned int activate;
    unsigned int height;
    unsigned int width;
    unsigned int accel_flags;
    unsigned int pixclock;
    unsigned int left_margin;
    unsigned int right_margin;
    unsigned int upper_margin;
    unsigned int lower_margin;
    unsigned int hsync_len;
    unsigned int vsync_len;
    unsigned int sync;
    unsigned int vmode;
    unsigned int rotate;
    unsigned int colorspace;
    unsigned int reserved[4];
};

struct nx_fb_fix_screeninfo {
    char id[16];
    unsigned long smem_start;
    unsigned int smem_len;
    unsigned int type;
    unsigned int type_aux;
    unsigned int visual;
    unsigned short xpanstep;
    unsigned short ypanstep;
    unsigned short ywrapstep;
    unsigned int line_length;
    unsigned long mmio_start;
    unsigned int mmio_len;
    unsigned int accel;
    unsigned short capabilities;
    unsigned short reserved[2];
};

struct nx_fb {
    int fd;
    int ready;
    int width;
    int height;
    int stride;
    int bpp;
    unsigned int line_length;
    unsigned char *mem;
    unsigned long map_len;
    struct nx_fb_var_screeninfo var;
};

#define NX_RGB(r, g, b) \
    ((((unsigned int)(r) & 0xFFU) << 16) | \
     (((unsigned int)(g) & 0xFFU) << 8) | \
     ((unsigned int)(b) & 0xFFU))

static inline unsigned int nx_gfx_mix(unsigned int a, unsigned int b, int t,
                                      int total)
{
    unsigned int ar = (a >> 16) & 0xFFU, ag = (a >> 8) & 0xFFU, ab = a & 0xFFU;
    unsigned int br = (b >> 16) & 0xFFU, bg = (b >> 8) & 0xFFU, bb = b & 0xFFU;
    unsigned int r, g, bl;

    if (total <= 0)
        return a;
    r = (ar * (unsigned int)(total - t) + br * (unsigned int)t) /
        (unsigned int)total;
    g = (ag * (unsigned int)(total - t) + bg * (unsigned int)t) /
        (unsigned int)total;
    bl = (ab * (unsigned int)(total - t) + bb * (unsigned int)t) /
         (unsigned int)total;
    return NX_RGB(r, g, bl);
}

static inline int nx_gfx_setup(struct nx_fb *fb, int fd)
{
    struct nx_fb_fix_screeninfo fix;
    struct nx_fb_var_screeninfo var;
    long mapped;
    unsigned long len;

    memset(fb, 0, sizeof(*fb));
    fb->fd = fd;
    memset(&var, 0, sizeof(var));
    memset(&fix, 0, sizeof(fix));
    if (nx_syscall3(NX_SYS_ioctl, fd, NX_FBIOGET_VSCREENINFO,
                    (long)&var) < 0 ||
        nx_syscall3(NX_SYS_ioctl, fd, NX_FBIOGET_FSCREENINFO,
                    (long)&fix) < 0) {
        fb->fd = -1;
        return -1;
    }
    if ((var.bits_per_pixel != 16 && var.bits_per_pixel != 24 &&
         var.bits_per_pixel != 32) ||
        var.xres == 0 || var.yres == 0 || fix.line_length == 0) {
        fb->fd = -1;
        return -1;
    }
    len = (unsigned long)fix.line_length * (unsigned long)var.yres;
    if (len == 0)
        len = fix.smem_len;
    if (len == 0 || len > (256UL * 1024UL * 1024UL)) {
        fb->fd = -1;
        return -1;
    }
    mapped = nx_syscall6(NX_SYS_mmap, 0, (long)len,
                         NX_PROT_READ | NX_PROT_WRITE,
                         NX_MAP_SHARED, fd, 0);
    if (mapped < 0 && mapped > -4096) {
        fb->fd = -1;
        return -1;
    }
    fb->var = var;
    fb->mem = (unsigned char *)(unsigned long)mapped;
    fb->map_len = len;
    fb->width = (int)var.xres;
    fb->height = (int)var.yres;
    fb->stride = (int)fix.line_length;
    fb->bpp = (int)var.bits_per_pixel;
    fb->line_length = fix.line_length;
    fb->ready = 1;
    return 0;
}

static inline int nx_gfx_open_fd(struct nx_fb *fb, int fd)
{
    if (fd < 0) {
        memset(fb, 0, sizeof(*fb));
        fb->fd = -1;
        return -1;
    }
    return nx_gfx_setup(fb, fd);
}

static inline int nx_gfx_open(struct nx_fb *fb, const char *path)
{
    int fd = nx_open(path, NX_O_RDWR | NX_O_CLOEXEC);

    if (fd < 0) {
        memset(fb, 0, sizeof(*fb));
        fb->fd = -1;
        return -1;
    }
    if (nx_gfx_setup(fb, fd) != 0) {
        nx_close(fd);
        fb->fd = -1;
        return -1;
    }
    return 0;
}

static inline void nx_gfx_close(struct nx_fb *fb)
{
    if (fb->ready && fb->mem != NULL)
        (void)nx_syscall2(NX_SYS_munmap, (long)fb->mem, (long)fb->map_len);
    if (fb->fd >= 0)
        nx_close(fb->fd);
    fb->mem = NULL;
    fb->ready = 0;
    fb->fd = -1;
}

static inline unsigned int nx_gfx_pack(const struct nx_fb *fb,
                                       unsigned int rgb)
{
    unsigned int r = (rgb >> 16) & 0xFFU;
    unsigned int g = (rgb >> 8) & 0xFFU;
    unsigned int b = rgb & 0xFFU;
    unsigned int v = 0;
    const struct nx_fb_var_screeninfo *var = &fb->var;

    if (var->red.length < 8)
        r >>= (8 - var->red.length);
    if (var->green.length < 8)
        g >>= (8 - var->green.length);
    if (var->blue.length < 8)
        b >>= (8 - var->blue.length);
    if (var->red.length < 32)
        v |= ((r << var->red.offset) &
              (((1U << var->red.length) - 1U) << var->red.offset));
    if (var->green.length < 32)
        v |= ((g << var->green.offset) &
              (((1U << var->green.length) - 1U) << var->green.offset));
    if (var->blue.length < 32)
        v |= ((b << var->blue.offset) &
              (((1U << var->blue.length) - 1U) << var->blue.offset));
    return v;
}

static inline void nx_gfx_put_packed(struct nx_fb *fb, int x, int y,
                                     unsigned int v)
{
    unsigned char *p;

    if (!fb->ready || x < 0 || y < 0 || x >= fb->width || y >= fb->height)
        return;
    p = fb->mem + (unsigned long)y * (unsigned long)fb->line_length;
    if (fb->bpp == 32) {
        ((unsigned int *)p)[x] = v;
    } else if (fb->bpp == 16) {
        ((unsigned short *)p)[x] = (unsigned short)v;
    } else {
        unsigned char *q = p + (unsigned long)x * 3UL;
        q[0] = (unsigned char)(v & 0xFFU);
        q[1] = (unsigned char)((v >> 8) & 0xFFU);
        q[2] = (unsigned char)((v >> 16) & 0xFFU);
    }
}

static inline void nx_gfx_pixel(struct nx_fb *fb, int x, int y,
                                unsigned int rgb)
{
    if (!fb->ready || x < 0 || y < 0 || x >= fb->width || y >= fb->height)
        return;
    nx_gfx_put_packed(fb, x, y, nx_gfx_pack(fb, rgb));
}

static inline void nx_gfx_rect(struct nx_fb *fb, int x, int y, int w, int h,
                               unsigned int rgb)
{
    int i, j;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > fb->width ? fb->width : x + w;
    int y1 = y + h > fb->height ? fb->height : y + h;
    unsigned int v;

    if (!fb->ready || w <= 0 || h <= 0)
        return;
    v = nx_gfx_pack(fb, rgb);
    for (j = y0; j < y1; j++) {
        for (i = x0; i < x1; i++)
            nx_gfx_put_packed(fb, i, j, v);
    }
}

static inline void nx_gfx_fill(struct nx_fb *fb, unsigned int rgb)
{
    if (fb->ready)
        nx_gfx_rect(fb, 0, 0, fb->width, fb->height, rgb);
}

static inline void nx_gfx_rect_outline(struct nx_fb *fb, int x, int y,
                                       int w, int h, int t, unsigned int rgb)
{
    if (w <= 0 || h <= 0 || t <= 0)
        return;
    nx_gfx_rect(fb, x, y, w, t, rgb);
    nx_gfx_rect(fb, x, y + h - t, w, t, rgb);
    nx_gfx_rect(fb, x, y, t, h, rgb);
    nx_gfx_rect(fb, x + w - t, y, t, h, rgb);
}

static inline void nx_gfx_gradient(struct nx_fb *fb, int x, int y, int w, int h,
                                   unsigned int top, unsigned int bottom)
{
    int j;
    int y0 = y < 0 ? 0 : y;
    int y1 = y + h > fb->height ? fb->height : y + h;
    int x0 = x < 0 ? 0 : x;
    int x1 = x + w > fb->width ? fb->width : x + w;

    if (!fb->ready || w <= 0 || h <= 0)
        return;
    for (j = y0; j < y1; j++) {
        int t = j - y;
        unsigned int c = nx_gfx_mix(top, bottom,
                                    t < 0 ? 0 : (t > h - 1 ? h - 1 : t),
                                    h > 1 ? h - 1 : 1);
        unsigned int v = nx_gfx_pack(fb, c);
        int i;
        for (i = x0; i < x1; i++)
            nx_gfx_put_packed(fb, i, j, v);
    }
}

static inline int nx_gfx_isqrt(int v)
{
    int x;
    int r = 0;
    int bit = 1 << 15;

    if (v <= 0)
        return 0;
    for (; bit > 0; bit >>= 1) {
        int t = r + bit;
        if (t * t <= v) {
            r = t;
        }
    }
    x = r;
    return x;
}

static inline void nx_gfx_round_rect(struct nx_fb *fb, int x, int y, int w,
                                     int h, int radius, unsigned int rgb)
{
    int j;

    if (!fb->ready || w <= 0 || h <= 0)
        return;
    if (radius <= 0 || radius * 2 > w || radius * 2 > h) {
        nx_gfx_rect(fb, x, y, w, h, rgb);
        return;
    }
    for (j = 0; j < h; j++) {
        int dy = j < radius ? radius - j : (j >= h - radius ? j - (h - radius - 1) : 0);
        int inset = 0;
        if (dy > 0) {
            int inside = radius * radius - dy * dy;
            int dx = nx_gfx_isqrt(inside);
            inset = radius - dx;
        }
        nx_gfx_rect(fb, x + inset, y + j, w - inset * 2, 1, rgb);
    }
}

static inline void nx_gfx_round_outline(struct nx_fb *fb, int x, int y, int w,
                                        int h, int radius, int t,
                                        unsigned int rgb)
{
    int j;

    if (!fb->ready || w <= 0 || h <= 0 || t <= 0)
        return;
    if (radius <= 0 || radius * 2 > w || radius * 2 > h ||
        w <= t * 2 || h <= t * 2) {
        nx_gfx_rect_outline(fb, x, y, w, h, t, rgb);
        return;
    }
    /* Draw only the border pixels of a rounded rectangle so the existing
     * (possibly gradient) interior remains untouched. */
    for (j = 0; j < h; j++) {
        int oy = j < radius ? radius - j
                            : (j >= h - radius ? j - (h - radius - 1) : 0);
        int o_inset = 0;
        int inner = 0;
        int il = 0, ir = 0;

        if (oy > 0)
            o_inset = radius - nx_gfx_isqrt(radius * radius - oy * oy);
        if (j >= t && j < h - t) {
            int iy = j - t;
            int rh = h - t * 2;
            int rr = radius - t;
            int idy = iy < rr ? rr - iy
                              : (iy >= rh - rr ? iy - (rh - rr - 1) : 0);
            int i_inset = 0;

            if (idy > 0)
                i_inset = rr - nx_gfx_isqrt(rr * rr - idy * idy);
            inner = 1;
            il = x + t + i_inset;
            ir = x + w - t - i_inset;
        }
        if (!inner) {
            nx_gfx_rect(fb, x + o_inset, y + j,
                        w - o_inset * 2, 1, rgb);
        } else {
            int ol = x + o_inset;
            int or = x + w - o_inset;

            if (il > ol)
                nx_gfx_rect(fb, ol, y + j, il - ol, 1, rgb);
            if (or > ir)
                nx_gfx_rect(fb, ir, y + j, or - ir, 1, rgb);
        }
    }
}

static inline void nx_gfx_circle(struct nx_fb *fb, int cx, int cy, int r,
                                 unsigned int rgb)
{
    int dy;

    if (!fb->ready || r <= 0)
        return;
    for (dy = -r; dy <= r; dy++) {
        int inside = r * r - dy * dy;
        int dx = nx_gfx_isqrt(inside);
        nx_gfx_rect(fb, cx - dx, cy + dy, dx * 2 + 1, 1, rgb);
    }
}

static inline void nx_gfx_ring(struct nx_fb *fb, int cx, int cy, int r, int t,
                               unsigned int rgb)
{
    int dy;

    if (!fb->ready || r <= 0 || t <= 0)
        return;
    for (dy = -r; dy <= r; dy++) {
        int outer = nx_gfx_isqrt(r * r - dy * dy);
        int inner;
        int ri = r - t;
        if (dy <= -r || dy >= r || ri <= 0 || (dy * dy) > ri * ri)
            inner = 0;
        else
            inner = nx_gfx_isqrt(ri * ri - dy * dy);
        if (outer > inner) {
            nx_gfx_rect(fb, cx - outer, cy + dy, outer - inner, 1, rgb);
            nx_gfx_rect(fb, cx + inner + 1, cy + dy, outer - inner, 1, rgb);
        } else {
            nx_gfx_rect(fb, cx - outer, cy + dy, outer * 2 + 1, 1, rgb);
        }
    }
}

static inline int nx_gfx_text_width(const char *s, int scale)
{
    int n = 0;

    while (s[n] != '\0')
        n++;
    if (n == 0)
        return 0;
    return (n * 6 - 1) * scale;
}

static inline void nx_gfx_text(struct nx_fb *fb, int x, int y, int scale,
                               unsigned int rgb, const char *s)
{
    int cx = x;
    int i;

    if (!fb->ready || scale <= 0)
        return;
    for (i = 0; s[i] != '\0'; i++) {
        const struct nx_glyph *g = nx_font_glyph(s[i]);
        int row, col;
        for (row = 0; row < 7; row++) {
            unsigned int bits = g->rows[row];
            for (col = 0; col < 5; col++) {
                if (bits & (1U << (4 - col))) {
                    nx_gfx_rect(fb, cx + col * scale, y + row * scale,
                                scale, scale, rgb);
                }
            }
        }
        cx += 6 * scale;
    }
}

static inline void nx_gfx_text_center(struct nx_fb *fb, int cx, int y,
                                      int scale, unsigned int rgb,
                                      const char *s)
{
    int w = nx_gfx_text_width(s, scale);
    nx_gfx_text(fb, cx - w / 2, y, scale, rgb, s);
}

static inline void nx_gfx_hex_append(char *dst, nx_ulong cap, nx_ulong *pos,
                                     unsigned long value)
{
    nx_append_ulong(dst, cap, pos, value);
}

static inline void nx_gfx_heartbeat(struct nx_fb *fb)
{
    /* Convenience visual sync point: writes to the final pixel. */
    nx_gfx_pixel(fb, fb->width - 1, fb->height - 1,
                 NX_RGB(0x0B, 0x1F, 0x33));
}

#endif /* NEXORA_GFX_H */
