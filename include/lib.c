// Freestanding string + printf routines. Compiled once for the kernel, once for userland.
#include "lib.h"
void *memcpy(void *d, const void *s, u32 n) {
    void *r = d;
    u32 w = n >> 2;
    n &= 3;
    asm volatile("rep movsl; mov %3,%%ecx; rep movsb" : "+D"(d), "+S"(s), "+c"(w) : "r"(n) : "memory");
    return r;
}
void *memset(void *d, int c, u32 n) {
    void *r = d;
    u32 v = (c & 255) * 0x01010101u, w = n >> 2;
    n &= 3;
    asm volatile("rep stosl; mov %3,%%ecx; rep stosb" : "+D"(d), "+c"(w) : "a"(v), "r"(n) : "memory");
    return r;
}
void *memmove(void *d, const void *s, u32 n) {
    if ((u32)d <= (u32)s || (u32)d >= (u32)s + n) return memcpy(d, s, n);
    u8 *a = (u8 *)d + n;
    const u8 *b = (const u8 *)s + n;
    while (n--)
        *--a = *--b;
    return d;
}
int memcmp(const void *a, const void *b, u32 n) {
    const u8 *x = a, *y = b;
    for (; n--; x++, y++)
        if (*x != *y) return *x - *y;
    return 0;
}
u32 strlen(const char *s) {
    u32 n = 0;
    while (s[n])
        n++;
    return n;
}
int strcmp(const char *a, const char *b) {
    while (*a && *a == *b)
        a++, b++;
    return (u8)*a - (u8)*b;
}
int strncmp(const char *a, const char *b, u32 n) {
    while (n && *a && *a == *b)
        a++, b++, n--;
    return n ? (u8)*a - (u8)*b : 0;
}
char *strchr(const char *s, int c) {
    for (;; s++) {
        if (*s == c) return (char *)s;
        if (!*s) return NULL;
    }
}
char *strstr(const char *h, const char *n) {
    u32 l = strlen(n);
    for (;; h++) {
        if (!strncmp(h, n, l)) return (char *)h;
        if (!*h) return NULL;
    }
}
void strlcpy(char *d, const char *s, u32 n) {
    if (!n) return;
    while (--n && *s)
        *d++ = *s++;
    *d = 0;
}
int atoi(const char *s) {
    int n = 0, g = *s == '-';
    if (g) s++;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + *s++ - '0';
    return g ? -n : n;
}
// Supports %d %u %x %c %s %p %% with '-', '0' and width.
int vsnprintf(char *o, u32 cap, const char *f, va_list ap) {
    u32 n = 0;
#define PUT(ch)                                                                                              \
    do {                                                                                                     \
        if (n + 1 < cap) o[n] = (ch);                                                                        \
        n++;                                                                                                 \
    } while (0)
    for (; *f; f++) {
        if (*f != '%') {
            PUT(*f);
            continue;
        }
        int left = 0, zero = 0, w = 0;
        f++;
        for (;; f++) {
            if (*f == '-')
                left = 1;
            else if (*f == '0')
                zero = 1;
            else
                break;
        }
        while (*f >= '0' && *f <= '9')
            w = w * 10 + *f++ - '0';
        char b[16];
        const char *s = b;
        int len = 0, neg = 0;
        b[1] = 0;
        switch (*f) {
        case 'c':
            b[0] = va_arg(ap, int);
            len = 1;
            break;
        case 's':
            s = va_arg(ap, char *);
            if (!s) s = "(null)";
            len = strlen(s);
            break;
        case 'd':
        case 'u':
        case 'x':
        case 'p': {
            u32 v = va_arg(ap, u32), base = *f == 'd' || *f == 'u' ? 10 : 16;
            char *p = b + 15;
            *p = 0;
            if (*f == 'd' && (s32)v < 0) neg = 1, v = -v;
            do
                *--p = "0123456789abcdef"[v % base];
            while (v /= base);
            if (neg && !zero) *--p = '-', neg = 0;
            s = p;
            len = b + 15 - p;
            break;
        }
        case '%':
            b[0] = '%';
            len = 1;
            break;
        default:
            b[0] = *f;
            len = 1;
            if (!*f) f--;
        }
        if (neg) {
            PUT('-');
            w--;
        }
        if (!left)
            for (int i = len; i < w; i++)
                PUT(zero ? '0' : ' ');
        for (int i = 0; i < len; i++)
            PUT(s[i]);
        if (left)
            for (int i = len; i < w; i++)
                PUT(' ');
    }
    if (cap) o[n < cap ? n : cap - 1] = 0;
    return n;
}
int snprintf(char *o, u32 c, const char *f, ...) {
    va_list a;
    va_start(a, f);
    int n = vsnprintf(o, c, f, a);
    va_end(a);
    return n;
}
