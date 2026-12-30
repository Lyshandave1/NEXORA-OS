/*
 * MAWAX OS - freestanding software framebuffer graphics (Phase 5)
 *
 * Header-only graphics helpers for MAWAX-owned freestanding programs.
 * Uses /dev/fb0 through the Linux fbdev ioctls (FBIOGET_VSCREENINFO /
 * FBIOGET_FSCREENINFO) and a shared mmap of the EFI/linear framebuffer.
 * All drawing is software rendering: no GPU, DRM, libc or third-party
 * graphics library is involved. Pixels are packed according to the
 * framebuffer bitfield description for 16/24/32 bpp modes.
 *
 * Included by exactly one translation unit per binary (mawax_user.h defines
 * the shared mem/string helpers).
 */

#ifndef MAWAX_GFX_H
#define MAWAX_GFX_H

#include "mawax_user.h"
#include "mawax_font5x7.h"
#include "mawax_font8x12.h"
#include "mawax_font_aa.h"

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
    unsigned char *hw_mem;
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

static inline int nx_gfx_enable_backbuffer(struct nx_fb *fb)
{
    long buf;

    if (!fb->ready || fb->hw_mem != NULL)
        return 0;
    buf = nx_syscall6(NX_SYS_mmap, 0, (long)fb->map_len,
                      NX_PROT_READ | NX_PROT_WRITE,
                      NX_MAP_PRIVATE | NX_MAP_ANONYMOUS, -1, 0);
    if (buf < 0 && buf > -4096)
        return -1;
    fb->hw_mem = fb->mem;
    fb->mem = (unsigned char *)(unsigned long)buf;
    return 0;
}

static inline void nx_gfx_present(struct nx_fb *fb)
{
    if (fb->ready && fb->hw_mem != NULL && fb->mem != NULL)
        memcpy(fb->hw_mem, fb->mem, fb->map_len);
}

/* Dirty-rectangle partial VRAM blit for fast sub-5ms cursor & control updates. */
static inline void nx_gfx_present_rect(struct nx_fb *fb, int x, int y, int w, int h)
{
    int dy, x0, x1, y0, y1;
    unsigned long bytes_per_px;

    if (!fb->ready || fb->hw_mem == NULL || fb->mem == NULL || w <= 0 || h <= 0)
        return;
    x0 = x < 0 ? 0 : x;
    y0 = y < 0 ? 0 : y;
    x1 = x + w; if (x1 > fb->width) x1 = fb->width;
    y1 = y + h; if (y1 > fb->height) y1 = fb->height;
    if (x0 >= x1 || y0 >= y1)
        return;
    bytes_per_px = (unsigned long)(fb->bpp / 8);
    for (dy = y0; dy < y1; dy++) {
        unsigned long off = (unsigned long)dy * (unsigned long)fb->line_length +
                            (unsigned long)x0 * bytes_per_px;
        memcpy(fb->hw_mem + off, fb->mem + off, (unsigned long)(x1 - x0) * bytes_per_px);
    }
}

static inline void nx_gfx_close(struct nx_fb *fb)
{
    if (fb->ready && fb->mem != NULL)
        (void)nx_syscall2(NX_SYS_munmap, (long)fb->mem, (long)fb->map_len);
    if (fb->ready && fb->hw_mem != NULL)
        (void)nx_syscall2(NX_SYS_munmap, (long)fb->hw_mem, (long)fb->map_len);
    if (fb->fd >= 0)
        nx_close(fb->fd);
    fb->mem = NULL;
    fb->hw_mem = NULL;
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

static inline void nx_gfx_blend_rect(struct nx_fb *fb, int x, int y, int w,
                                     int h, unsigned int rgb, int alpha)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w) > fb->width ? fb->width : (x + w);
    int y1 = (y + h) > fb->height ? fb->height : (y + h);
    unsigned int sr = (rgb >> 16) & 0xFFU;
    unsigned int sg = (rgb >> 8) & 0xFFU;
    unsigned int sb = rgb & 0xFFU;
    unsigned int a = (unsigned int)(alpha < 0 ? 0 : (alpha > 255 ? 255 : alpha));
    unsigned int inv = 255U - a;
    int py, px;

    if (!fb->ready || x0 >= x1 || y0 >= y1)
        return;
    if (fb->bpp != 32 || a >= 255U) {
        nx_gfx_rect(fb, x0, y0, x1 - x0, y1 - y0, rgb);
        return;
    }
    for (py = y0; py < y1; py++) {
        unsigned int *row = (unsigned int *)(fb->mem + (unsigned long)py *
                                             (unsigned long)fb->line_length);
        for (px = x0; px < x1; px++) {
            unsigned int dst = row[px];
            unsigned int dr = (dst >> 16) & 0xFFU;
            unsigned int dg = (dst >> 8) & 0xFFU;
            unsigned int db = dst & 0xFFU;
            unsigned int rr = (sr * a + dr * inv) >> 8;
            unsigned int rg = (sg * a + dg * inv) >> 8;
            unsigned int rb = (sb * a + db * inv) >> 8;
            row[px] = (rr << 16) | (rg << 8) | rb;
        }
    }
}

