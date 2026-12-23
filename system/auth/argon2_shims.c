/*
 * NEXORA OS - freestanding C runtime shims for the pinned PHC Argon2
 * reference implementation (third_party/argon2.lock).
 *
 * The upstream Argon2 sources are unmodified. When compiled freestanding
 * they still reference a small set of ISO C string functions, plus an
 * allocator fallback path that NEXORA never uses at runtime because
 * nexora_argon2.h always supplies mmap/munmap allocator callbacks through
 * argon2_context. The definitions here exist only to link those vetted
 * sources without a C library; they are not a general libc and are not
 * exposed to the rest of NEXORA (which uses nx_* helpers only).
 *
 * memcpy/memset/memmove/memcmp come from the single NEXORA translation
 * unit that includes nexora_user.h (nexora_passwd.c), so this file keeps
 * its own tiny declarations and does not include that header.
 */

#include <stddef.h>

void *memset(void *dst, int c, size_t n);

/*
 * Raw mmap/munmap only for the unused malloc fallback described above.
 * Linux x86_64 numbers: mmap=9, munmap=11.
 */
static inline long shim_syscall6(long nr, long a1, long a2, long a3,
                                 long a4, long a5, long a6)
{
    register long r10 __asm__("r10") = a4;
    register long r8 __asm__("r8") = a5;
    register long r9 __asm__("r9") = a6;
    long ret;

    __asm__ __volatile__("syscall"
                         : "=a"(ret)
                         : "a"(nr), "D"(a1), "S"(a2), "d"(a3),
                           "r"(r10), "r"(r8), "r"(r9)
                         : "rcx", "r11", "memory", "cc");
    return ret;
}

size_t strlen(const char *s)
{
    size_t n = 0;

    while (s[n] != '\0')
        n++;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

void explicit_bzero(void *p, size_t n)
{
    volatile unsigned char *v = (volatile unsigned char *)p;

    while (n > 0) {
        *v++ = 0;
        n--;
    }
}

/*
 * Allocator fallback for the upstream argon2_context API. NEXORA's
 * nx_argon2id_raw() always sets allocate_cbk/free_cbk, so the library uses
 * mmap-backed Argon2 workspaces via those callbacks. These three symbols
 * only satisfy the linker for the library's unused fallback branches and
 * for argon2.c entry points NEXORA does not call.
 */
void *malloc(size_t size)
{
    size_t total;
    long ret;
    size_t *base;

    if (size == 0)
        size = 1;
    if (size > (size_t)-1 - 16)
        return NULL;
    total = size + 16;
    ret = shim_syscall6(9, 0, (long)total, 3 /* PROT_READ|WRITE */,
                        0x22 /* MAP_PRIVATE|ANONYMOUS */, -1, 0);
    if (ret < 0 && ret > -4096)
        return NULL;
    base = (size_t *)ret;
    base[0] = total;
    return (void *)(base + 2);
}

void free(void *ptr)
{
    size_t *base;

    if (ptr == NULL)
        return;
    base = (size_t *)ptr - 2;
    (void)shim_syscall6(11, (long)base, (long)base[0], 0, 0, 0, 0);
}

void *calloc(size_t nmemb, size_t size)
{
    size_t total;
    void *p;

    if (nmemb == 0 || size == 0)
        return malloc(1);
    if (nmemb > (size_t)-1 / size)
        return NULL;
    total = nmemb * size;
    p = malloc(total);
    if (p == NULL)
        return NULL;
    (void)memset(p, 0, total);
    return p;
}
