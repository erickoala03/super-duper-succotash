// The launcher along the bottom of the screen.
#include "libc.h"
static const struct {
    const char *path, *name;
    u32 col;
} app[] = {{"/bin/term", "Terminal", 0x2B2130}, {"/bin/ray", "Path tracer", 0x3E7CB1},
           {"/bin/chess", "Chess", 0x5B8C5A},   {"/bin/digits", "Digits", 0xE0A030},
           {"/bin/chip8", "CHIP-8", 0x8F4560},  {"/bin/pong", "Pong", 0xE8553A},
           {"/bin/sysmon", "Monitor", 0x2F6F73}};
#define N 7
#define CW 92
static struct win w;
static void icon(int i, int x, int y) {  // each drawn inside a 40x40 tile
    rrect(&w, x, y, 40, 40, 9, app[i].col);
    u32 W = 0xFFF8EE;
    switch (i) {
    case 0:
        text(&w, x + 7, y + 12, ">_", W, 1);
        rect(&w, x + 7, y + 30, 26, 2, 0x8F7E94);
        break;
    case 1:
        disc(&w, x + 16, y + 22, 9, W);
        disc(&w, x + 13, y + 19, 3, 0xFFFFFF);
        disc(&w, x + 28, y + 25, 6, 0xFFC36B);
        break;
    case 2:
        for (int k = 0; k < 16; k++)
            if ((k + k / 4) & 1) rect(&w, x + 8 + k % 4 * 6, y + 8 + k / 4 * 6, 6, 6, W);
        break;
    case 3: text(&w, x + 12, y + 4, "7", W, 2); break;
    case 4:
        rect(&w, x + 8, y + 10, 24, 16, W);
        rect(&w, x + 12, y + 14, 4, 4, 0x8F4560);
        rect(&w, x + 22, y + 18, 6, 4, 0x8F4560);
        disc(&w, x + 12, y + 32, 2, W);
        disc(&w, x + 20, y + 32, 2, W);
        disc(&w, x + 28, y + 32, 2, W);
        break;
    case 5:
        rect(&w, x + 7, y + 9, 3, 14, W);
        rect(&w, x + 30, y + 18, 3, 14, W);
        disc(&w, x + 20, y + 20, 3, W);
        break;
    case 6:
        for (int k = 0; k < 6; k++) {
            static const int h[] = {8, 14, 10, 20, 16, 24};
            rect(&w, x + 7 + k * 5, y + 32 - h[k], 3, h[k], W);
        }
        break;
    }
}
static void draw(int hot) {
    rect(&w, 0, 0, w.w, w.h, 0x241A2E);
    for (int i = 0; i < N; i++) {
        int x = i * CW;
        if (i == hot) rect(&w, x, 0, CW, w.h, 0x3D2C4A);
        icon(i, x + (CW - 40) / 2, 6);
        text(&w, x + (CW - 8 * (int)strlen(app[i].name)) / 2, 48, app[i].name, 0xF4EDE4, 1);
    }
    struct rtc t;
    gettime(&t);
    char b[8];
    snprintf(b, 8, "%02d:%02d", t.hour, t.min);
    text(&w, N * CW + 22, 16, b, 0xFFC36B, 2);
    win_show(&w);
}
int main(int c, char **v) {
    (void)c;
    (void)v;
    win_open(&w, N * CW + 124, 68, (SCREEN_W - N * CW - 124) / 2, SCREEN_H - 76, WIN_DOCK, "dock");
    int hot = -1;
    draw(hot);
    for (;;) {
        win_wait(-1, 5000);
        struct event e;
        int h = hot;
        while (win_event(&w, &e)) {
            int i = e.x / CW;
            if (e.y < 0 || e.y >= w.h || e.x < 0 || i >= N) i = -1;
            if (e.type == EV_MOVE) h = i;
            if (e.type == EV_DOWN && i >= 0) {
                h = i;
                if (!fork()) {
                    detach();
                    char *av[] = {(char *)app[i].path, NULL};
                    exec(app[i].path, av);
                    exit(127);
                }
            }
        }
        hot = h;
        draw(hot);
    }
}
