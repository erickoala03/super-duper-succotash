// The window system. Programs draw into shared memory; a kernel thread composites the screen.
#include "kernel.h"
#include "font.h"
#define NWIN 32
#define TITLE 28
#define SH 10  // shadow width
struct win {
    struct proc *owner;
    int x, y, w, h, flags, closing;
    char title[32];
    u32 pa, *px;
    struct event q[64];
    u32 qr, qw;
};
struct rect {
    int x0, y0, x1, y1;
};
static struct win wins[NWIN], *z[NWIN];
static int nz;  // z[] is back-to-front
static struct rect dmg[24];
static int nd;
static u32 *back, *wall;
static int mx = SCREEN_W / 2, my = SCREEN_H / 2, mb;
static struct win *drag, *grab;
static int dx, dy;
static char wmchan;

static inline u32 mix(u32 a, u32 b, u32 t) {
    u32 rb = ((a & 0xFF00FF) * (256 - t) + (b & 0xFF00FF) * t) >> 8,
        g = ((a & 0xFF00) * (256 - t) + (b & 0xFF00) * t) >> 8;
    return (rb & 0xFF00FF) | (g & 0xFF00);
}
static void glyph(u32 *d, int st, int x, int y, int c, u32 col, struct rect r) {
    if (c < 32 || c > 126) return;
    const u8 *g = font[c - 32];
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 8; i++) {
            u8 a = g[j * 8 + i];
            int X = x + i, Y = y + j;
            if (a && X >= r.x0 && X < r.x1 && Y >= r.y0 && Y < r.y1)
                d[Y * st + X] = mix(d[Y * st + X], col, a + 1);
        }
}
void draw_text(u32 *d, int st, int x, int y, const char *s, u32 col) {
    struct rect r = {0, 0, st, SCREEN_H};
    for (; *s; s++, x += 8)
        glyph(d, st, x, y, *s, col, r);
}

static void damage(int x0, int y0, int x1, int y1) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x0 >= x1 || y0 >= y1) return;
    for (int i = 0; i < nd; i++) {
        struct rect *r = &dmg[i];
        if ((x0 <= r->x1 && x1 >= r->x0 && y0 <= r->y1 && y1 >= r->y0) ||
            nd == 24) {  // merge with a rect it touches
            if (x0 < r->x0) r->x0 = x0;
            if (y0 < r->y0) r->y0 = y0;
            if (x1 > r->x1) r->x1 = x1;
            if (y1 > r->y1) r->y1 = y1;
            return;
        }
    }
    dmg[nd++] = (struct rect){x0, y0, x1, y1};
    wakeup(&wmchan);
}
static void damage_win(struct win *w) {
    if (w->flags & WIN_DOCK)
        damage(w->x, w->y, w->x + w->w, w->y + w->h);
    else
        damage(w->x - SH, w->y - TITLE - SH, w->x + w->w + SH, w->y + w->h + SH + 4);
}

// ---- compositor ----
static const u8 inset[8] = {6, 4, 3, 2, 1, 1, 0, 0};
static const char *const arrow[] = {"X",           "XX",           "X.X",        "X..X",      "X...X",
                                    "X....X",      "X.....X",      "X......X",   "X.......X", "X........X",
                                    "X.........X", "X......XXXXX", "X...X..X",   "X..XX..X",  "X.X  X..X",
                                    "XX   X..X",   "X     X..X",   "      X..X", "       XX"};
