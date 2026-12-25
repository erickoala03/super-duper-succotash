// pid 1: opens the desktop, then adopts and reaps orphans for ever.
#include "libc.h"
static void run(const char *p) {
    char *av[] = {(char *)p, NULL};
    spawn(p, av);
}
int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    run("/bin/dock");
    run("/bin/ray");
    run("/bin/sysmon");
    sleep(60);
    run("/bin/term");
    for (;;) {
        int st;
        if (wait(&st) < 0) sleep(200);
    }
}