static inline void nx_gfx_blend_round_rect(struct nx_fb *fb, int x, int y,
                                           int w, int h, int r,
                                           unsigned int rgb, int alpha)
{
    int dy;

    if (!fb->ready || w <= 0 || h <= 0)
        return;
    if (r < 0)
        r = 0;
    if (r * 2 > w)
        r = w / 2;
    if (r * 2 > h)
        r = h / 2;
    for (dy = 0; dy < h; dy++) {
        int inset = 0;
        if (dy < r) {
            int d = r - 1 - dy;
            inset = r - nx_gfx_isqrt(r * r - d * d);
        } else if (dy >= h - r) {
            int d = dy - (h - r);
            inset = r - nx_gfx_isqrt(r * r - d * d);
        }
        nx_gfx_blend_rect(fb, x + inset, y + dy, w - inset * 2, 1, rgb, alpha);
    }
}

/* Soft radial glow orb for macOS-inspired abstract aurora wallpapers. */
static inline void nx_gfx_glow(struct nx_fb *fb, int cx, int cy, int r,
                               unsigned int rgb, int max_alpha)
{
    int y0 = cy - r;
    int y1 = cy + r;
    int x0 = cx - r;
    int x1 = cx + r;
    unsigned int sr = (rgb >> 16) & 0xFFU;
    unsigned int sg = (rgb >> 8) & 0xFFU;
    unsigned int sb = rgb & 0xFFU;
    long r2 = (long)r * (long)r;
    int py, px;

    if (!fb->ready || fb->bpp != 32 || r <= 0 || max_alpha <= 0)
        return;
    if (y0 < 0) y0 = 0;
    if (y1 > fb->height) y1 = fb->height;
    if (x0 < 0) x0 = 0;
    if (x1 > fb->width) x1 = fb->width;
    for (py = y0; py < y1; py++) {
        long dy = (long)(py - cy);
        long dy2 = dy * dy;
        unsigned int *row = (unsigned int *)(fb->mem + (unsigned long)py *
                                             (unsigned long)fb->line_length);
        for (px = x0; px < x1; px++) {
            long dx = (long)(px - cx);
            long d2 = dx * dx + dy2;
            if (d2 >= r2)
                continue;
            {
                /* Smooth quadratic falloff */
                unsigned int t = (unsigned int)(((r2 - d2) * 255L) / r2);
                unsigned int a = (t * t * (unsigned int)max_alpha) >> 16;
                unsigned int inv = 255U - a;
                unsigned int dst = row[px];
                unsigned int rr = (sr * a + (((dst >> 16) & 0xFFU) * inv)) >> 8;
                unsigned int rg = (sg * a + (((dst >> 8) & 0xFFU) * inv)) >> 8;
                unsigned int rb = (sb * a + ((dst & 0xFFU) * inv)) >> 8;
                row[px] = (rr << 16) | (rg << 8) | rb;
            }
        }
    }
}

static inline int nx_gfx_text12_width(const char *s, int scale)
{
    const struct nx_aa_glyph *tbl;
    int w = 0;
    int i;
    if (scale <= 0)
        return 0;
    tbl = (scale >= 2) ? nx_font22_glyphs : nx_font14_glyphs;
    for (i = 0; s[i] != '\0'; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c > 126) c = '?';
        w += (int)tbl[c - 32].advance;
    }
    return w;
}

