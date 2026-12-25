// The kernel's test suite. As pid 1 (kernel command line "test") it powers the machine off with a result.
#include "libc.h"
#include "nn.h"
static int fails, count;
static void ok(int c, const char *n) {
    count++;
    if (!c) fails++;
    printf("%s %s\n", c ? "\033[32mok\033[0m  " : "\033[31mFAIL\033[0m", n);
}
// Free memory belongs to the whole machine, so these checks only count when nothing else is running.
static int alone;
static void ok_mem(int c, const char *n) {
    if (alone || c)
        ok(c, n);
    else
        printf("skip %s (other programs are using memory)\n", n);
}
static int child(void (*f)(void)) {
    int st = -1, p = fork();
    if (!p) {
        f();
        exit(0);
    }
    int r;
    while ((r = wait(&st)) != p && r > 0)
        ;
    return st;
}
static volatile int g = 1;
static char big[300000];
static void t_cow(void) {
    g = 2;
    exit(g == 2 ? 7 : 1);
}
static void t_null(void) {
    *(volatile int *)0 = 1;
}
static void t_kw(void) {
    *(volatile int *)0xC0100000 = 1;
}
static void t_kr(void) {
    g = *(volatile int *)0xC0100000;
}
static void t_text(void) {
    *(volatile char *)&t_text = 0;
}
static void t_cli(void) {
    asm volatile("cli");
}
static void t_div(void) {
    asm volatile("div %0" ::"r"(0), "a"(1), "d"(0));
}
static __attribute__((noinline, optimize("O0"))) int deep(int n) {
    volatile char pad[1000];
    pad[0] = n;
    return n ? deep(n - 1) + pad[0] * 0 + 1 : 0;
}
static void t_stack(void) {
    exit(deep(700) == 700 ? 3 : 1);
}
static void t_over(void) {
    deep(5000);
}
static void t_fpu(void) {
    float k = getpid(), s = 0;
    for (int i = 0; i < 300; i++) {
        s += k;
        asm volatile("" ::"x"(s));
        for (volatile int j = 0; j < 20000; j++)
            ;
    }
    exit(s == k * 300 ? 0 : 1);
}
static void t_oom(void) {
    for (;;) {
        char *q = sbrk(1 << 20);
        for (int i = 0; i < 1 << 20; i += 4096)
            q[i] = 1;
    }
}
static void t_spin(void) {
    for (;;)
        ;
}
static int reap(int p) {  // wait for one particular child
    int st = -1, r;
    while ((r = wait(&st)) != p && r > 0)
        ;
    return r == p ? st : -1;
}
static void t_detach(void) {  // our only child leaves while we wait for it: wait() must give up
    if (!fork()) {
        sleep(50);
        detach();
        exit(0);
    }
    int st;
    exit(wait(&st) == -1 ? 5 : 1);
}
static void t_longsleep(void) {
    sleep(42949700);
    exit(0);
}
static void t_x87(void) {
    u16 cw = 0x37B;  // unmask divide by zero
    asm volatile("fldcw %0; fld1; fldz; fdivrp; fwait" ::"m"(cw));
}
// A window owner forks and dies; the child then gets the same window slot and address.
static void t_winslot(void) {
    struct win w;
    win_open(&w, 200, 200, 0, 40, 0, "test");
    w.px[0] = 0x1111;
    int f[2];
    pipe(f);
    if (fork()) exit(0);
    close(f[0]);
    sleep(50);
    win_open(&w, 200, 200, 0, 40, 0, "test");
    exit(0);
}
static void t_badelf(void) {  // a program whose zeroed data would run on into the window area
    u32 h[21] = {0x464C457F, 1, 0, 0, 3 << 16 | 2, 1, 0x3FFFF000, 52,       0, 0,   32 << 16 | 52,
                 1,          0, 1, 0, 0x3FFFF000,  0, 0,          0x300000, 6, 4096};
    int f = open("/tmp/elf", O_WRITE | O_CREATE | O_TRUNC);
    write(f, h, sizeof h);
    close(f);
    int r = exec("/tmp/elf", (char *[]){"elf", NULL});
    exit(r == -1 ? 4 : 1);
}
static void t_innocent(void) {
    char *q = sbrk(4 << 20);
    for (int i = 0; i < 4 << 20; i += 4096)
        q[i] = 1;
}
int main(int c, char **v) {
    (void)c;
    (void)v;
    int boot = alone = getpid() == 1;
    struct sysinfo a, b;
    int st, p, fd[2];
    static char buf[4096];
    for (int i = 0; i < 30; i++)
        child(t_null);  // warm the kernel's free lists before measuring leaks
    sysinfo(&a);
    ok(child(t_cow) == 7 && g == 1, "fork: child's writes stay private (copy on write)");
    ok(child(t_null) == 139, "null pointer write kills only that process");
    ok(child(t_kw) == 139 && child(t_kr) == 139, "user code cannot write or read kernel memory");
    ok(child(t_text) == 139, "program code is read-only");
    ok(child(t_cli) == 141, "privileged instruction faults");
    ok(child(t_div) == 128, "divide by zero is contained");
    ok(child(t_stack) == 3, "stack grows on demand");
    ok(child(t_over) == 139, "runaway recursion hits the stack limit");
    ok(child(t_oom) == 150, "a program that eats all the RAM is killed");
    ok(write(1, (void *)0xC0100000, 16) == -1 && write(1, (void *)0x10, 4) == -1 &&
           read(0, (void *)0xC0100000, 4) == -1 && open((void *)0xFFFFFFF0, 1) == -1,
       "system calls reject bad pointers");
    ok(SYS(SYS_read, 99, buf, 1, 0, 0) == -1 && SYS(999, 0, 0, 0, 0, 0) == -1 &&
           SYS(-1, 0, 0, 0, 0, 0) == -1 && exec("/readme", (char *[]){"x", NULL}) == -1 &&
           exec("/bin/sh", (char **)0x10) == -1,
       "bad descriptors, calls and programs are refused");
    {
        char *q = sbrk(8 << 20);
        struct sysinfo x, y;
        sysinfo(&x);
        q[0] = 1;
        q[5 << 20] = 2;
        sysinfo(&y);
        ok_mem(x.mem_free - y.mem_free <= 5 && q[4 << 20] == 0, "8 MB heap costs memory only where touched");
    }
    {
        int n = pipe(fd);
        p = fork();
        if (!p) {
            close(fd[0]);
            for (u32 i = 0; i < sizeof big; i++)
                big[i] = i * 7;
            write(fd[1], big, sizeof big);
            exit(0);
        }
        close(fd[1]);
        u32 t = 0;
        int r, bad = n;
        while ((r = read(fd[0], buf, sizeof buf)) > 0)
            for (int i = 0; i < r; i++, t++)
                bad |= buf[i] != (char)(t * 7);
        close(fd[0]);
        wait(&st);
        ok(!bad && t == sizeof big, "300 KB through a 2 KB pipe, in order, then end of file");
    }
    {
        pipe(fd);
        close(fd[0]);
        ok(write(fd[1], "x", 1) == -1, "writing to a pipe nobody reads fails");
        close(fd[1]);
    }
    {
        int f = open("/tmp/t", O_WRITE | O_CREATE | O_TRUNC);
        int w = write(f, big, sizeof big);
        seek(f, 10);
        write(f, "hello", 5);
        close(f);
        f = open("/tmp/t", O_READ);
        seek(f, 10);
        read(f, buf, 5);
        struct dirent d[8];
        int k = readdir("/tmp", d, 8), sz = 0;
        for (int i = 0; i < k; i++)
            if (!strcmp(d[i].name, "t")) sz = d[i].size;
        unlink("/tmp/t");
        int gone = open("/tmp/t", O_READ) < 0, still = read(f, buf + 5, 3) == 3;
        close(f);
        ok(w == sizeof big && !memcmp(buf, "hello", 5) && sz == sizeof big && gone && still,
           "files: write, seek, list, delete while open");
    }
    {
        mkdir("/tmp/a");
        mkdir("/tmp/a/b");
        int e = chdir("/tmp/a/b"), f = open("../f", O_WRITE | O_CREATE);
        close(f);
        int s = open("/tmp/a/f", O_READ);
        close(s);
        int busy = unlink("/tmp/a") == -1;
        chdir("/");
        unlink("/tmp/a/f");
        unlink("/tmp/a/b");
        ok(!e && f >= 0 && s >= 0 && busy && !unlink("/tmp/a"), "directories, .. and relative paths");
    }
    {
        int k = 0;
        for (int i = 0; i < 6; i++)
            if (!fork()) t_fpu();
        int bad = 0;
        while (k < 6 && wait(&st) > 0)
            k++, bad |= st;
        ok(k == 6 && !bad, "floating point survives context switches");
    }
    {
        p = fork();
        if (!p) t_spin();
        u32 t = ticks();
        sleep(50);
        t = ticks() - t;
        int q = kill(p), r = wait(&st);
        ok(t >= 5 && t < 100 && !q && r == p && st == 137, "infinite loop is preempted, then killed");
    }
    {
        p = fork();
        if (!p) {
            for (int i = 0; i < 3; i++)
                if (!fork()) t_spin();
            sleep(60000);
            exit(0);
        }
        struct pinfo pi[64];
        for (int i = 0, kids = 0; i < 100 && kids < 3; i++) {  // wait until all three really exist
            sleep(20);
            int k = ps(pi, 64);
            kids = 0;
            for (int j = 0; j < k; j++)
                kids += pi[j].ppid == p;
        }
        int n = killtree(p);
        kill(p);
        wait(&st);
        sleep(50);
        int k = ps(pi, 64), left = 0;
        for (int i = 0; i < k; i++)
            left += pi[i].ppid == p;
        ok(n == 3 && !left, "killing a process tree (Ctrl-C)");
        if (boot)
            for (int i = 0; i < 3; i++)
                wait(&st);
    }
    {
        int n = 0;
        while ((p = fork()) > 0)
            n++;
        if (!p) {
            sleep(60000);
            exit(0);
        }
        killtree(getpid());
        int k = 0;
        while (k < n && wait(&st) > 0)
            k++;
        ok(n > 20 && k == n, "fork until the process table is full, then recover");
    }
    {
        char *av[] = {"sh", "-c", "cat /readme | grep fork | wc > /tmp/o", NULL};
        p = spawn("/bin/sh", av);
        while (wait(&st) != p)
            ;
        int f = open("/tmp/o", O_READ), n = read(f, buf, 100);
        close(f);
        unlink("/tmp/o");
        buf[n > 0 ? n : 0] = 0;
        ok(atoi(buf) > 0, "shell pipeline with redirection");
    }
    {
        int good = 0;
        for (int i = 0; i < 20; i++) {
            float in[64], o[10];
            for (int k = 0; k < 64; k++)
                in[k] = SX[i][k] / 16.f;
            net(in, o);
            int m = 0;
            for (int k = 1; k < 10; k++)
                if (o[k] > o[m]) m = k;
            good += m == SY[i];
        }
        ok(good == 20, "neural net agrees with scikit-learn on 20 images");
    }
    {
        void *x[50];
        int bad = 0;
        for (int i = 0; i < 50; i++) {
            x[i] = malloc(i * 97 + 1);
            memset(x[i], i, i * 97 + 1);
        }
        for (int i = 0; i < 50; i++)
            for (int k = 0; k < i * 97 + 1; k++)
                bad |= ((u8 *)x[i])[k] != i;
        for (int i = 0; i < 50; i += 2)
            free(x[i]);
        for (int i = 1; i < 50; i += 2)
            free(x[i]);
        ok(!bad, "malloc and free");
    }
    {
        char n[] = "/tmp/n0", want[60], got[60], first;
        memset(want, 'x', 60);
        for (int i = 0; i < 9; i++) {
            n[6] = '0' + i;
            int f = open(n, O_WRITE | O_CREATE | O_TRUNC);
            write(f, want, 60);
            close(f);
        }
        unlink("/tmp/n4");
        int f = open("/readme", O_READ | O_WRITE), bad = 0;
        read(f, &first, 1);
        seek(f, 0);
        write(f, &first, 1);
        close(f);
        for (int i = 0; i < 9; i++) {
            if (i == 4) continue;
            n[6] = '0' + i;
            f = open(n, O_READ);
            bad |= read(f, got, 60) != 60 || memcmp(got, want, 60);
            close(f);
            unlink(n);
        }
        ok(!bad, "writing to a boot-image file leaves other files alone");
    }
    ok(child(t_badelf) == 4, "exec refuses a program that overlaps the window area");
    unlink("/tmp/elf");
    {
        struct sysinfo x, y;
        for (int i = 0; i < 4; i++) {
            if (i == 1) sysinfo(&x);
            child(t_winslot);
            sleep(150);
        }
        if (boot)
            while (wait(&st) > 0)
                ;
        sysinfo(&y);
        ok_mem(x.mem_free - y.mem_free <= 4 || y.mem_free > x.mem_free, "a reused window slot leaks nothing");
    }
    {
        p = fork();
        if (!p) t_detach();
        sleep(400);
        kill(p);
        ok(reap(p) == 5, "wait() returns when the last child detaches");
        p = fork();
        if (!p) t_longsleep();
        sleep(100);
        kill(p);
        ok(reap(p) == 137, "a twelve-hour sleep does not return early");
        ok(kill(0) == -1, "there is no process 0 to kill");
        st = child(t_x87);
        if (st == 0 && !alone)  // QEMU raises the exception; the v86 browser emulator never does
            printf("skip x87 exceptions reach the kernel (this emulator does not raise them)\n");
        else
            ok(st == 144, "x87 exceptions reach the kernel");
        ok(!malloc(0xFFFFFFF8), "malloc refuses impossible sizes");
    }
    {
        int f = open("/dev/console", O_WRITE);
        memset(big, 0, 8192);
        int r = write(f, big, 8192);
        close(f);
        ok(r > 0 && r <= 4096, "one console write cannot hold the machine");
    }
    {
        int hog = fork();
        if (!hog) {
            struct sysinfo x;
            do {
                char *q = sbrk(1 << 16);
                for (int i = 0; i < 1 << 16; i += 4096)
                    q[i] = 1;
                sysinfo(&x);
            } while (x.mem_free > 300);
            sleep(60000);
            exit(0);
        }
        sleep(400);
        int inn = fork(), a1 = -1, a2 = -1, r;
        if (!inn) {
            t_innocent();
            exit(0);
        }
        sleep(400);
        kill(hog);
        while ((r = wait(&st)) > 0) {
            if (r == inn) a1 = st;
            if (r == hog) a2 = st;
            if (a1 >= 0 && a2 >= 0) break;
        }
        ok(a1 == 0 && a2 == 150, "when RAM runs out, the biggest user dies, not a bystander");
    }
    {
        pipe(fd);
        p = fork();
        if (!p) {
            dup2(fd[0], 0);
            close(fd[0]);
            close(fd[1]);
            int f = open("/tmp/o", O_WRITE | O_CREATE | O_TRUNC);
            dup2(f, 1);
            exec("/bin/sh", (char *[]){"sh", NULL});
            exit(1);
        }
        close(fd[0]);
        write(fd[1], "echo one\necho \"; >x\" '|'\n", 25);
        close(fd[1]);
        reap(p);
        int f = open("/tmp/o", O_READ), n = read(f, buf, 4000);
        close(f);
        unlink("/tmp/o");
        buf[n > 0 ? n : 0] = 0;
        ok(strstr(buf, "one\n") && strstr(buf, "; >x |\n") && !strstr(buf, "missing"),
           "shell keeps typed-ahead lines and quoted operators");
    }
    {
        char *av[] = {"sh", "-c", "cat /readme | wc > /dev/null", NULL};
        struct sysinfo x, y;
        for (int i = 0; i < 25; i++) {
            if (i == 5) sysinfo(&x);
            p = spawn("/bin/sh", av);
            while (wait(&st) != p)
                ;
        }
        sysinfo(&y);
        ok_mem(x.mem_free == y.mem_free, "20 shell pipelines later, not one page is missing");
    }
    sysinfo(&b);
    {
        int lost = (int)a.mem_free - (int)b.mem_free;
        ok_mem(lost < 150, "no memory leaked");
        printf("     (%d pages still in use by this process and kernel pools)\n", lost);
    }
    printf("%d of %d passed\n", count - fails, count);
    if (boot) {
        if (fails) {
            printf("RESULT: FAIL\n");
            asm volatile("ud2");
        }
        printf("RESULT: PASS\n");
        poweroff();
    }
    return fails != 0;
}