#define CLIP(a, b, lo, hi) int a##0 = (a)<(lo) ? (lo) : (a), a##1 = (b)>(hi) ? (hi) : (b)
static void draw_win(struct win *w, struct rect r, int focus) {
    int x = w->x, y = w->y;
    if (!(w->flags & WIN_DOCK)) {
        int ty = y - TITLE;
        for (int k = SH; k > 0; k--) {
            int X0 = x - k, X1 = x + w->w + k, Y0 = ty - k + 4, Y1 = y + w->h + k + 3;
            u32 t = (focus ? 90 : 50) * (SH - k + 1) * (SH - k + 1) / (SH * SH);  // shadow rings
            for (int i = X0 < r.x0 ? r.x0 : X0; i < X1 && i < r.x1; i++) {
                if (Y0 >= r.y0 && Y0 < r.y1) back[Y0 * SCREEN_W + i] = mix(back[Y0 * SCREEN_W + i], 0, t);
                if (Y1 >= r.y0 && Y1 < r.y1) back[Y1 * SCREEN_W + i] = mix(back[Y1 * SCREEN_W + i], 0, t);
            }
            for (int j = Y0 + 1 < r.y0 ? r.y0 : Y0 + 1; j < Y1 && j < r.y1; j++) {
                if (X0 >= r.x0 && X0 < r.x1) back[j * SCREEN_W + X0] = mix(back[j * SCREEN_W + X0], 0, t);
                if (X1 - 1 >= r.x0 && X1 - 1 < r.x1)
                    back[j * SCREEN_W + X1 - 1] = mix(back[j * SCREEN_W + X1 - 1], 0, t);
            }
        }
        u32 bar = focus ? 0xF4EDE4 : 0xCFC6C4, ink = focus ? 0x2B2130 : 0x7A6E78;
        for (int j = 0; j < TITLE; j++) {
            int Y = ty + j;
            if (Y < r.y0 || Y >= r.y1) continue;
            int in = j < 8 ? inset[j] : 0;
            for (int i = x + in < r.x0 ? r.x0 : x + in; i < x + w->w - in && i < r.x1; i++)
                back[Y * SCREEN_W + i] = bar;
        }
        int len = strlen(w->title), tx = x + 12;
        for (int i = 0; i < len && tx + i * 8 < x + w->w - 36; i++)
            glyph(back, SCREEN_W, tx + i * 8, ty + 6, w->title[i], ink, r);
        int cx = x + w->w - 18, cy = ty + 14;
        for (int j = -6; j <= 6; j++)
            for (int i = -6; i <= 6; i++) {
                int X = cx + i, Y = cy + j;
                if (i * i + j * j <= 38 && X >= r.x0 && X < r.x1 && Y >= r.y0 && Y < r.y1)
                    back[Y * SCREEN_W + X] = focus ? 0xE8553A : 0xA99DA2;
            }
    }
    int x1 = x + w->w, y1 = y + w->h, cx0 = x < r.x0 ? r.x0 : x, cx1 = x1 > r.x1 ? r.x1 : x1;
    if (cx0 < cx1)
        for (int j = y < r.y0 ? r.y0 : y; j < y1 && j < r.y1; j++)
            memcpy(back + j * SCREEN_W + cx0, w->px + (j - y) * w->w + (cx0 - x), (cx1 - cx0) * 4);
}
static void compose(struct rect r) {
    for (int j = r.y0; j < r.y1; j++)
        memcpy(back + j * SCREEN_W + r.x0, wall + j * SCREEN_W + r.x0, (r.x1 - r.x0) * 4);
    struct win *top = NULL;
    for (int i = 0; i < nz; i++)
        if (!(z[i]->flags & WIN_DOCK)) top = z[i];
    for (int i = 0; i < nz; i++) {
        struct win *w = z[i];
        if (w->x - SH < r.x1 && w->x + w->w + SH > r.x0 && w->y - TITLE - SH < r.y1 &&
            w->y + w->h + SH + 4 > r.y0)
            draw_win(w, r, w == top);
    }
    for (int j = 0; j < 19; j++)
        for (int i = 0; arrow[j][i]; i++) {
            int X = mx + i, Y = my + j;
            char c = arrow[j][i];
            if (c != ' ' && X >= r.x0 && X < r.x1 && Y >= r.y0 && Y < r.y1)
                back[Y * SCREEN_W + X] = c == 'X' ? 0x1A1420 : 0xFFFFFF;
        }
    for (int j = r.y0; j < r.y1; j++)
        memcpy(fb + j * SCREEN_W + r.x0, back + j * SCREEN_W + r.x0, (r.x1 - r.x0) * 4);
}
static void wm(void) {
    for (;;) {
        while (nd) {
            struct rect r = dmg[--nd];
            compose(r);
        }
        sleep_on(&wmchan, 0);
        sleep_on(NULL, 1);
    }  // batch everything that arrives within a tick
}
// Dusk over mountains, drawn with integer maths.
static int isin(int a) {
    a &= 8191;
    int s = a < 4096 ? 1 : -1;
    a &= 4095;
    return s * (a * (4096 - a) >> 14);
}  // parabola "sine", period 8192, +-256
static void paint_wall(void) {
    static const u32 sky[] = {0x1B1B3A, 0x3B2352, 0x7A2E5D, 0xC94C4C, 0xF08A4B, 0xFFC36B};
    u32 seed = 7;
    for (int y = 0; y < SCREEN_H; y++) {
        int t = y * 5 * 256 / 520;
        if (t > 5 * 256 - 1) t = 5 * 256 - 1;
        u32 c = mix(sky[t >> 8], sky[(t >> 8) + 1], t & 255);
        for (int x = 0; x < SCREEN_W; x++)
            wall[y * SCREEN_W + x] = c;
    }
    for (int i = 0; i < 260; i++) {
        seed = seed * 1103515245 + 12345;
        int x = (seed >> 16) % SCREEN_W;
        seed = seed * 1103515245 + 12345;
        int y = (seed >> 16) % 230;
        u32 *p = &wall[y * SCREEN_W + x];
        *p = mix(*p, 0xFFFFFF, (230 - y) * 200 / 230 + 20);
    }
    for (int j = -170; j <= 170; j++)
        for (int i = -170; i <= 170; i++) {
            int d = i * i + j * j, x = 690 + i, y = 400 + j;
            u32 *p = &wall[y * SCREEN_W + x];
            if (d <= 72 * 72)
                *p = mix(0xFFE9B0, 0xFFB35C, (j + 72) * 256 / 145);
            else if (d < 170 * 170)
                *p = mix(*p, 0xFFD79A, (170 * 170 - d) * 90 / (170 * 170));
        }
    static const struct {
        int base, amp, f;
        u32 top, bot;
    } R[] = {{470, 60, 2, 0xB5525E, 0xD87A5E},
             {540, 75, 3, 0x6E3358, 0x8F4560},
             {620, 70, 2, 0x3A2148, 0x4B2A54},
             {700, 50, 4, 0x1D1530, 0x150F24}};
    for (int k = 0; k < 4; k++)
        for (int x = 0; x < SCREEN_W; x++) {
            int f = R[k].f * 8, A = R[k].amp;  // ridge height in 1/256 pixel, so the edge can be blended
            int h = R[k].base * 256 - isin(x * f / 3 + k * 2400) * A - isin(x * f + k * 1360) * A / 3 -
                    isin(x * 5 * f / 2 + k * 720) * A / 8 - isin(x * 88 + k * 3200) * 3,
                y0 = h >> 8;
            for (int y = y0 < 0 ? 0 : y0; y < SCREEN_H; y++) {
                int t = (y - y0) * 256 / 160;
                u32 c = mix(R[k].top, R[k].bot, t > 256 ? 256 : t), *p = &wall[y * SCREEN_W + x];
                *p = y == y0 ? mix(*p, c, 256 - (h & 255)) : c;
            }
        }
}
void win_init(void) {
    back = kmalloc(SCREEN_W * SCREEN_H * 4);
    wall = kmalloc(SCREEN_W * SCREEN_H * 4);
    if (!back || !wall) panic("not enough memory for the screen");
    paint_wall();
    damage(0, 0, SCREEN_W, SCREEN_H);
    kthread("compositor", wm);
}

