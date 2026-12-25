#include "libc.h"
#include "font.h"
int main(int, char **);
__attribute__((section(".text.start"), used, force_align_arg_pointer)) void cstart(int argc, char **argv) {
    exit(main(argc, argv));
}
asm(".section .text.start,\"ax\"\n.globl _start\n_start: call cstart\n.text");
void printf(const char *f, ...) {
    char b[512];
    va_list a;
    va_start(a, f);
    int n = vsnprintf(b, 512, f, a);
    va_end(a);
    write(1, b, n > 511 ? 511 : n);
}
// First-fit allocator over sbrk().
struct blk {
    u32 size;
    struct blk *next;
};
static struct blk *fl;
void *malloc(u32 n) {
    if (n > 0x7FFFFFF0) return NULL;
    n = (n + 15) & ~7;
    struct blk **p = &fl;
    for (; *p; p = &(*p)->next)
        if ((*p)->size >= n) {
            struct blk *b = *p;
            if (b->size >= n + 32) {
                struct blk *r = (void *)((u8 *)b + n);
                r->size = b->size - n;
                r->next = b->next;
                b->size = n;
                *p = r;
            } else
                *p = b->next;
            return b + 1;
        }
    u32 ask = n < 65536 ? 65536 : n;
    struct blk *b = sbrk(ask);
    if ((int)b == -1) return NULL;
    b->size = ask;
    free(b + 1);
    return malloc(n - 8);
}
void free(void *v) {
    if (!v) return;
    struct blk *b = (struct blk *)v - 1, **p = &fl;
    while (*p && *p < b)
        p = &(*p)->next;
    b->next = *p;
    *p = b;
    for (struct blk *q = fl; q && q->next;)
        if ((u8 *)q + q->size == (u8 *)q->next)
            q->size += q->next->size, q->next = q->next->next;
        else
            q = q->next;
}
static u32 seed = 2463534242u;
void srnd(u32 s) {
    seed = s ? s : 1;
}
u32 rnd(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}
int spawn(const char *p, char **av) {
    int pid = fork();
    if (pid) return pid;
    exec(p, av);
    exit(127);
    return 0;
}
int win_open(struct win *w, int W, int H, int x, int y, int fl, const char *t) {
    w->w = W;
    w->h = H;
    w->id = SYS(SYS_win_create, W | H << 16, (x & 0xFFFF) | y << 16, fl, t, &w->px);
    if (w->id < 0) {
        printf("cannot open a window\n");
        exit(1);
    }
    return 0;
}
int win_event(struct win *w, struct event *e) {
    int r = SYS(SYS_win_poll, w->id, e, 0, 0, 0);
    if (r == 1 && e->type == EV_CLOSE) {
        killtree(getpid());  // take our children along; background jobs belong to init by now
        exit(0);
    }
    return r == 1;
}
void win_wait(int fd, int ms) {
    SYS(SYS_win_wait, fd, ms, 0, 0, 0);
}
void win_show_rect(struct win *w, int x, int y, int W, int H) {
    SYS(SYS_win_present, w->id, (x & 0xFFFF) | y << 16, W | H << 16, 0, 0);
}
void win_show(struct win *w) {
    win_show_rect(w, 0, 0, w->w, w->h);
}
u32 mix(u32 a, u32 b, int t) {
    u32 rb = ((a & 0xFF00FF) * (256 - t) + (b & 0xFF00FF) * t) >> 8,
        g = ((a & 0xFF00) * (256 - t) + (b & 0xFF00) * t) >> 8;
    return (rb & 0xFF00FF) | (g & 0xFF00);
}
static inline void px(struct win *w, int x, int y, u32 c) {
    if ((u32)x < (u32)w->w && (u32)y < (u32)w->h) w->px[y * w->w + x] = c;
}
void rect(struct win *w, int x, int y, int W, int H, u32 c) {
    int x1 = x + W, y1 = y + H;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > w->w) x1 = w->w;
    if (y1 > w->h) y1 = w->h;
    for (; y < y1; y++)
        for (int i = x; i < x1; i++)
            w->px[y * w->w + i] = c;
}
void disc(struct win *w, int cx, int cy, int r, u32 c) {
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i * i + j * j <= r * r + r / 2) px(w, cx + i, cy + j, c);
}
void rrect(struct win *w, int x, int y, int W, int H, int r, u32 c) {
    rect(w, x + r, y, W - 2 * r, H, c);
    rect(w, x, y + r, W, H - 2 * r, c);
    disc(w, x + r, y + r, r, c);
    disc(w, x + W - r - 1, y + r, r, c);
    disc(w, x + r, y + H - r - 1, r, c);
    disc(w, x + W - r - 1, y + H - r - 1, r, c);
}
void text(struct win *w, int x, int y, const char *s, u32 c, int k) {
    for (; *s; s++, x += 8 * k) {
        if (*s < 33 || *s > 126) continue;
        const u8 *g = font[*s - 32];
        for (int j = 0; j < 16 * k; j++)
            for (int i = 0; i < 8 * k; i++) {
                int a;
                if (k == 1)
                    a = g[j * 8 + i];
                else {  // bilinear when enlarged
                    int fx = (i * 2 + 1) * 128 / k - 128, fy = (j * 2 + 1) * 128 / k - 128;
                    if (fx < 0) fx = 0;
                    if (fy < 0) fy = 0;
                    int gx = fx >> 8, gy = fy >> 8, ux = fx & 255, uy = fy & 255, gx1 = gx < 7 ? gx + 1 : 7,
                        gy1 = gy < 15 ? gy + 1 : 15;
                    a = ((g[gy * 8 + gx] * (256 - ux) + g[gy * 8 + gx1] * ux) * (256 - uy) +
                         (g[gy1 * 8 + gx] * (256 - ux) + g[gy1 * 8 + gx1] * ux) * uy) >>
                        16;
                }
                int X = x + i, Y = y + j;
                if (a && (u32)X < (u32)w->w && (u32)Y < (u32)w->h)
                    w->px[Y * w->w + X] = mix(w->px[Y * w->w + X], c, a + 1);
            }
    }
}
void textf(struct win *w, int x, int y, u32 c, const char *f, ...) {
    char b[160];
    va_list a;
    va_start(a, f);
    vsnprintf(b, 160, f, a);
    va_end(a);
    text(w, x, y, b, c, 1);
}
float sinf(float x) {
    float k = x * 0.15915494f;
    k -= (int)k;
    if (k < 0) k += 1;
    float s = 1;
    if (k > .5f) k -= .5f, s = -1;
    if (k > .25f) k = .5f - k;
    x = k * 6.2831853f;
    float q = x * x;
    return s * x * (1 - q / 6 * (1 - q / 20 * (1 - q / 42 * (1 - q / 72))));
}