static inline void nx_gfx_text12(struct nx_fb *fb, int x, int y, int scale,
                                 unsigned int rgb, const char *s)
{
    const struct nx_aa_glyph *tbl;
    const unsigned char *alpha_buf;
    int ascent, pen_x = x, i;
    unsigned int sr = (rgb >> 16) & 0xFFU;
    unsigned int sg = (rgb >> 8) & 0xFFU;
    unsigned int sb = rgb & 0xFFU;

    if (!fb->ready || scale <= 0)
        return;
    if (scale >= 2) {
        tbl = nx_font22_glyphs;
        alpha_buf = nx_font22_alpha;
        ascent = NX_FONT22_ASCENT;
    } else {
        tbl = nx_font14_glyphs;
        alpha_buf = nx_font14_alpha;
        ascent = NX_FONT14_ASCENT;
    }

    for (i = 0; s[i] != '\0'; i++) {
        unsigned char c = (unsigned char)s[i];
        const struct nx_aa_glyph *g;
        const unsigned char *src;
        int gx, gy, row, col;

        if (c < 32 || c > 126) c = '?';
        g = &tbl[c - 32];
        src = alpha_buf + g->offset;
        gx = pen_x + (int)g->left;
        gy = y + ascent - (int)g->top;

        for (row = 0; row < (int)g->h; row++) {
            int py = gy + row;
            if (py < 0 || py >= fb->height)
                continue;
            if (fb->bpp == 32) {
                unsigned int *dst = (unsigned int *)(fb->mem + (unsigned long)py *
                                                     (unsigned long)fb->line_length);
                const unsigned char *srow = src + row * (int)g->w;
                for (col = 0; col < (int)g->w; col++) {
                    unsigned int a = srow[col];
                    int px = gx + col;
                    if (a == 0 || px < 0 || px >= fb->width)
                        continue;
                    if (a == 255) {
                        dst[px] = rgb;
                    } else {
                        unsigned int bg = dst[px];
                        unsigned int inv = 255U - a;
                        unsigned int rr = (sr * a + (((bg >> 16) & 0xFFU) * inv)) >> 8;
                        unsigned int rg = (sg * a + (((bg >> 8) & 0xFFU) * inv)) >> 8;
                        unsigned int rb = (sb * a + ((bg & 0xFFU) * inv)) >> 8;
                        dst[px] = (rr << 16) | (rg << 8) | rb;
                    }
                }
            } else {
                const unsigned char *srow = src + row * (int)g->w;
                for (col = 0; col < (int)g->w; col++) {
                    if (srow[col] >= 128)
                        nx_gfx_pixel(fb, gx + col, py, rgb);
                }
            }
        }
        pen_x += (int)g->advance;
    }
}

static inline void nx_gfx_text12_center(struct nx_fb *fb, int cx, int y,
                                        int scale, unsigned int rgb,
                                        const char *s)
{
    int w = nx_gfx_text12_width(s, scale);
    nx_gfx_text12(fb, cx - w / 2, y, scale, rgb, s);
}

/* macOS-style pill toggle switch widget */
static inline void nx_gfx_toggle(struct nx_fb *fb, int x, int y, int on,
                                 unsigned int on_color, unsigned int off_color)
{
    int w = 42, h = 22;
    nx_gfx_round_rect(fb, x, y, w, h, 11, on ? on_color : off_color);
    nx_gfx_circle(fb, on ? (x + w - 11) : (x + 11), y + 11, 8,
                  NX_RGB(0xFF, 0xFF, 0xFF));
}

/* macOS-style horizontal slider widget (pct: 0..100) */
static inline void nx_gfx_slider(struct nx_fb *fb, int x, int y, int w, int pct,
                                 unsigned int fill_color, unsigned int track_color)
{
    int p = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
    int fw = (w * p) / 100;
    if (fw < 8) fw = 8;
    nx_gfx_round_rect(fb, x, y + 6, w, 6, 3, track_color);
    nx_gfx_round_rect(fb, x, y + 6, fw, 6, 3, fill_color);
    nx_gfx_circle(fb, x + fw, y + 9, 8, NX_RGB(0xFF, 0xFF, 0xFF));
    nx_gfx_ring(fb, x + fw, y + 9, 8, 1, fill_color);
}

/* ------------------------------------------------------------------ */
/* Phase 8 Liquid-Glass Engine: Cached Ribbon-Wave Wallpaper + Blur   */
/* ------------------------------------------------------------------ */

struct nx_wall_cache {
    int ready;
    int w;
    int h;
    unsigned int *sharp;
    unsigned int *blurred;
    unsigned long bytes;
};

/* Quarter-wave integer sine helper returning -128..+127 for phase 0..255 */
static inline int nx_gfx_sin256(int phase)
{
    static const unsigned char qsin[65] = {
          0,   3,   6,   9,  12,  16,  19,  22,  25,  28,  31,  34,  37,  40,  43,  46,
         49,  51,  54,  57,  60,  63,  65,  68,  71,  73,  76,  78,  81,  83,  85,  88,
         90,  92,  94,  96,  98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
        117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127,
        127
    };
    int p = phase & 255;
    if (p < 64)  return (int)qsin[p];
    if (p < 128) return (int)qsin[128 - p];
    if (p < 192) return -(int)qsin[p - 128];
    return -(int)qsin[256 - p];
}

