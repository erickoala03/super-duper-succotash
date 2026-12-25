// Host-side check of the chess move generator against published node counts.
#include <stdio.h>
#include "../user/engine.h"
static long perft(struct pos *p, int d) {
    if (!d) return 1;
    struct move m[256];
    int n = gen(p, m, 0);
    long t = 0;
    for (int i = 0; i < n; i++) {
        struct pos q = *p;
        if (play(&q, m[i])) t += perft(&q, d - 1);
    }
    return t;
}
int main(void) {
    struct {
        const char *f;
        int d;
        long n;
    } T[] = {{"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -", 5, 4865609},
             {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -", 4, 4085603},
             {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -", 5, 674624},
             {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq -", 4, 422333},
             {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -", 4, 2103487}};
    int bad = 0;
    for (int i = 0; i < 5; i++) {
        struct pos p;
        fen(&p, T[i].f);
        long n = perft(&p, T[i].d);
        printf("%s perft(%d)=%ld\n", n == T[i].n ? "ok  " : "FAIL", T[i].d, n);
        bad |= n != T[i].n;
    }
    struct pos p;
    struct move b;
    int s;
    fen(&p, "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - -");
    think(&p, &b, 3, &s);
    int m = b.from == 0 && b.to == 0x70;
    printf("%s finds mate in one\n", m ? "ok  " : "FAIL");
    return bad || !m;
}
