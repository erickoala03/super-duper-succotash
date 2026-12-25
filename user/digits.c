// Draw a digit; a small neural network trained on real handwriting reads it, in this very process.
#include "libc.h"
#include "nn.h"
#define G 32
#define Z 9
#define P (G * Z)
static struct win w;
static u8 ink[G][G];
static float out[10];
static int any;
static void
think(void) {  // same preprocessing as the training set: crop, scale to 32x32, count ink in 4x4 blocks
    int x0 = G, y0 = G, x1 = -1, y1 = -1;
    for (int y = 0; y < G; y++)
        for (int x = 0; x < G; x++)
            if (ink[y][x]) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    any = x1 >= 0;
    if (!any) {
        memset(out, 0, sizeof out);
        return;
    }
    int bw = x1 - x0 + 1, bh = y1 - y0 + 1, s = bh > bw ? bh : bw;
    if (s < 8) s = 8;
    float cx = x0 + bw / 2.f, cy = y0 + bh / 2.f, in[64] = {0};
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            int X = (int)(cx + (x - 15.5f) * s / 32 + 100) - 100,
                Y = (int)(cy + (y - 15.5f) * s / 32 + 100) - 100;
            if (X >= 0 && Y >= 0 && X < G && Y < G && ink[Y][X]) in[y / 4 * 8 + x / 4] += 1 / 16.f;
        }
    net(in, out);
}
static void draw(void) {
    rect(&w, 0, 0, w.w, w.h, 0xF7EBD3);
    for (int y = 0; y < G; y++)
        for (int x = 0; x < G; x++)
            rect(&w, 12 + x * Z, 12 + y * Z, Z, Z, ink[y][x] ? 0x2B2130 : (x ^ y) & 4 ? 0xFFFFFF : 0xFDF8EE);
    int b = 0;
    for (int i = 1; i < 10; i++)
        if (out[i] > out[b]) b = i;
    for (int i = 0; i < 10; i++) {
        int y = 14 + i * 25;
        char s[2] = {'0' + i, 0};
        text(&w, P + 30, y, s, 0x2B2130, 1);
        rrect(&w, P + 48, y + 2, 110, 12, 5, 0xE9D6B0);
        int l = (int)(out[i] * 110);
        if (l > 11) rrect(&w, P + 48, y + 2, l, 12, 5, any && i == b ? 0xD9541E : 0xB99B62);
        textf(&w, P + 166, y, 0x6B5A44, "%d%%", (int)(out[i] * 100 + .5f));
    }
    if (any)
        textf(&w, P + 30, P - 14, 0x2B2130, "I read this as a %d", b);
    else
        text(&w, P + 30, P - 14, "Draw a digit, 0 to 9", 0x2B2130, 1);
    rrect(&w, 12, P + 22, P, 30, 8, 0xD9541E);
    text(&w, 12 + P / 2 - 20, P + 29, "Clear", 0xFFFFFF, 1);
    win_show(&w);
}
static void dab(int x, int y) {
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++)
            if ((i * j == 0) && x + i >= 0 && y + j >= 0 && x + i < G && y + j < G) ink[y + j][x + i] = 1;
}
int main(int c, char **v) {
    (void)c;
    (void)v;
    win_open(&w, P + 214, P + 62, 330, 120, 0, "Digits");
    draw();
    int on = 0, lx = 0, ly = 0;
    for (;;) {
        win_wait(-1, 0);
        struct event e;
        while (win_event(&w, &e)) {
            int x = (e.x - 12 + Z * 8) / Z - 8, y = (e.y - 12 + Z * 8) / Z - 8;
            if ((e.type == EV_KEYDOWN) || (e.type == EV_DOWN && e.y > P + 20)) {
                memset(ink, 0, sizeof ink);
                on = 0;
                continue;
            }
            if (e.type == EV_DOWN) {
                on = 1;
                lx = x;
                ly = y;
                dab(x, y);
            }
            if (e.type == EV_UP) on = 0;
            if (e.type == EV_MOVE && on) {
                int dx = x - lx, dy = y - ly,
                    n = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
                for (int k = 1; k <= n; k++)
                    dab(lx + dx * k / n, ly + dy * k / n);
                lx = x;
                ly = y;
            }
        }
        think();
        draw();
    }
}
