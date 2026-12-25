// Chess against an alpha-beta search. You are white: click a piece, then a square.
#include "libc.h"
#include "engine.h"
#include "pieces.h"
#define Q 52
#define START "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -"
static struct win w;
static struct pos g, undo[200];
static int nu, sel = -1, depth_, score_;
static struct move lg[256], last;
static int nl;
static u32 deadline;
static const char *msg;
static int late(void) {
    struct event e;
    while (win_event(&w, &e))
        ;
    return (s32)(ticks() - deadline) >= 0;
}
static void piece(int x, int y, int p) {
    const u8 *a = pieces[(p < 0 ? -p : p) - 1];
    u32 in = p > 0 ? 0xFFFDF6 : 0x2B2130, edge = p > 0 ? 0x3A3040 : 0xE8DCC8;
    for (int j = -1; j < 49; j++)
        for (int i = -1; i < 49; i++) {
            int o = 0;
            for (int k = 0; k < 9; k++) {
                int X = i + k % 3 - 1, Y = j + k / 3 - 1;
                if (X >= 0 && Y >= 0 && X < 48 && Y < 48 && a[Y * 48 + X] > o) o = a[Y * 48 + X];
            }
            if (!o) continue;
            u32 *d = &w.px[(y + j) * w.w + x + i];
            int c = i >= 0 && j >= 0 && i < 48 && j < 48 ? a[j * 48 + i] : 0;
            *d = mix(*d, edge, (p > 0 ? o : o / 3) + 1);
            *d = mix(*d, in, c + 1);
        }
}
static void draw(void) {
    rect(&w, 0, 0, w.w, w.h, 0x2B3A2A);
    for (int r = 0; r < 8; r++)
        for (int f = 0; f < 8; f++) {
            int s = (7 - r) * 16 + f, x = f * Q, y = r * Q;
            u32 c = (r + f) & 1 ? 0x5B8C5A : 0xEDE6C8;
            if (last.from != last.to && (s == last.from || s == last.to)) c = mix(c, 0xFFC36B, 130);
            if (s == sel) c = 0xE8A04A;
            rect(&w, x, y, Q, Q, c);
            if (g.b[s]) piece(x + 2, y + 2, g.b[s]);
            for (int i = 0; i < nl; i++)
                if (sel >= 0 && lg[i].from == sel && lg[i].to == s)
                    disc(&w, x + Q / 2, y + Q / 2, 6, 0xD9541E);
        }
    text(&w, 10, 8 * Q + 8, msg, 0xF6F1DC, 1);
    if (depth_)
        textf(&w, 10, 8 * Q + 26, 0xA9BFA2, "depth %d, %u positions, eval %s%d.%02d", depth_, nodes,
              score_ > 0 ? "-" : "+", (score_ < 0 ? -score_ : score_) / 100,
              (score_ < 0 ? -score_ : score_) % 100);
    rrect(&w, 8 * Q - 70, 8 * Q + 9, 60, 28, 7, 0x5B8C5A);
    text(&w, 8 * Q - 56, 8 * Q + 15, "Undo", 0xF6F1DC, 1);
    win_show(&w);
}
static int turn(void) {
    nl = legal(&g, lg);
    if (nl && g.half < 100) {
        msg = "Your move";
        return 1;
    }
    msg = nl                     ? "Draw by the fifty-move rule. Undo or press N."
          : !incheck(&g, g.side) ? "Stalemate. Undo, or press N for a new game."
          : g.side > 0           ? "Checkmate, black wins. Undo or press N."
                                 : "Checkmate, you win! Press N to play again.";
    return 0;
}
static void reset(void) {
    fen(&g, START);
    nu = 0;
    sel = -1;
    depth_ = 0;
    last = (struct move){0, 0, 0, 0};
    turn();
    draw();
}
int main(int c, char **v) {
    (void)c;
    (void)v;
    win_open(&w, 8 * Q, 8 * Q + 48, 300, 70, 0, "Chess");
    timeup = late;
    reset();
    for (;;) {
        win_wait(-1, 0);
        struct event e;
        while (win_event(&w, &e)) {
            if (e.type == EV_KEYDOWN && e.key == 'n') {
                reset();
                continue;
            }
            if (e.type != EV_DOWN) continue;
            if (e.y >= 8 * Q) {
                if (e.x > 8 * Q - 74 && nu) {
                    g = undo[--nu];
                    sel = -1;
                    last = (struct move){0, 0, 0, 0};
                    depth_ = 0;
                    turn();
                    draw();
                }
                continue;
            }
            int s = (7 - e.y / Q) * 16 + e.x / Q, hit = -1;
            for (int i = 0; i < nl; i++)
                if (sel >= 0 && lg[i].from == sel && lg[i].to == s) {
                    hit = i;
                    break;
                }  // queen promotion comes first
            if (hit < 0) {
                sel = g.b[s] > 0 && s != sel ? s : -1;
                draw();
                continue;
            }
            if (nu == 200) {
                memmove(undo, undo + 1, sizeof undo - sizeof *undo);
                nu--;
            }
            undo[nu++] = g;
            last = lg[hit];
            play(&g, last);
            sel = -1;
            if (!turn()) {
                draw();
                continue;
            }
            msg = "Thinking...";
            nl = 0;
            draw();
            deadline = ticks() + 150;
            struct move b;
            depth_ = think(&g, &b, 12, &score_);
            play(&g, b);
            last = b;
            turn();
            draw();
        }
    }
}