// ---- window management ----
static void raise(struct win *w) {
    int i = 0;
    while (z[i] != w)
        i++;
    for (; i < nz - 1; i++)
        z[i] = z[i + 1];
    nz--;
    int at = nz;
    if (!(w->flags & WIN_DOCK))
        while (at && (z[at - 1]->flags & WIN_DOCK))
            at--;
    for (i = nz; i > at; i--)
        z[i] = z[i - 1];
    z[at] = w;
    nz++;
}
static struct win *focused(void) {
    for (int i = nz - 1; i >= 0; i--)
        if (!(z[i]->flags & WIN_DOCK)) return z[i];
    return NULL;
}
static void refocus(void) {
    struct win *f = focused();
    if (f) damage_win(f);
}
static void post(struct win *w, struct event e) {
    if (e.type == EV_MOVE && (!e.btn || w->qw - w->qr > 48) && w->qr != w->qw &&
        w->q[(w->qw - 1) % 64].type == EV_MOVE) {
        w->q[(w->qw - 1) % 64] = e;
        return;
    }  // merge moves, but keep strokes drawn with a button held
    if (w->qw - w->qr < 64) w->q[w->qw++ % 64] = e;
    wakeup(w->owner);
}
int win_create(int w, int h, int x, int y, int fl, const char *t, u32 *ua) {
    if (w < 1 || h < 1 || w > SCREEN_W || h > SCREEN_H || w * h * 4 > 0x400000) return -1;
    int id = 0;
    while (id < NWIN && wins[id].owner)
        id++;
    if (id == NWIN) return -1;
    struct win *n = &wins[id];
    u32 pages = PGUP(w * h * 4) / PGSIZE, pa = palloc_n(pages);
    if (!pa) return -1;
    *ua = UWIN + id * 0x400000;
    for (u32 i = 0; i < pages; i++) {
        if (vm_map(cur->pgdir, *ua + i * PGSIZE, pa + i * PGSIZE, PTE_W | PTE_U | PTE_SHARED) < 0) {
            for (i = 0; i < pages; i++)  // our reference; pages already mapped go when the process does
                pfree(pa + i * PGSIZE);
            return -1;
        }
        pref(pa + i * PGSIZE);
    }
    static int casc;
    if (x < 0) {
        x = 60 + casc * 37 % 260;
        y = 60 + casc * 29 % 150;
        casc++;
    }
    for (int i = 0; i < nz && !(fl & WIN_DOCK); i++)
        if (z[i]->x == x && z[i]->y == y && y > TITLE + 24) x += 24, y -= 24, i = -1;  // never hide a twin
    refocus();
    memset(n, 0, sizeof *n);
    n->owner = cur;
    n->w = w;
    n->h = h;
    n->x = x;
    n->y = y;
    n->flags = fl;
    n->pa = pa;
    n->px = P2V(pa);
    strlcpy(n->title, t, 32);
    z[nz++] = n;
    raise(n);
    damage_win(n);
    return id;
}
void win_exit(struct proc *p) {
    for (int k = 0; k < NWIN; k++) {
        struct win *w = &wins[k];
        if (w->owner != p) continue;
        damage_win(w);
        int i = 0;
        while (z[i] != w)
            i++;
        for (; i < nz - 1; i++)
            z[i] = z[i + 1];
        nz--;
        for (u32 q = 0; q < PGUP(w->w * w->h * 4); q += PGSIZE)
            pfree(w->pa + q);
        if (drag == w) drag = NULL;
        if (grab == w) grab = NULL;
        w->owner = NULL;
        refocus();
    }
}
static struct win *own(int id) {
    return id >= 0 && id < NWIN && wins[id].owner == cur ? &wins[id] : NULL;
}
int win_present(int id, int x, int y, int w, int h) {
    struct win *n = own(id);
    if (!n) return -1;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x + w > n->w) w = n->w - x;
    if (y + h > n->h) h = n->h - y;
    damage(n->x + x, n->y + y, n->x + x + w, n->y + y + h);
    return 0;
}
int win_poll(int id, struct event *e) {
    struct win *n = own(id);
    if (!n) return -1;
    if (n->qr == n->qw) return 0;
    *e = n->q[n->qr++ % 64];
    return 1;
}
int win_pending(struct proc *p) {
    for (int i = 0; i < NWIN; i++)
        if (wins[i].owner == p && wins[i].qr != wins[i].qw) return 1;
    return 0;
}