static inline int nx_wall_cache_init_ex(struct nx_wall_cache *c, int w, int h,
                                        int alloc_blur)
{
    unsigned long bytes = (unsigned long)w * (unsigned long)h * 4UL;
    long m1, m2 = 0;

    memset(c, 0, sizeof(*c));
    m1 = nx_syscall6(NX_SYS_mmap, 0, (long)bytes, NX_PROT_READ | NX_PROT_WRITE,
                     NX_MAP_PRIVATE | NX_MAP_ANONYMOUS, -1, 0);
    if (m1 < 0 && m1 > -4096)
        return -1;
    if (alloc_blur) {
        m2 = nx_syscall6(NX_SYS_mmap, 0, (long)bytes, NX_PROT_READ | NX_PROT_WRITE,
                         NX_MAP_PRIVATE | NX_MAP_ANONYMOUS, -1, 0);
        if (m2 < 0 && m2 > -4096) {
            (void)nx_syscall2(NX_SYS_munmap, m1, (long)bytes);
            return -1;
        }
        c->blurred = (unsigned int *)(unsigned long)m2;
    }
    c->sharp = (unsigned int *)(unsigned long)m1;
    c->w = w;
    c->h = h;
    c->bytes = bytes;
    c->ready = 1;
    return 0;
}

static inline int nx_wall_cache_init(struct nx_wall_cache *c, int w, int h)
{
    return nx_wall_cache_init_ex(c, w, h, 1);
}

static inline void nx_wall_cache_free(struct nx_wall_cache *c)
{
    if (!c->ready)
        return;
    if (c->sharp)   (void)nx_syscall2(NX_SYS_munmap, (long)c->sharp, (long)c->bytes);
    if (c->blurred) (void)nx_syscall2(NX_SYS_munmap, (long)c->blurred, (long)c->bytes);
    memset(c, 0, sizeof(*c));
}

/* Render a layered diagonal ribbon-wave wallpaper into c->sharp and compute
 * a fast 2-pass separable box blur into c->blurred for Liquid Glass panels. */
