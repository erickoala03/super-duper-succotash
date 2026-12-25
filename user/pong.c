// Pong. Mouse or arrow keys. First to 7.
#include "libc.h"
#define W 480
#define H 320
static struct win w;
static float bx, by, vx, vy, py = H / 2, ay = H / 2;
static int ps_, as_, up, dn, over;
static void serve(int dir) {
    bx = W / 2;
    by = H / 2;
    vx = dir * 4.0f;
    vy = ((int)(rnd() % 200) - 100) / 50.f;
}
int main(int c, char **v) {
    (void)c;
    (void)v;
    win_open(&w, W, H, 430, 60, 0, "Pong");
    srnd(ticks() + 5);
    serve(1);
    u32 next = ticks();
    for (;;) {
        struct event e;
        while (win_event(&w, &e)) {
            if (e.type == EV_MOVE) py = e.y;
            if (e.type == EV_KEYDOWN || e.type == EV_KEYUP) {
                int d = e.type == EV_KEYDOWN;
                if (e.key == KEY_UP || e.key == 'w') up = d;
                if (e.key == KEY_DOWN || e.key == 's') dn = d;
            }
            if (over && (e.type == EV_DOWN || (e.type == EV_KEYDOWN && e.key == ' ')))
                over = ps_ = as_ = 0, serve(1);
        }
        if (up) py -= 6;
        if (dn) py += 6;
        if (py < 32) py = 32;
        if (py > H - 32) py = H - 32;
        if (!over) {
            float d = by - ay;
            if (vx > 0) {
                if (d > 3.4f) d = 3.4f;
                if (d < -3.4f) d = -3.4f;
                ay += d;
            }
            if (ay < 32) ay = 32;
            if (ay > H - 32) ay = H - 32;
            bx += vx;
            by += vy;
            if (by < 6 && vy < 0) vy = -vy;
            if (by > H - 6 && vy > 0) vy = -vy;
            if (vx < 0 && bx < 26 && bx > 12 && fabsf(by - py) < 38) {
                vx = -vx * 1.05f;
                vy += (by - py) * .09f;
            }
            if (vx > 0 && bx > W - 26 && bx < W - 12 && fabsf(by - ay) < 38) {
                vx = -vx * 1.05f;
                vy += (by - ay) * .09f;
            }
            if (vx > 11) vx = 11;
            if (vx < -11) vx = -11;
            if (vy > 7) vy = 7;
            if (vy < -7) vy = -7;
            if (bx < -10) {
                as_++;
                serve(1);
            }
            if (bx > W + 10) {
                ps_++;
                serve(-1);
            }
            if (ps_ == 7 || as_ == 7) over = 1;
        }
        rect(&w, 0, 0, W, H, 0x22384A);
        for (int y = 8; y < H; y += 24)
            rect(&w, W / 2 - 2, y, 4, 12, 0x3F5C72);
        char b[4];
        snprintf(b, 4, "%d", ps_);
        text(&w, W / 2 - 70, 16, b, 0x86A5BB, 3);
        snprintf(b, 4, "%d", as_);
        text(&w, W / 2 + 46, 16, b, 0x86A5BB, 3);
        rect(&w, 14, (int)py - 32, 8, 64, 0xFFC36B);
        rect(&w, W - 22, (int)ay - 32, 8, 64, 0xE8553A);
        if (!over) disc(&w, (int)bx, (int)by, 6, 0xFFF8EE);
        if (over) {
            const char *s = ps_ == 7 ? "You win" : "The kernel wins";
            text(&w, (W - (int)strlen(s) * 16) / 2, H / 2 - 30, s, 0xFFF8EE, 2);
            text(&w, (W - 23 * 8) / 2, H / 2 + 12, "Click or space: rematch", 0xBFD3E0, 1);
        }
        win_show(&w);
        next += 2;
        int d = next - ticks();
        if (d > 0)
            sleep(d * 10 - 9);
        else
            next = ticks();
    }
}