// ---- input routing (called from interrupt handlers) ----
void win_key(int k, int down) {
    struct win *f = focused();
    if (f) post(f, (struct event){.type = down ? EV_KEYDOWN : EV_KEYUP, .key = k});
}
void win_mouse_rel(int ddx, int ddy, int b) {
    win_mouse(mx + ddx, my + ddy, b);
}
void win_mouse(int x, int y, int b) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= SCREEN_W) x = SCREEN_W - 1;
    if (y >= SCREEN_H) y = SCREEN_H - 1;
    int moved = x != mx || y != my, press = b & ~mb, rel = mb & ~b;
    if (moved) {
        damage(mx, my, mx + 12, my + 19);
        mx = x;
        my = y;
        damage(mx, my, mx + 12, my + 19);
    }
    mb = b;
    if (drag) {
        if (moved) {
            damage_win(drag);
            drag->x = mx - dx;
            drag->y = my - dy;
            if (drag->y < TITLE) drag->y = TITLE;
            if (drag->y > SCREEN_H - 80) drag->y = SCREEN_H - 80;  // keep the title bar above the dock
            damage_win(drag);
        }
        if (!(b & 1)) drag = NULL;
        return;
    }
    struct win *w = grab;
    int title = 0;
    if (!w)
        for (int i = nz - 1; i >= 0; i--) {
            struct win *c = z[i];
            if (mx < c->x || mx >= c->x + c->w || my >= c->y + c->h) continue;
            if (my >= c->y) {
                w = c;
                break;
            }
            if (!(c->flags & WIN_DOCK) && my >= c->y - TITLE) {
                w = c;
                title = 1;
                break;
            }
        }
    if (!w) return;
    if (press && !(w->flags & WIN_DOCK) && w != focused()) {
        refocus();
        raise(w);
        damage_win(w);
    }
    if (title) {
        if (!(press & 1)) return;
        if (mx >= w->x + w->w - 28) {
            if (w->closing++) do_killtree(w->owner->pid), do_kill(w->owner->pid);
            post(w, (struct event){.type = EV_CLOSE});
            return;
        }  // second click force-kills
        drag = w;
        dx = mx - w->x;
        dy = my - w->y;
        return;
    }
    struct event e = {.btn = b, .x = mx - w->x, .y = my - w->y};
    if (moved) {
        e.type = EV_MOVE;
        post(w, e);
    }
    if (press) {
        grab = w;
        e.type = EV_DOWN;
        e.btn = press;
        post(w, e);
    }
    if (rel) {
        if (!b) grab = NULL;
        e.type = EV_UP;
        e.btn = rel;
        post(w, e);
    }
}