static inline void nx_wall_cache_render(struct nx_wall_cache *c,
                                        unsigned int sky_top, unsigned int sky_bot,
                                        unsigned int w1, unsigned int w2,
                                        unsigned int w3, unsigned int w4,
                                        int reduced_motion)
{
    int w = c->w, h = c->h;
    int x, y;
    int y1[2048], y2[2048], y3[2048], y4[2048];

    if (!c->ready || w > 2048 || h > 1200)
        return;

    /* Precompute 4 sweeping diagonal sine wave ribbon curves across x. */
    for (x = 0; x < w; x++) {
        int s1 = nx_gfx_sin256((x * 160) / w + 24);
        int s2 = nx_gfx_sin256((x * 190) / w + 90);
        int s3 = nx_gfx_sin256((x * 150) / w + 160);
        int s4 = nx_gfx_sin256((x * 130) / w + 210);
        int slope = (x * 160) / w;
        y1[x] = (110 * h) / 720 + (slope * h) / 720 + (s1 * 56) / 128;
        y2[x] = (220 * h) / 720 + (slope * h) / 720 + (s2 * 64) / 128;
        y3[x] = (350 * h) / 720 + (slope * 3 * h) / (4 * 720) + (s3 * 58) / 128;
        y4[x] = (480 * h) / 720 + (slope * h) / (2 * 720) + (s4 * 48) / 128;
    }

    for (y = 0; y < h; y++) {
        unsigned int sky = nx_gfx_mix(sky_top, sky_bot, y, h);
        unsigned int *row = c->sharp + (unsigned long)y * (unsigned long)w;
        for (x = 0; x < w; x++) {
            unsigned int col = sky;
            if (y >= y4[x]) {
                int t = y - y4[x];
                col = nx_gfx_mix(w4, w3, t > 220 ? 220 : t, 260);
                if (t < 6) col = nx_gfx_mix(w3, col, t, 6);
            } else if (y >= y3[x]) {
                int t = y - y3[x];
                col = nx_gfx_mix(w3, w4, t > 200 ? 200 : t, 260);
                if (t < 6) col = nx_gfx_mix(w2, col, t, 6);
            } else if (y >= y2[x]) {
                int t = y - y2[x];
                col = nx_gfx_mix(w2, w3, t > 180 ? 180 : t, 240);
                if (t < 6) col = nx_gfx_mix(w1, col, t, 6);
            } else if (y >= y1[x]) {
                int t = y - y1[x];
                col = nx_gfx_mix(w1, w2, t > 160 ? 160 : t, 240);
                if (t < 6) col = nx_gfx_mix(sky, col, t, 6);
            }
            row[x] = col;
        }
    }

    if (!c->blurred)
        return;

    if (reduced_motion) {
        memcpy(c->blurred, c->sharp, c->bytes);
        return;
    }

    /* Fast O(N) horizontal + vertical separable box blur (radius 8). */
    {
        const int r = 8;
        const int span = r * 2 + 1;
        /* Pass 1: horizontal sharp -> blurred */
        for (y = 0; y < h; y++) {
            const unsigned int *src = c->sharp + (unsigned long)y * (unsigned long)w;
            unsigned int *dst = c->blurred + (unsigned long)y * (unsigned long)w;
            unsigned int sr = 0, sg = 0, sb = 0;
            int k;
            for (k = -r; k <= r; k++) {
                int sx = k < 0 ? 0 : k;
                unsigned int p = src[sx];
                sr += (p >> 16) & 0xFFU;
                sg += (p >> 8) & 0xFFU;
                sb += p & 0xFFU;
            }
            for (x = 0; x < w; x++) {
                int x_out = x - r;
                int x_in  = x + r + 1;
                unsigned int po, pi;
                dst[x] = ((sr / (unsigned int)span) << 16) |
                         ((sg / (unsigned int)span) << 8) |
                         (sb / (unsigned int)span);
                po = src[x_out < 0 ? 0 : x_out];
                pi = src[x_in >= w ? (w - 1) : x_in];
                sr = sr + ((pi >> 16) & 0xFFU) - ((po >> 16) & 0xFFU);
                sg = sg + ((pi >> 8) & 0xFFU) - ((po >> 8) & 0xFFU);
                sb = sb + (pi & 0xFFU) - (po & 0xFFU);
            }
        }
        /* Pass 2: vertical in-place per column using a 1200-entry column temp */
        {
            unsigned int col_tmp[1200];
            for (x = 0; x < w; x++) {
                unsigned int sr = 0, sg = 0, sb = 0;
                int k;
                for (y = 0; y < h; y++)
                    col_tmp[y] = c->blurred[(unsigned long)y * (unsigned long)w + (unsigned long)x];
                for (k = -r; k <= r; k++) {
                    int sy = k < 0 ? 0 : k;
                    unsigned int p = col_tmp[sy];
                    sr += (p >> 16) & 0xFFU;
                    sg += (p >> 8) & 0xFFU;
                    sb += p & 0xFFU;
                }
                for (y = 0; y < h; y++) {
                    int y_out = y - r;
                    int y_in  = y + r + 1;
                    unsigned int po, pi;
                    c->blurred[(unsigned long)y * (unsigned long)w + (unsigned long)x] =
                        ((sr / (unsigned int)span) << 16) |
                        ((sg / (unsigned int)span) << 8) |
                        (sb / (unsigned int)span);
                    po = col_tmp[y_out < 0 ? 0 : y_out];
                    pi = col_tmp[y_in >= h ? (h - 1) : y_in];
                    sr = sr + ((pi >> 16) & 0xFFU) - ((po >> 16) & 0xFFU);
                    sg = sg + ((pi >> 8) & 0xFFU) - ((po >> 8) & 0xFFU);
                    sb = sb + (pi & 0xFFU) - (po & 0xFFU);
                }
            }
        }
    }
}

/* Blit cached sharp wallpaper directly to fb (O(1) memcpy per row). */
static inline void nx_wall_cache_blit(struct nx_fb *fb, const struct nx_wall_cache *c,
                                      int ox, int oy)
{
    int y;
    if (!fb->ready || !c->ready || fb->bpp != 32)
        return;
    for (y = 0; y < c->h; y++) {
        int dy = oy + y;
        if (dy < 0 || dy >= fb->height)
            continue;
        {
            unsigned int *dst = (unsigned int *)(fb->mem + (unsigned long)dy *
                                                 (unsigned long)fb->line_length);
            const unsigned int *src = c->sharp + (unsigned long)y * (unsigned long)c->w;
            int sx0 = ox < 0 ? -ox : 0;
            int dx0 = ox < 0 ? 0 : ox;
            int cw = c->w - sx0;
            if (dx0 + cw > fb->width)
                cw = fb->width - dx0;
            if (cw > 0)
                memcpy(dst + dx0, src + sx0, (unsigned long)cw * 4UL);
        }
    }
}

/* Draw a Liquid-Glass frosted rounded rectangle by sampling from c->blurred,
 * tinting with (tint_rgb, tint_alpha) and adding a luminous specular rim. */
