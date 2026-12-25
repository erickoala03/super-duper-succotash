// A path tracer. Light is simulated by random walks; the picture starts noisy and converges.
#include "libc.h"
#define W 384
#define H 256
#define MAXSPP 400
typedef struct {
    float x, y, z;
} v3;
static inline v3 V(float x, float y, float z) {
    v3 r = {x, y, z};
    return r;
}
static inline v3 add(v3 a, v3 b) {
    return V(a.x + b.x, a.y + b.y, a.z + b.z);
}
static inline v3 sub(v3 a, v3 b) {
    return V(a.x - b.x, a.y - b.y, a.z - b.z);
}
static inline v3 mul(v3 a, float k) {
    return V(a.x * k, a.y * k, a.z * k);
}
static inline v3 had(v3 a, v3 b) {
    return V(a.x * b.x, a.y * b.y, a.z * b.z);
}
static inline float dot(v3 a, v3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static inline v3 norm(v3 a) {
    return mul(a, 1 / sqrtf(dot(a, a)));
}
static inline float rf(void) {
    return (rnd() >> 8) * (1.f / 16777216);
}
enum { MATTE, METAL, GLASS, LAMP };
static const struct {
    v3 c;
    float r;
    v3 col;
    int m;
    float fuzz;
} S[] = {{{0, -1000, 0}, 1000, {.8f, .8f, .8f}, MATTE, 0},
         {{0, 1, 0}, 1, {1, 1, 1}, GLASS, 0},
         {{-2.1f, 1, -.6f}, 1, {.95f, .62f, .35f}, METAL, .03f},
         {{2.1f, 1, -.5f}, 1, {.80f, .16f, .20f}, MATTE, 0},
         {{.9f, .35f, 1.7f}, .35f, {.25f, .45f, .85f}, MATTE, 0},
         {{-.8f, .3f, 1.6f}, .3f, {.9f, .9f, .95f}, METAL, .2f},
         {{-1.75f, .25f, 1.3f}, .25f, {1, .8f, .4f}, LAMP, 0},
         {{1.8f, .28f, 1.4f}, .28f, {1, 1, 1}, GLASS, 0},
         {{.1f, .22f, 2.2f}, .22f, {.35f, .7f, .4f}, MATTE, 0}};
#define NS (int)(sizeof S / sizeof *S)
static u32 rays;
static v3 sum[W * H];
static struct win w;
static v3 ball(void) {
    for (;;) {
        v3 p = V(rf() * 2 - 1, rf() * 2 - 1, rf() * 2 - 1);
        float d = dot(p, p);
        if (d < 1 && d > 1e-6f) return p;
    }
}
static v3 trace(v3 o, v3 d) {
    v3 thr = V(1, 1, 1), out = V(0, 0, 0);
    for (int depth = 0; depth < 8; depth++) {
        rays++;
        float best = 1e9f;
        int hit = -1;
        for (int i = 0; i < NS; i++) {
            v3 oc = sub(o, S[i].c);
            float b = dot(oc, d), c = dot(oc, oc) - S[i].r * S[i].r, q = b * b - c;
            if (q <= 0) continue;
            q = sqrtf(q);
            float t = -b - q;
            if (t < 1e-3f) t = -b + q;
            if (t > (i ? 1e-3f : 2e-3f) && t < best) best = t, hit = i;
        }
        if (hit < 0) {
            float t = .5f * (d.y + 1);
            v3 sky = add(mul(V(1.0f, .62f, .38f), 1 - t), mul(V(.22f, .30f, .78f), t));
            float s = dot(d, V(.485f, .485f, .728f));
            if (s > .97f) sky = add(sky, V(9, 7, 4.5f));
            return add(out, had(thr, sky));
        }
        v3 p = add(o, mul(d, best)), n = mul(sub(p, S[hit].c), 1 / S[hit].r), col = S[hit].col;
        if (!hit) {
            int k = (int)(p.x * 1.4f + 1000) + (int)(p.z * 1.4f + 1000);
            col = k & 1 ? V(.85f, .82f, .78f) : V(.16f, .14f, .2f);
        }
        if (S[hit].m == LAMP) return add(out, had(thr, mul(col, 7)));
        if (S[hit].m == MATTE) {
            d = norm(add(n, mul(norm(ball()), .999f)));
            thr = had(thr, col);
        } else if (S[hit].m == METAL) {
            d = norm(add(sub(d, mul(n, 2 * dot(d, n))), mul(ball(), S[hit].fuzz)));
            if (dot(d, n) <= 0) return out;
            thr = had(thr, col);
        } else {
            float c = -dot(d, n), e = 1 / 1.5f;
            if (c < 0) c = -c, n = mul(n, -1), e = 1.5f;
            float k = 1 - e * e * (1 - c * c), x = 1 - c, f = .04f + .96f * x * x * x * x * x;
            if (k < 0 || rf() < f)
                d = add(d, mul(n, 2 * c));
            else
                d = add(mul(d, e), mul(n, e * c - sqrtf(k)));
            d = norm(d);
        }
        o = p;
        if (depth > 3) {
            float q = thr.x > thr.y ? thr.x : thr.y;
            if (rf() > q) return out;
            if (q < 1) thr = mul(thr, 1 / q);
        }
    }
    return out;
}
static int tone(float x) {
    x = x / (1 + x * .35f);
    x = sqrtf(x > 1 ? 1 : x < 0 ? 0 : x);
    return (int)(x * 255);
}
int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    win_open(&w, W, H + 22, 28, 40, 0, "Path tracer");
    srnd(ticks() + 77);
    rect(&w, 0, 0, W, H + 22, 0x1E1626);
    win_show(&w);
    v3 eye = V(0, 1.7f, 6.2f), f = norm(sub(V(0, .75f, 0), eye)), r = norm(V(-f.z, 0, f.x)),
       u = V(r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x);
    u32 t0 = ticks();
    struct event e;
    for (int spp = 1; spp <= MAXSPP; spp++) {
        float inv = 1.f / spp;
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                float a = (x + rf() - W / 2) * (.72f / (H / 2)), b = (H / 2 - y - rf()) * (.62f / (H / 2));
                v3 d = norm(add(f, add(mul(r, a * .86f), mul(u, b * 1.0f))));
                v3 *s = &sum[y * W + x];
                *s = add(*s, trace(eye, d));
                w.px[y * W + x] = tone(s->x * inv) << 16 | tone(s->y * inv) << 8 | tone(s->z * inv);
            }
            if ((y & 15) == 15) {
                win_show_rect(&w, 0, y - 15, W, 16);
                while (win_event(&w, &e))
                    ;
            }
        }
        u32 dt = ticks() - t0;
        rect(&w, 0, H, W, 22, 0x1E1626);
        textf(&w, 8, H + 3, 0xEDE3EC, "%d of %d samples/pixel   %u thousand rays/s", spp, MAXSPP,
              dt ? rays / 10 / dt : 0);
        win_show_rect(&w, 0, H, W, 22);
        if (rays > 0x30000000) rays /= 2, t0 += dt / 2;
    }
    for (;;) {
        win_wait(-1, 0);
        while (win_event(&w, &e))
            ;
    }
}
