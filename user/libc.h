// The whole C library for StuntOS programs.
#pragma once
#include "lib.h"
int sys(int n, ...);
#define SYS(n, a, b, c, d, e) syscall5(n, (int)(a), (int)(b), (int)(c), (int)(d), (int)(e))
static inline int syscall5(int n, int a, int b, int c, int d, int e) {
    asm volatile("int $0x80" : "+a"(n) : "b"(a), "c"(b), "d"(c), "S"(d), "D"(e) : "memory");
    return n;
}
static inline void exit(int s) {
    SYS(SYS_exit, s, 0, 0, 0, 0);
    for (;;)
        ;
}
static inline int fork(void) {
    return SYS(SYS_fork, 0, 0, 0, 0, 0);
}
static inline int exec(const char *p, char **av) {
    return SYS(SYS_exec, p, av, 0, 0, 0);
}
static inline int wait(int *st) {
    return SYS(SYS_wait, st, 0, 0, 0, 0);
}
static inline int getpid(void) {
    return SYS(SYS_getpid, 0, 0, 0, 0, 0);
}
static inline int kill(int p) {
    return SYS(SYS_kill, p, 0, 0, 0, 0);
}
static inline int killtree(int p) {
    return SYS(SYS_killtree, p, 0, 0, 0, 0);
}
static inline int detach(void) {
    return SYS(SYS_detach, 0, 0, 0, 0, 0);
}
static inline int yield(void) {
    return SYS(SYS_yield, 0, 0, 0, 0, 0);
}
static inline int sleep(int ms) {
    return SYS(SYS_sleep, ms, 0, 0, 0, 0);
}
static inline u32 ticks(void) {
    return SYS(SYS_ticks, 0, 0, 0, 0, 0);
}
static inline int gettime(struct rtc *t) {
    return SYS(SYS_time, t, 0, 0, 0, 0);
}
static inline void *sbrk(int n) {
    return (void *)SYS(SYS_sbrk, n, 0, 0, 0, 0);
}
static inline int open(const char *p, int fl) {
    return SYS(SYS_open, p, fl, 0, 0, 0);
}
static inline int close(int f) {
    return SYS(SYS_close, f, 0, 0, 0, 0);
}
static inline int read(int f, void *b, u32 n) {
    return SYS(SYS_read, f, b, n, 0, 0);
}
static inline int write(int f, const void *b, u32 n) {
    return SYS(SYS_write, f, b, n, 0, 0);
}
static inline int seek(int f, u32 o) {
    return SYS(SYS_seek, f, o, 0, 0, 0);
}
static inline int pipe(int *p) {
    return SYS(SYS_pipe, p, 0, 0, 0, 0);
}
static inline int dup2(int a, int b) {
    return SYS(SYS_dup2, a, b, 0, 0, 0);
}
static inline int readdir(const char *p, struct dirent *d, int n) {
    return SYS(SYS_readdir, p, d, n, 0, 0);
}
static inline int unlink(const char *p) {
    return SYS(SYS_unlink, p, 0, 0, 0, 0);
}
static inline int mkdir(const char *p) {
    return SYS(SYS_mkdir, p, 0, 0, 0, 0);
}
static inline int chdir(const char *p) {
    return SYS(SYS_chdir, p, 0, 0, 0, 0);
}
static inline int ps(struct pinfo *p, int n) {
    return SYS(SYS_ps, p, n, 0, 0, 0);
}
static inline int sysinfo(struct sysinfo *s) {
    return SYS(SYS_sysinfo, s, 0, 0, 0, 0);
}
static inline int ready(int f) {
    return SYS(SYS_ready, f, 0, 0, 0, 0);
}  // would read() return at once?
static inline int poweroff(void) {
    return SYS(SYS_poweroff, 0, 0, 0, 0, 0);
}
void printf(const char *, ...) __attribute__((format(printf, 1, 2)));
void *malloc(u32);
void free(void *);
u32 rnd(void);
void srnd(u32);
int spawn(const char *path, char **av);  // fork + exec, returns pid
// ---- windows ----
struct win {
    int id, w, h;
    u32 *px;
};
int win_open(struct win *, int w, int h, int x, int y, int flags, const char *title);
int win_event(struct win *, struct event *);  // 1 if there was one. Exits the program on close.
void win_wait(int fd, int ms);
void win_show(struct win *);
void win_show_rect(struct win *, int x, int y, int w, int h);
void rect(struct win *, int x, int y, int w, int h, u32 c);
void disc(struct win *, int cx, int cy, int r, u32 c);
void rrect(struct win *, int x, int y, int w, int h, int r, u32 c);
void text(struct win *, int x, int y, const char *s, u32 c, int scale);
void textf(struct win *, int x, int y, u32 c, const char *f, ...) __attribute__((format(printf, 5, 6)));
u32 mix(u32 a, u32 b, int t);  // t = 0..256
// ---- float maths (SSE) ----
static inline float sqrtf(float x) {
    asm("sqrtss %0,%0" : "+x"(x));
    return x;
}
static inline float fabsf(float x) {
    return x < 0 ? -x : x;
}
float sinf(float);
static inline float cosf(float x) {
    return sinf(x + 1.5707963f);
}
