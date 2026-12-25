// All the small commands in one program, chosen by the name it was started with.
#include "libc.h"
#define CMD(n) static int n##_(int c, char **v)
static char B[2048];
static int each(int c, char **v, void (*fn)(int)) {
    if (c < 2) fn(0);
    int r = 0;
    for (int i = 1; i < c; i++) {
        int f = open(v[i], O_READ);
        if (f < 0) {
            printf("%s: no such file\n", v[i]);
            r = 1;
            continue;
        }
        fn(f);
        close(f);
    }
    return r;
}
static void cat1(int f) {
    int n;
    while ((n = read(f, B, sizeof B)) > 0)
        if (write(1, B, n) < 0) exit(1);
    if (n < 0) printf("cat: that is a directory\n");
}
CMD(cat) {
    return each(c, v, cat1);
}
CMD(echo) {
    for (int i = 1; i < c; i++)
        printf("%s%s", v[i], i + 1 < c ? " " : "");
    printf("\n");
    return 0;
}
CMD(ls) {
    struct dirent *d = malloc(sizeof *d * 256);
    int n = readdir(c > 1 ? v[1] : ".", d, 256);
    if (n < 0) {
        printf("ls: not a directory\n");
        return 1;
    }
    for (int i = 0; i < n; i++) {
        if (d[i].type == T_DIR)
            printf("%8s  \033[34m%s/\033[0m\n", "", d[i].name);
        else if (d[i].type == T_FILE)
            printf("%8u  %s\n", d[i].size, d[i].name);
        else
            printf("%8s  \033[35m%s\033[0m\n", "device", d[i].name);
    }
    return 0;
}
static int L, W, Ch;
static void wc1(int f) {
    int n, in = 0;
    while ((n = read(f, B, sizeof B)) > 0)
        for (int i = 0; i < n; i++) {
            Ch++;
            if (B[i] == '\n') L++;
            int sp = B[i] == ' ' || B[i] == '\n' || B[i] == '\t';
            if (!sp && !in) W++;
            in = !sp;
        }
}
CMD(wc) {
    int r = each(c, v, wc1);
    printf("%d lines, %d words, %d bytes\n", L, W, Ch);
    return r;
}
static const char *pat;
static void grep1(int f) {
    static char l[1024];
    int k = 0, n;
    while ((n = read(f, B, sizeof B)) > 0)
        for (int i = 0; i < n; i++) {
            if (B[i] != '\n' && k < 1022) {
                l[k++] = B[i];
                continue;
            }
            l[k] = 0;
            if (strstr(l, pat)) printf("%s\n", l);
            k = 0;
        }
    l[k] = 0;
    if (k && strstr(l, pat)) printf("%s\n", l);
}
CMD(grep) {
    if (c < 2) {
        printf("usage: grep text [file]\n");
        return 2;
    }
    pat = v[1];
    return each(c - 1, v + 1, grep1);
}
CMD(ps) {
    (void)c;
    (void)v;
    struct pinfo p[64];
    int n = ps(p, 64);
    static const char *st[] = {"", "run", "sleep", "zombie"};
    printf("  PID PARENT STATE   CPU(s)   MEM  NAME\n");
    for (int i = 0; i < n; i++)
        printf("%5d %6d %-6s %4d.%02d %4dK  %s\n", p[i].pid, p[i].ppid, st[p[i].state], p[i].ticks / HZ,
               p[i].ticks % HZ, p[i].pages * 4, p[i].name);
    return 0;
}
CMD(kill) {
    for (int i = 1; i < c; i++)
        if (kill(atoi(v[i])) < 0) printf("kill: no process %s\n", v[i]);
    return 0;
}
CMD(killall) {
    struct pinfo p[64];
    int n = ps(p, 64), k = 0;
    for (int i = 0; i < n; i++)
        if (c > 1 && !strcmp(p[i].name, v[1]) && !kill(p[i].pid)) k++;
    printf("killed %d\n", k);
    return 0;
}
CMD(free) {
    (void)c;
    (void)v;
    struct sysinfo s;
    sysinfo(&s);
    printf("%u MB total, %u MB free\n%u copy-on-write copies, %u pages supplied on demand\n",
           s.mem_total / 256, s.mem_free / 256, s.cow_faults, s.demand_faults);
    return 0;
}
CMD(uptime) {
    (void)c;
    (void)v;
    struct sysinfo s;
    sysinfo(&s);
    printf("up %u s, %u%% idle, %u context switches, %u system calls\n", s.ticks / HZ,
           s.idle / (s.ticks / 100 + 1), s.switches, s.syscalls);
    return 0;
}
CMD(mkdir) {
    for (int i = 1; i < c; i++)
        if (mkdir(v[i]) < 0) printf("mkdir: cannot create %s\n", v[i]);
    return 0;
}
CMD(rm) {
    for (int i = 1; i < c; i++)
        if (unlink(v[i]) < 0) printf("rm: cannot remove %s\n", v[i]);
    return 0;
}
CMD(cp) {
    if (c != 3) {
        printf("usage: cp from to\n");
        return 2;
    }
    int a = open(v[1], O_READ), b = open(v[2], O_WRITE | O_CREATE | O_TRUNC), n;
    if (a < 0 || b < 0) {
        printf("cp: cannot open files\n");
        return 1;
    }
    while ((n = read(a, B, sizeof B)) > 0)
        write(b, B, n);
    return 0;
}
CMD(sleep) {
    sleep(c > 1 ? atoi(v[1]) * 1000 : 1000);
    return 0;
}
CMD(clear) {
    (void)c;
    (void)v;
    printf("\033[J");
    return 0;
}
CMD(hexdump) {
    if (c < 2) return 2;
    int f = open(v[1], O_READ), n, o = 0;
    if (f < 0) {
        printf("hexdump: no such file\n");
        return 1;
    }
    while (o < 512 && (n = read(f, B, 16)) > 0) {
        printf("%04x  ", o);
        for (int i = 0; i < 16; i++)
            if (i < n)
                printf("%02x ", (u8)B[i]);
            else
                printf("   ");
        for (int i = 0; i < n; i++)
            printf("%c", B[i] >= 32 && B[i] < 127 ? B[i] : '.');
        printf("\n");
        o += n;
    }
    return 0;
}
CMD(crash) {
    (void)c;
    (void)v;
    printf("writing to address 0xC0100000, where the kernel lives...\n");
    *(volatile int *)0xC0100000 = 0;
    return 0;
}
CMD(spin) {
    (void)c;
    (void)v;
    for (;;)
        ;
    return 0;
}
CMD(hog) {
    (void)c;
    (void)v;
    int mb = 0;
    for (;;) {
        char *p = sbrk(1 << 20);
        if ((int)p == -1) break;
        for (int i = 0; i < 1 << 20; i += 4096)
            p[i] = 1;
        printf("%d MB\r", ++mb);
    }
    printf("sbrk refused\n");
    return 0;
}
CMD(poweroff) {
    (void)c;
    (void)v;
    return poweroff();
}
CMD(help) {
    (void)c;
    (void)v;
    printf("\033[33mfiles\033[0m      ls cat cp rm mkdir cd echo wc grep hexdump "
           "clear\n\033[33mprocesses\033[0m  "
           "ps kill killall sleep uptime free, and 'spin &' to burn CPU\n\033[33mbreak it\033[0m   crash "
           "(write to kernel memory), hog (eat all the RAM)\n"
           "\033[33mwindows\033[0m    ray chess digits chip8 pong sysmon term (add & to keep "
           "typing)\n\033[33mshell\033[0m      a | b    a > file    a >> file    a < file    a &    a ; b    "
           "Ctrl-C  Ctrl-D  exit  poweroff\n\033[33mcheck it\033[0m   tests (runs the kernel's own test "
           "suite)\n");
    return 0;
}
int main(int c, char **v) {
    static const struct {
        const char *n;
        int (*f)(int, char **);
    } T[] = {
#define E(n) {#n, n##_}
        E(cat),     E(echo),    E(ls),     E(wc),    E(grep), E(ps),       E(kill),
        E(killall), E(free),    E(uptime), E(mkdir), E(rm),   E(cp),       E(sleep),
        E(clear),   E(hexdump), E(crash),  E(spin),  E(hog),  E(poweroff), E(help)};
    for (u32 i = 0; i < sizeof T / sizeof *T; i++)
        if (!strcmp(T[i].n, v[0])) return T[i].f(c, v);
    dup2(2, 1);
    printf("sh: %s: not found (try 'help')\n", v[0]);
    return 127;
}
