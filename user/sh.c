// The shell: pipes, redirection, background jobs. About as small as one can be and still be useful.
#include "libc.h"
static char buf[512], tok[1024];
static char *av[64];
static char isop[64];  // is av[i] an operator, or an ordinary word that merely looks like one ("|")?
static int n;
static int split(char *s) {  // "a|b>c" -> a | b > c ; quotes keep spaces
    char *o = tok;
    n = 0;
    while (*s) {
        while (*s == ' ' || *s == '\t')
            s++;
        if (!*s) break;
        if (n == 62) return -1;
        isop[n] = strchr("|<>&;", *s) != NULL;
        av[n++] = o;
        if (isop[n - 1]) {
            *o++ = *s++;
            if (s[-1] == '>' && *s == '>') *o++ = *s++;
            *o++ = 0;
            o[0] = 0;
            continue;
        }
        char q = 0;
        while (*s && (q || !strchr(" \t|<>&;", *s))) {
            if (q ? *s == q : (*s == '"' || *s == '\'')) {
                q = q ? 0 : *s;
                s++;
            } else
                *o++ = *s++;
        }
        if (q) return -1;
        *o++ = 0;
    }
    av[n] = NULL;
    return n;
}
static void child(int from, int k) {  // apply redirections, then become the program
    char *arg[33], **a = av + from;
    int c = 0;
    for (int i = 0; i < k; i++) {
        if (isop[from + i]) {
            if (i + 1 >= k) {
                printf("sh: missing file name\n");
                exit(2);
            }
            char t = a[i][0];
            int ap = a[i][1] == '>';
            int f = open(a[++i], t == '<' ? O_READ : O_WRITE | O_CREATE | (ap ? O_APPEND : O_TRUNC));
            if (f < 0) {
                printf("sh: cannot open %s\n", a[i]);
                exit(1);
            }
            dup2(f, t == '<' ? 0 : 1);
            close(f);
        } else if (c < 32)
            arg[c++] = a[i];
    }
    arg[c] = NULL;
    if (!c) exit(0);
    char p[64];
    if (strchr(arg[0], '/')) {
        exec(arg[0], arg);
        if (!strncmp(arg[0], "/bin/", 5)) {  // most commands are not files but parts of box
            char *full = arg[0];
            arg[0] += 5;
            exec("/bin/box", arg);
            arg[0] = full;
        }
    } else {
        snprintf(p, 64, "/bin/%s", arg[0]);
        exec(p, arg);
        exec("/bin/box", arg);
    }
    dup2(2, 1);
    printf("sh: %s: not found (try 'help')\n", arg[0]);
    exit(127);
}
static void run(int a, int b, int bg) {  // av[a..b) is one pipeline
    if (a == b) return;
    if (!strcmp(av[a], "cd")) {
        if (chdir(b - a > 1 ? av[a + 1] : "/") < 0) printf("cd: no such directory\n");
        return;
    }
    if (!strcmp(av[a], "exit")) exit(0);
    int in = -1, kids = 0, last = 0;
    for (int i = a;; i++) {
        if (i < b && !(isop[i] && av[i][0] == '|')) continue;
        int p[2] = {-1, -1};
        if (i < b) pipe(p);
        int pid = fork();
        if (pid < 0) {
            printf("sh: cannot start another process\n");
            if (p[0] >= 0) close(p[0]), close(p[1]);
            break;
        }
        if (!pid) {
            if (bg) detach();
            if (in >= 0) dup2(in, 0), close(in);
            if (p[1] >= 0) dup2(p[1], 1), close(p[1]), close(p[0]);
            child(a, i - a);
        }
        last = pid;
        kids++;
        if (in >= 0) close(in);
        if (p[1] >= 0) close(p[1]);
        in = p[0];
        a = i + 1;
        if (i >= b) break;
    }
    if (in >= 0) close(in);
    if (bg) {
        printf("[%d] running in the background\n", last);
        return;
    }
    while (kids) {
        int st, pid = wait(&st);
        if (pid < 0) break;
        kids--;
        if (st == EXIT_SEGFAULT)
            printf("\033[31msegmentation fault\033[0m: pid %d touched memory it does not own, so it was "
                   "killed.\n",
                   pid);
        else if (st == EXIT_NOMEM)
            printf("\033[31mout of memory\033[0m: the machine is full, so pid %d was killed.\n", pid);
        else if (st >= 128 && st != EXIT_KILLED)
            printf("\033[31mkilled by CPU exception %d\033[0m (pid %d)\n", st - 128, pid);
    }
}
int main(int argc, char **argv) {
    if (argc > 2 && !strcmp(argv[1], "-c")) {
        strlcpy(buf, argv[2], 512);
        goto go;
    }
    printf("\033[33mStuntOS\033[0m. Everything here runs on a kernel written from scratch.\nTry: "
           "\033[34mhelp\033[0m, \033[34mps\033[0m, \033[34mcrash\033[0m, \033[34mcat /readme | grep fork | "
           "wc\033[0m\n\n");
    for (;;) {
        printf("\033[33m$\033[0m ");
        // One byte at a time: whatever follows this line belongs to the next command, or to its input.
        int r = 0, got;
        char ch;
        while ((got = read(0, &ch, 1)) == 1 && ch != '\n')
            if (r < 511) buf[r++] = ch;
        if (got != 1 && !r) exit(0);
        buf[r] = 0;
    go:
        if (split(buf) < 0) {
            printf("sh: cannot parse that\n");
            if (argc > 2) exit(2);
            continue;
        }
        int a = 0;
        for (int i = 0; i <= n; i++) {
            int sc = i == n || (isop[i] && av[i][0] == ';'), bg = i < n && isop[i] && av[i][0] == '&';
            if (sc || bg) {
                run(a, i, bg);
                a = i + 1;
            }
        }
        if (argc > 2) exit(0);
    }
}