static inline void nx_gfx_liquid_glass(struct nx_fb *fb, const struct nx_wall_cache *c,
                                       int ox, int oy, int x, int y, int w, int h, int r,
                                       unsigned int tint_rgb, int tint_alpha,
                                       unsigned int rim_rgb)
{
    unsigned int tr = (tint_rgb >> 16) & 0xFFU;
    unsigned int tg = (tint_rgb >> 8) & 0xFFU;
    unsigned int tb = tint_rgb & 0xFFU;
    unsigned int a = (unsigned int)(tint_alpha < 0 ? 0 : (tint_alpha > 255 ? 255 : tint_alpha));
    unsigned int inv = 255U - a;
    int dy;

    if (!fb->ready || !c->ready || fb->bpp != 32 || w <= 0 || h <= 0)
        return;
    /* Low-end Fast Lite Mode: skip per-pixel blur reads when c->blurred is NULL. */
    if (!c->blurred) {
        nx_gfx_round_rect(fb, ox + x, oy + y, w, h, r, tint_rgb);
        nx_gfx_round_outline(fb, ox + x, oy + y, w, h, r, 1, rim_rgb);
        return;
    }
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    for (dy = 0; dy < h; dy++) {
        int inset = 0;
        int ly = y + dy;
        int py = oy + ly;
        if (py < 0 || py >= fb->height || ly < 0 || ly >= c->h)
            continue;
        if (dy < r) {
            int d = r - 1 - dy;
            inset = r - nx_gfx_isqrt(r * r - d * d);
        } else if (dy >= h - r) {
            int d = dy - (h - r);
            inset = r - nx_gfx_isqrt(r * r - d * d);
        }
        {
            int lx0 = x + inset;
            int lx1 = x + w - inset;
            int lx;
            unsigned int *dst = (unsigned int *)(fb->mem + (unsigned long)py *
                                                 (unsigned long)fb->line_length);
            const unsigned int *bsrc = c->blurred + (unsigned long)ly * (unsigned long)c->w;
            if (lx0 < 0) lx0 = 0;
            if (lx1 > c->w) lx1 = c->w;
            for (lx = lx0; lx < lx1; lx++) {
                int px = ox + lx;
                if (px < 0 || px >= fb->width)
                    continue;
                {
                    unsigned int bp = bsrc[lx];
                    unsigned int rr = (tr * a + (((bp >> 16) & 0xFFU) * inv)) >> 8;
                    unsigned int rg = (tg * a + (((bp >> 8) & 0xFFU) * inv)) >> 8;
                    unsigned int rb = (tb * a + ((bp & 0xFFU) * inv)) >> 8;
                    dst[px] = (rr << 16) | (rg << 8) | rb;
                }
            }
        }
    }
    nx_gfx_round_outline(fb, ox + x, oy + y, w, h, r, 1, rim_rgb);
}

/* Fast alpha-blended pixel write (32bpp) for anti-aliased glyphs, circles & cursor. */
static inline void nx_gfx_blend_pixel(struct nx_fb *fb, int x, int y,
                                      unsigned int rgb, unsigned int alpha)
{
    unsigned int *dst;
    unsigned int bg, rr, rg, rb, inv;

    if (!fb->ready || x < 0 || y < 0 || x >= fb->width || y >= fb->height || alpha == 0)
        return;
    if (alpha >= 255) {
        nx_gfx_pixel(fb, x, y, rgb);
        return;
    }
    if (fb->bpp != 32) {
        if (alpha >= 128)
            nx_gfx_pixel(fb, x, y, rgb);
        return;
    }
    dst = (unsigned int *)(fb->mem + (unsigned long)y * (unsigned long)fb->line_length) + x;
    bg = *dst;
    inv = 255U - alpha;
    rr = ((((rgb >> 16) & 0xFFU) * alpha) + (((bg >> 16) & 0xFFU) * inv)) >> 8;
    rg = ((((rgb >> 8) & 0xFFU) * alpha) + (((bg >> 8) & 0xFFU) * inv)) >> 8;
    rb = (((rgb & 0xFFU) * alpha) + ((bg & 0xFFU) * inv)) >> 8;
    *dst = (rr << 16) | (rg << 8) | rb;
}

