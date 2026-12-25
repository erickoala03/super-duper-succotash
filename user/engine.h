// Chess rules and search. No OS dependencies, so tools/perft.c can test it on the host.
#pragma once
enum { PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING };
struct pos {
    signed char b[128];
    signed char side;
    unsigned char castle;
    short ep;
    short king[2];
    int half;
};  // 0x88 board: a1=0, h8=0x77; white > 0
struct move {
    unsigned char from, to, promo, flag;
};  // flag: 1 en passant, 2 castle, 4 double push
static const signed char ND[8] = {33, 31, 18, 14, -33, -31, -18, -14},
                         KD[8] = {1, -1, 16, -16, 17, 15, -17, -15};
static int attacked(const struct pos *p, int sq, int by) {  // is sq attacked by side `by` (+1/-1)?
    for (int i = 0; i < 2; i++) {
        int s = sq - by * (i ? 17 : 15);
        if (!(s & 0x88) && p->b[s] == by * PAWN) return 1;
    }
    for (int i = 0; i < 8; i++) {
        int s = sq + ND[i];
        if (!(s & 0x88) && p->b[s] == by * KNIGHT) return 1;
    }
    for (int i = 0; i < 8; i++) {
        int s = sq + KD[i], n = 1;
        for (; !(s & 0x88); s += KD[i], n++) {
            int q = p->b[s] * by;
            if (!p->b[s]) continue;
            if (q == QUEEN || (q == KING && n == 1) || q == (i < 4 ? ROOK : BISHOP)) return 1;
            break;
        }
    }
    return 0;
}
static int incheck(const struct pos *p, int side) {
    return attacked(p, p->king[side < 0], -side);
}
static int gen(const struct pos *p, struct move *m, int caps) {
    int n = 0, me = p->side;
#define ADD(f, t, pr, fl) (m[n++] = (struct move){(unsigned char)(f), (unsigned char)(t), pr, fl})
    for (int f = 0; f < 120; f++) {
        if (f & 0x88) {
            f += 7;
            continue;
        }
        int pc = p->b[f] * me;
        if (pc <= 0) continue;
        if (pc == PAWN) {
            int last = me > 0 ? 7 : 0, st = me > 0 ? 1 : 6, t = f + 16 * me;
            if (!(t & 0x88) && !p->b[t]) {
                if (t >> 4 == last) {
                    for (int q = QUEEN; q >= KNIGHT; q--)
                        ADD(f, t, q, 0);
                } else if (!caps) {
                    ADD(f, t, 0, 0);
                    if (f >> 4 == st && !p->b[t + 16 * me]) ADD(f, t + 16 * me, 0, 4);
                }
            }
            for (int d = -1; d < 2; d += 2) {
                t = f + 16 * me + d;
                if (t & 0x88) continue;
                if (p->b[t] * me < 0) {
                    if (t >> 4 == last) {
                        for (int q = QUEEN; q >= KNIGHT; q--)
                            ADD(f, t, q, 0);
                    } else
                        ADD(f, t, 0, 0);
                } else if (t == p->ep)
                    ADD(f, t, 0, 1);
            }
            continue;
        }
        int slide = pc >= BISHOP && pc <= QUEEN, a = pc == BISHOP ? 4 : 0, z = pc == ROOK ? 4 : 8;
        const signed char *D = pc == KNIGHT ? ND : KD;
        for (int i = a; i < z; i++)
            for (int t = f + D[i]; !(t & 0x88); t += D[i]) {
                if (p->b[t] * me > 0) break;
                if (p->b[t] || !caps) ADD(f, t, 0, 0);
                if (p->b[t] || !slide) break;
            }
        if (pc == KING && !caps) {
            int c = me > 0 ? p->castle : p->castle >> 2, h = me > 0 ? 0 : 0x70;
            if (f == h + 4 && c & 3 && !attacked(p, f, -me)) {
                if ((c & 1) && !p->b[h + 5] && !p->b[h + 6] && !attacked(p, h + 5, -me)) ADD(f, h + 6, 0, 2);
                if ((c & 2) && !p->b[h + 3] && !p->b[h + 2] && !p->b[h + 1] && !attacked(p, h + 3, -me))
                    ADD(f, h + 2, 0, 2);
            }
        }
    }
    return n;
}
static int play(struct pos *p, struct move m) {  // returns 0 if it leaves our own king in check
    int me = p->side, pc = p->b[m.from];
    p->half = (pc == me * PAWN || p->b[m.to]) ? 0 : p->half + 1;
    p->b[m.to] = m.promo ? m.promo * me : pc;
    p->b[m.from] = 0;
    p->ep = -1;
    if (m.flag == 1) p->b[m.to - 16 * me] = 0;
    if (m.flag == 4) p->ep = (m.from + m.to) / 2;
    if (m.flag == 2) {
        int h = m.from & 0x70;
        if ((m.to & 7) == 6)
            p->b[h + 5] = p->b[h + 7], p->b[h + 7] = 0;
        else
            p->b[h + 3] = p->b[h], p->b[h] = 0;
    }
    if (pc == me * KING) {
        p->king[me < 0] = m.to;
        p->castle &= me > 0 ? 12 : 3;
    }
    for (int i = 0; i < 2; i++) {
        int s = i ? m.to : m.from;
        if (s == 0x07) p->castle &= ~1;
        if (s == 0x00) p->castle &= ~2;
        if (s == 0x77) p->castle &= ~4;
        if (s == 0x70) p->castle &= ~8;
    }
    p->side = -me;
    return !incheck(p, me);
}
static int legal(const struct pos *p, struct move *o) {
    struct move m[256];
    int n = gen(p, m, 0), k = 0;
    for (int i = 0; i < n; i++) {
        struct pos q = *p;
        if (play(&q, m[i])) o[k++] = m[i];
    }
    return k;
}
static void fen(struct pos *p, const char *s) {
    static const char L[] = " pnbrqk";
    for (int i = 0; i < 128; i++)
        p->b[i] = 0;
    int r = 7, f = 0;
    for (; *s && *s != ' '; s++) {
        if (*s == '/') {
            r--;
            f = 0;
        } else if (*s <= '8')
            f += *s - '0';
        else {
            int up = *s < 'a', c = up ? *s + 32 : *s, k = 1;
            while (L[k] != c)
                k++;
            p->b[r * 16 + f] = up ? k : -k;
            if (k == KING) p->king[!up] = r * 16 + f;
            f++;
        }
    }
    p->side = s[1] == 'w' ? 1 : -1;
    p->castle = 0;
    p->ep = -1;
    p->half = 0;
    for (s += 3; *s && *s != ' '; s++)
        p->castle |= *s == 'K' ? 1 : *s == 'Q' ? 2 : *s == 'k' ? 4 : *s == 'q' ? 8 : 0;
    if (*s && s[1] != '-' && s[1]) p->ep = (s[2] - '1') * 16 + s[1] - 'a';
}

