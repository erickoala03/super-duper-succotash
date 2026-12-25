// Live view of what the kernel is doing.
#include "libc.h"
#define W 400
#define H 280
#define N 120
static struct win w;
static int cpu[N];
static void bar(int y, const char *l, int pct, u32 c, const char *v) {
    text(&w, 14, y, l, 0xD6E4E2, 1);
    rrect(&w, 74, y + 3, 200, 10, 4, 0x21484B);
    if (pct > 3) rrect(&w, 74, y + 3, 2 * pct, 10, 4, c);
    text(&w, 288, y, v, 0xD6E4E2, 1);
}
int main(int c, char **v) {
    (void)c;
    (void)v;
    win_open(&w, W, H, 596, 40, 0, "Monitor");
    struct sysinfo a, b;
    sysinfo(&a);
    static struct pinfo p[64], q[64];
    int nq = 0;
    struct event e;
    for (;;) {
        sleep(500);
        while (win_event(&w, &e))
            ;
        sysinfo(&b);
        u32 dt = b.ticks - a.ticks;
        if (!dt) continue;
        int busy = 100 - (b.idle - a.idle) * 100 / dt;
        memmove(cpu, cpu + 1, sizeof cpu - sizeof *cpu);
        cpu[N - 1] = busy;
        rect(&w, 0, 0, W, H, 0x16373A);
        for (int i = 0; i < N; i++) {
            int h = cpu[i] * 56 / 100;
            int x = 14 + i * 3 + 3;
            rect(&w, x, 72 - h, 3, h, 0x2F7F80);
            rect(&w, x, 72 - h, 3, 2, 0x9BE0D4);
        }
        rect(&w, 14, 73, W - 28, 1, 0x3E6D70);
        char s[40];
        snprintf(s, 40, "%d%%", busy);
        bar(82, "CPU", busy, 0x9BE0D4, s);
        u32 used = b.mem_total - b.mem_free;
        snprintf(s, 40, "%u/%u MB", used / 256, b.mem_total / 256);
        bar(102, "Memory", used * 100 / b.mem_total, 0xFFC36B, s);
        textf(&w, 14, 126, 0x8FB8B6, "%u switches/s  %u syscalls/s", (b.switches - a.switches) * HZ / dt,
              (b.syscalls - a.syscalls) * HZ / dt);
        textf(&w, 14, 144, 0x8FB8B6, "%u copy-on-write  %u on demand", b.cow_faults, b.demand_faults);
        int n = ps(p, 64);
        int d[64];
        for (int i = 0; i < n; i++) {
            d[i] = 0;
            for (int j = 0; j < nq; j++)
                if (q[j].pid == p[i].pid) d[i] = (p[i].ticks - q[j].ticks) * 100 / dt;
        }
        memcpy(q, p, sizeof p);
        nq = n;
        text(&w, 14, 170, "pid", 0x8FB8B6, 1);
        text(&w, 60, 170, "name", 0x8FB8B6, 1);
        text(&w, 220, 170, "cpu", 0x8FB8B6, 1);
        text(&w, 290, 170, "memory", 0x8FB8B6, 1);
        for (int r = 0; r < 5; r++) {
            int k = -1;
            for (int i = 0; i < n; i++)
                if (d[i] >= 0 && p[i].pid && (k < 0 || d[i] > d[k])) k = i;
            if (k < 0) break;
            int y = 190 + r * 17;
            textf(&w, 14, y, 0xF1F7F5, "%-5d %-18s %3d%% %8dK", p[k].pid, p[k].name, d[k], p[k].pages * 4);
            d[k] = -1;
        }
        a = b;
        win_show(&w);
    }
}