/* Anti-aliased SDF circle (crisp traffic lights, accent swatches, vector dots). */
static inline void nx_gfx_aa_circle(struct nx_fb *fb, int cx, int cy, int r,
                                    unsigned int rgb)
{
    int dy, dx;
    int r_in = (r > 1) ? (r - 1) : 0;
    int r2_in = r_in * r_in;
    int r2_out = (r + 1) * (r + 1);
    int span = r2_out - r2_in;

    if (r <= 0 || span <= 0)
        return;
    for (dy = -r - 1; dy <= r + 1; dy++) {
        for (dx = -r - 1; dx <= r + 1; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= r2_in) {
                nx_gfx_pixel(fb, cx + dx, cy + dy, rgb);
            } else if (d2 < r2_out) {
                unsigned int a = (unsigned int)((r2_out - d2) * 255 / span);
                nx_gfx_blend_pixel(fb, cx + dx, cy + dy, rgb, a);
            }
        }
    }
}

/* Smooth anti-aliased crisp pointer cursor (dark fill + luminous white rim). */
static inline void nx_gfx_cursor(struct nx_fb *fb, int cx, int cy)
{
    static const char *arrow[15] = {
        "W..............",
        "WW.............",
        "WBW............",
        "WBBW...........",
        "WBBBW..........",
        "WBBBBW.........",
        "WBBBBBW........",
        "WBBBBBBW.......",
        "WBBBBBBBW......",
        "WBBBBWWWW......",
        "WBBWBBW........",
        "WBW.WBBW.......",
        "WW..WBBW.......",
        ".....WBBW......",
        "......WW......."
    };
    int r, c;
    for (r = 0; r < 15; r++) {
        for (c = 0; c < 15; c++) {
            char ch = arrow[r][c];
            if (ch == 'W')
                nx_gfx_pixel(fb, cx + c, cy + r, NX_RGB(0xFF, 0xFF, 0xFF));
            else if (ch == 'B')
                nx_gfx_pixel(fb, cx + c, cy + r, NX_RGB(0x11, 0x18, 0x27));
        }
    }
}

static inline void nx_gfx_present_cursor_dirty(struct nx_fb *fb,
                                               int old_x, int old_y,
                                               int new_x, int new_y)
{
    nx_gfx_present_rect(fb, old_x - 2, old_y - 2, 24, 24);
    nx_gfx_present_rect(fb, new_x - 2, new_y - 2, 24, 24);
}

static inline void nx_gfx_heartbeat(struct nx_fb *fb)
{
    /* Convenience visual sync point: writes to the final pixel. */
    nx_gfx_pixel(fb, fb->width - 1, fb->height - 1,
                 NX_RGB(0x0B, 0x1F, 0x33));
    nx_gfx_present(fb);
}

/* ------------------------------------------------------------------ */
/* Phase 14: Resolution-independent 1280x720 logical canvas            */
/*                                                                     */
/* The desktop and login UI are designed on a fixed 1280x720 canvas.   */
/* When the real framebuffer (VMware SVGA / EFI GOP / various monitors) */
/* is not exactly 1280x720 32bpp, we render into an offscreen 1280x720 */
/* ARGB8888 buffer and aspect-preserving letterbox-scale it to the     */
/* real display. At native 1280x720 the zero-copy fast path is used so */
/* pixel-for-pixel rendering and QEMU evidence remain unchanged.       */
/* ------------------------------------------------------------------ */

#define NX_CANVAS_W 1280
#define NX_CANVAS_H 720

struct nx_canvas {
    struct nx_fb *real;
    struct nx_fb virt;
    int active;
    int real_w;
    int real_h;
    int off_x;
    int off_y;
    int dst_w;
    int dst_h;
};

static inline int nx_fb_standard_32(const struct nx_fb *fb)
{
    return fb->bpp == 32 &&
           fb->var.red.length == 8 && fb->var.red.offset == 16 &&
           fb->var.green.length == 8 && fb->var.green.offset == 8 &&
           fb->var.blue.length == 8 && fb->var.blue.offset == 0;
}