// ---- evaluation and search ----
static const short VAL[7] = {0, 100, 320, 330, 500, 900, 0};
static int eval(const struct pos *p) {
    int s = 0, mat = 0;
    for (int i = 0; i < 120; i++)
        if (!(i & 0x88)) {
            int q = p->b[i];
            if (q < 0) q = -q;
            if (q > PAWN && q < KING) mat += VAL[q];
        }
    for (int i = 0; i < 120; i++) {
        if (i & 0x88) {
            i += 7;
            continue;
        }
        int q = p->b[i];
        if (!q) continue;
        int c = q > 0 ? 1 : -1;
        q *= c;
        int f = i & 7, r = c > 0 ? i >> 4 : 7 - (i >> 4), cf = f < 4 ? f : 7 - f, cr = r < 4 ? r : 7 - r,
            v = VAL[q];
        switch (q) {
        case PAWN:
            v += r * r * 2 + (cf == 3 && r >= 2 && r <= 4 ? 18 : 0) - (cf == 3 && r == 1 ? 12 : 0);
            break;
        case KNIGHT: v += (cf + cr) * 9 - 30; break;
        case BISHOP: v += (cf + cr) * 5 - (r == 0 ? 14 : 0); break;
        case ROOK:
            v += r == 6 ? 22 : 0;
            v += cf * 2;
            break;
        case QUEEN: v += (cf + cr) * 2; break;
        case KING:
            v += mat > 2600 ? (r == 0 && (f == 6 || f == 2 || f == 1) ? 35 : 0) - r * 22 - (cf == 3 ? 15 : 0)
                            : (cf + cr) * 10;
        }
        s += c * v;
    }
    return s * p->side + 8;
}
static unsigned nodes;
static int (*timeup)(void);
static int stop;
static void order(const struct pos *p, struct move *m, int n, struct move first) {
    int k[256];
    for (int i = 0; i < n; i++) {
        int v = p->b[m[i].to], a = p->b[m[i].from];
        if (v < 0) v = -v;
        if (a < 0) a = -a;
        k[i] = v ? 1000 + VAL[v] * 8 - VAL[a] : 0;
        k[i] += m[i].promo == QUEEN ? 900 : 0;
        if (m[i].from == first.from && m[i].to == first.to && m[i].promo == first.promo &&
            first.from != first.to)
            k[i] = 1 << 20;
    }
    for (int i = 1; i < n; i++) {
        struct move t = m[i];
        int v = k[i], j = i;
        for (; j && k[j - 1] < v; j--)
            m[j] = m[j - 1], k[j] = k[j - 1];
        m[j] = t;
        k[j] = v;
    }
}
static struct move killer[32];
static int search(const struct pos *p, int d, int ply, int a, int b) {
    if (!(++nodes & 1023) && timeup && timeup()) stop = 1;
    if (stop) return 0;
    int chk = incheck(p, p->side);
    if (chk && ply < 20) d++;
    int q = d <= 0;
    if (q) {
        int e = eval(p);
        if (e >= b || ply > 24) return e;
        if (e > a) a = e;
    }
    if (!q && p->half >= 100) return 0;
    struct move m[256];
    int n = gen(p, m, q), any = 0;
    order(p, m, n, q || ply > 31 ? (struct move){0, 0, 0, 0} : killer[ply]);
    for (int i = 0; i < n; i++) {
        struct pos c = *p;
        if (!play(&c, m[i])) continue;
        any = 1;
        int v = -search(&c, d - 1, ply + 1, -b, -a);
        if (stop) return 0;
        if (v > a) {
            a = v;
            if (a >= b) {
                if (!q && ply < 32 && !p->b[m[i].to]) killer[ply] = m[i];
                return a;
            }
        }
    }
    if (!any && !q) return chk ? -30000 + ply : 0;
    return a;
}
static int think(const struct pos *p, struct move *best, int maxd,
                 int *score) {  // iterative deepening; returns depth reached
    struct move m[256];
    int n = legal(p, m), done = 0;
    if (!n) return 0;
    *best = m[0];
    stop = 0;
    nodes = 0;
    for (int d = 1; d <= maxd; d++) {
        int a = -32000;
        struct move top = *best;
        order(p, m, n, *best);
        for (int i = 0; i < n; i++) {
            struct pos c = *p;
            play(&c, m[i]);
            int v = -search(&c, d - 1, 1, -32000, -a);
            if (stop) break;
            if (v > a) a = v, top = m[i];
        }
        if (stop) break;
        *best = top;
        *score = a;
        done = d;
        if (a > 29000 || a < -29000) break;
    }
    return done;
}
