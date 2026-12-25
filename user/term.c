// Terminal emulator: a window on one side, a shell on the other, two pipes in between.
#include "libc.h"
#define C 84
#define R 20
#define PAD 8
static struct win w;
static struct cell {
    char c;
    u8 f;
} s[R][C];
static int cx, cy, fg, esc, arg;
static char line[256], hist[16][256];
static int len, pos, nh, hi, startx, starty;
static const u32 pal[] = {0xEDE3EC, 0xF07A6A, 0x9BC57B, 0xFFC36B, 0x7FB4E0, 0xD88BC0, 0x7CC7C0, 0x9A8AA0};
static void cell(int y, int x, int cur) {
    int X = PAD + x * 8, Y = PAD + y * 16;
    rect(&w, X, Y, 8, 16, cur ? 0xFFC36B : 0x1E1626);
    char b[2] = {s[y][x].c, 0};
    if (b[0]) text(&w, X, Y, b, cur ? 0x1E1626 : pal[s[y][x].f], 1);
}
static void nl(void) {
    cx = 0;
    if (++cy < R) return;
    cy = R - 1;
    starty--;
    memmove(s, s[1], sizeof s - sizeof s[0]);
    memset(s[R - 1], 0, sizeof s[0]);
}
static void put(char c) {
    if (esc == 1) {
        esc = c == '[' ? 2 : 0;
        arg = 0;
        return;
    }
    if (esc == 2) {
        if (c >= '0' && c <= '9') {
            arg = arg * 10 + c - '0';
            return;
        }
        if (c == 'm') fg = arg >= 31 && arg <= 37 ? arg - 30 : 0;
        if (c == 'J') {
            memset(s, 0, sizeof s);
            cx = cy = 0;
        }
        esc = 0;
        return;
    }
    if (c == 27) {
        esc = 1;
        return;
    }
    if (c == '\n') {
        nl();
        return;
    }
    if (c == '\r') {
        cx = 0;
        return;
    }
    if (c == '\t') {
        do
            put(' ');
        while (cx & 7);
        return;
    }
    if (cx >= C) nl();
    s[cy][cx].c = c;
    s[cy][cx++].f = fg;
}
static void redraw(void) {
    for (int y = 0; y < R; y++)
        for (int x = 0; x < C; x++)
            cell(y, x, y == cy && x == cx);
    win_show(&w);
}
static void edit(void) {  // repaint the line being typed, then park the cursor inside it
    cx = startx;
    cy = starty;
    for (int i = 0; i < len; i++)
        put(line[i]);
    int ex = cx, ey = cy;
    for (int k = 0; k < 2 && ex + k < C; k++)
        s[ey][ex + k].c = 0;
    int p = startx + pos;
    cy = starty + p / C;
    cx = p % C;
    if (cy >= R) {  // the line ends exactly at the bottom right corner: make room for the cursor
        cy = R - 1;
        nl();
    }
}
static int gone(int pid) {
    static struct pinfo p[64];
    for (int i = ps(p, 64); i--;)
        if (p[i].pid == pid) return p[i].state == P_ZOMBIE;
    return 1;
}
int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    win_open(&w, C * 8 + 2 * PAD, R * 16 + 2 * PAD, 28, 352, 0, "Terminal");
    rect(&w, 0, 0, w.w, w.h, 0x1E1626);
    int in[2], out[2];
    pipe(in);
    pipe(out);
    int sh = fork();
    if (!sh) {
        dup2(in[0], 0);
        dup2(out[1], 1);
        dup2(out[1], 2);
        for (int i = 3; i < 16; i++)
            close(i);
        char *av[] = {"/bin/sh", NULL};
        exec("/bin/sh", av);
        exit(127);
    }
    close(in[0]);
    close(out[1]);
    redraw();
    for (;;) {
        win_wait(out[0], 1000);
        struct event e;
        int dirty = 0;
        static char b[2048];
        while (win_event(&w, &e)) {
            if (e.type != EV_KEYDOWN) continue;
            int k = e.key;
            dirty = 1;
            if (!len && !pos) startx = cx, starty = cy;
            if (k == '\n') {
                pos = len;
                edit();
                put('\n');
                line[len] = 0;
                if (len) {
                    strlcpy(hist[nh++ % 16], line, 256);
                }
                hi = nh;
                line[len++] = '\n';
                write(in[1], line, len);
                len = pos = 0;
                continue;
            }
            if (k == 3) {
                int killed = killtree(sh);
                put('^');
                put('C');
                put('\n');
                len = pos = 0;
                if (killed <= 0) write(in[1], "\n", 1);  // nothing was running: just ask for a new prompt
                continue;
            }
            if (k == 4 && !len) {
                write(in[1], "", 0);  // end of file, for whoever is reading
                continue;
            }
            if (k == 12) {
                memset(s, 0, sizeof s);
                cx = cy = 0;
                len = pos = 0;
                write(in[1], "\n", 1);
                continue;
            }
            if (k == '\b') {
                if (pos) {
                    memmove(line + pos - 1, line + pos, len - pos);
                    pos--;
                    len--;
                    edit();
                }
                continue;
            }
            if (k == KEY_DEL) {
                if (pos < len) {
                    memmove(line + pos, line + pos + 1, len - pos - 1);
                    len--;
                    edit();
                }
                continue;
            }
            if (k == KEY_LEFT && pos) pos--;
            if (k == KEY_RIGHT && pos < len) pos++;
            if (k == KEY_HOME) pos = 0;
            if (k == KEY_END) pos = len;
            if ((k == KEY_UP && hi > 0 && hi > nh - 16) || (k == KEY_DOWN && hi < nh)) {
                int ol = len;
                hi += k == KEY_UP ? -1 : 1;
                if (hi == nh)
                    line[0] = 0;
                else
                    strlcpy(line, hist[hi % 16], 256);
                len = pos = strlen(line);
                int nlw = len;
                while (len < ol)
                    line[len++] = ' ';
                edit();
                len = nlw;
            }
            if (k >= 32 && k < 127 && len < 240) {
                memmove(line + pos + 1, line + pos, len - pos);
                line[pos++] = k;
                len++;
            }
            edit();
        }
        while (ready(out[0]) == 1) {
            int n = read(out[0], b, sizeof b);
            if (n <= 0) exit(0);
            if (len) {  // lift the half-typed line out of the way, print, then put it back
                cx = startx;
                cy = starty;
                for (int i = 0; i < len; i++)
                    put(' ');
                cx = startx;
                cy = starty;
            }
            for (int i = 0; i < n; i++)
                put(b[i]);
            dirty = 1;
            if (len) startx = cx, starty = cy, edit();
        }
        if (dirty) redraw();
        if (gone(sh)) exit(0);  // background jobs may still hold the pipe open, so ask
    }
}