static inline int nx_canvas_init(struct nx_canvas *c, struct nx_fb *real)
{
    unsigned long bytes = (unsigned long)NX_CANVAS_W * NX_CANVAS_H * 4UL;
    long mem;

    memset(c, 0, sizeof(*c));
    c->real = real;
    c->real_w = real->width;
    c->real_h = real->height;
    if (real->width == NX_CANVAS_W && real->height == NX_CANVAS_H &&
        nx_fb_standard_32(real)) {
        c->active = 0;
        c->off_x = 0;
        c->off_y = 0;
        c->dst_w = real->width;
        c->dst_h = real->height;
        return 0;
    }

    mem = nx_syscall6(NX_SYS_mmap, 0, (long)bytes,
                      NX_PROT_READ | NX_PROT_WRITE,
                      NX_MAP_PRIVATE | NX_MAP_ANONYMOUS, -1, 0);
    if (mem < 0 && mem > -4096)
        return -1;

    memset(&c->virt, 0, sizeof(c->virt));
    c->virt.mem = (unsigned char *)(unsigned long)mem;
    c->virt.map_len = bytes;
    c->virt.width = NX_CANVAS_W;
    c->virt.height = NX_CANVAS_H;
    c->virt.stride = NX_CANVAS_W * 4;
    c->virt.line_length = (unsigned int)(NX_CANVAS_W * 4);
    c->virt.bpp = 32;
    c->virt.fd = -1;
    c->virt.ready = 1;
    c->virt.var.xres = NX_CANVAS_W;
    c->virt.var.yres = NX_CANVAS_H;
    c->virt.var.bits_per_pixel = 32;
    c->virt.var.red.offset = 16;
    c->virt.var.red.length = 8;
    c->virt.var.green.offset = 8;
    c->virt.var.green.length = 8;
    c->virt.var.blue.offset = 0;
    c->virt.var.blue.length = 8;
    memset(c->virt.mem, 0, bytes);

    if ((long)c->real_w * NX_CANVAS_H <= (long)c->real_h * NX_CANVAS_W) {
        /* Display is narrower than 16:9: fit width, letterbox top/bottom. */
        c->dst_w = c->real_w;
        c->dst_h = (int)((long)c->real_w * NX_CANVAS_H / NX_CANVAS_W);
        c->off_x = 0;
        c->off_y = (c->real_h - c->dst_h) / 2;
    } else {
        /* Display is wider than 16:9: fit height, pillarbox sides. */
        c->dst_h = c->real_h;
        c->dst_w = (int)((long)c->real_h * NX_CANVAS_W / NX_CANVAS_H);
        c->off_x = (c->real_w - c->dst_w) / 2;
        c->off_y = 0;
    }
    if (c->dst_w < 1) c->dst_w = 1;
    if (c->dst_h < 1) c->dst_h = 1;
    c->active = 1;
    return 0;
}

static inline struct nx_fb *nx_canvas_fb(struct nx_canvas *c)
{
    return c->active ? &c->virt : c->real;
}

static inline void nx_canvas_close(struct nx_canvas *c)
{
    if (c->active && c->virt.mem != NULL) {
        (void)nx_syscall2(NX_SYS_munmap, (long)c->virt.mem, (long)c->virt.map_len);
        c->virt.mem = NULL;
    }
    c->active = 0;
}

static inline void nx_canvas_black_rect(struct nx_fb *r, int x, int y, int w, int h)
{
    int j, i;
    if (w <= 0 || h <= 0) return;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
            nx_gfx_put_packed(r, i, j, 0);
}

static inline void nx_canvas_present(struct nx_canvas *c)
{
    struct nx_fb *r = c->real;
    const unsigned int *src;
    int fast, dy, dx;

    if (!c->active) {
        nx_gfx_heartbeat(r);
        return;
    }
    src = (const unsigned int *)c->virt.mem;
    fast = nx_fb_standard_32(r);

    /* Black letterbox bars. */
    nx_canvas_black_rect(r, 0, 0, r->width, c->off_y);
    nx_canvas_black_rect(r, 0, c->off_y + c->dst_h, r->width,
                         r->height - (c->off_y + c->dst_h));
    nx_canvas_black_rect(r, 0, c->off_y, c->off_x, c->dst_h);
    nx_canvas_black_rect(r, c->off_x + c->dst_w, c->off_y,
                         r->width - (c->off_x + c->dst_w), c->dst_h);

    for (dy = 0; dy < c->dst_h; dy++) {
        int sy = (int)(((long)dy * NX_CANVAS_H) / c->dst_h);
        const unsigned int *srow = src + (unsigned long)sy * NX_CANVAS_W;
        int ry = c->off_y + dy;
        if (fast) {
            unsigned int *drow = (unsigned int *)(r->mem +
                                  (unsigned long)ry * r->line_length);
            for (dx = 0; dx < c->dst_w; dx++) {
                int sx = (int)(((long)dx * NX_CANVAS_W) / c->dst_w);
                drow[c->off_x + dx] = srow[sx] & 0x00FFFFFFU;
            }
        } else {
            for (dx = 0; dx < c->dst_w; dx++) {
                int sx = (int)(((long)dx * NX_CANVAS_W) / c->dst_w);
                nx_gfx_put_packed(r, c->off_x + dx, ry,
                                  nx_gfx_pack(r, srow[sx] & 0x00FFFFFFU));
            }
        }
    }
    nx_gfx_present(r);
}

#endif /* MAWAX_GFX_H */
