// CHIP-8: an emulator for a 1977 virtual machine, running on our OS. usage: chip8 [rom]
#include "libc.h"
#define K 9
static struct win w;
static u8 m[4096], V[16], scr[32][64], key[16];
static u16 I, pc = 0x200, st[16];
static int sp, dt, sound;
static const u8 F[80] = {0xF0, 0x90, 0x90, 0x90, 0xF0, 0x20, 0x60, 0x20, 0x20, 0x70, 0xF0, 0x10, 0xF0, 0x80,
                         0xF0, 0xF0, 0x10, 0xF0, 0x10, 0xF0, 0x90, 0x90, 0xF0, 0x10, 0x10, 0xF0, 0x80, 0xF0,
                         0x10, 0xF0, 0xF0, 0x80, 0xF0, 0x90, 0xF0, 0xF0, 0x10, 0x20, 0x40, 0x40, 0xF0, 0x90,
                         0xF0, 0x90, 0xF0, 0xF0, 0x90, 0xF0, 0x10, 0xF0, 0xF0, 0x90, 0xF0, 0x90, 0x90, 0xE0,
                         0x90, 0xE0, 0x90, 0xE0, 0xF0, 0x80, 0x80, 0x80, 0xF0, 0xE0, 0x90, 0x90, 0x90, 0xE0,
                         0xF0, 0x80, 0xF0, 0x80, 0xF0, 0xF0, 0x80, 0xF0, 0x80, 0x80};
static int step(void) {  // returns 0 on an illegal instruction
    u16 o = m[pc & 4095] << 8 | m[(pc + 1) & 4095];
    pc += 2;
    int x = o >> 8 & 15, y = o >> 4 & 15, n = o & 15, nn = o & 255, a = o & 4095, f;
    switch (o >> 12) {
    case 0:
        if (o == 0xE0)
            memset(scr, 0, sizeof scr);
        else if (o == 0xEE && sp)
            pc = st[--sp];
        else
            return 0;
        break;
    case 1: pc = a; break;
    case 2:
        if (sp == 16) return 0;
        st[sp++] = pc;
        pc = a;
        break;
    case 3:
        if (V[x] == nn) pc += 2;
        break;
    case 4:
        if (V[x] != nn) pc += 2;
        break;
    case 5:
        if (V[x] == V[y]) pc += 2;
        break;
    case 6: V[x] = nn; break;
    case 7: V[x] += nn; break;
    case 8:
        switch (n) {
        case 0: V[x] = V[y]; break;
        case 1: V[x] |= V[y]; break;
        case 2: V[x] &= V[y]; break;
        case 3: V[x] ^= V[y]; break;
        case 4:
            f = V[x] + V[y] > 255;
            V[x] += V[y];
            V[15] = f;
            break;
        case 5:
            f = V[x] >= V[y];
            V[x] -= V[y];
            V[15] = f;
            break;
        case 6:
            f = V[x] & 1;
            V[x] >>= 1;
            V[15] = f;
            break;
        case 7:
            f = V[y] >= V[x];
            V[x] = V[y] - V[x];
            V[15] = f;
            break;
        case 14:
            f = V[x] >> 7;
            V[x] <<= 1;
            V[15] = f;
            break;
        default: return 0;
        }
        break;
    case 9:
        if (V[x] != V[y]) pc += 2;
        break;
    case 10: I = a; break;
    case 11: pc = a + V[0]; break;
    case 12: V[x] = rnd() >> 13 & nn; break;
    case 13:
        f = 0;
        for (int j = 0; j < n; j++)
            for (int i = 0; i < 8; i++)
                if (m[(I + j) & 4095] >> (7 - i) & 1) {
                    int X = (V[x] & 63) + i, Y = (V[y] & 31) + j;
                    if (X < 64 && Y < 32) {
                        f |= scr[Y][X];
                        scr[Y][X] ^= 1;
                    }
                }
        V[15] = f;
        break;
    case 14:
        if (nn == 0x9E) {
            if (key[V[x] & 15]) pc += 2;
        } else if (nn == 0xA1) {
            if (!key[V[x] & 15]) pc += 2;
        } else
            return 0;
        break;
    case 15:
        switch (nn) {
        case 7: V[x] = dt; break;
        case 10:
            for (f = 0; f < 16 && !key[f]; f++)
                ;
            if (f == 16)
                pc -= 2;
            else
                V[x] = f;
            break;
        case 0x15: dt = V[x]; break;
        case 0x18: sound = V[x]; break;
        case 0x1E: I += V[x]; break;
        case 0x29: I = (V[x] & 15) * 5; break;
        case 0x33:
            m[I & 4095] = V[x] / 100;
            m[(I + 1) & 4095] = V[x] / 10 % 10;
            m[(I + 2) & 4095] = V[x] % 10;
            break;
        case 0x55:
            for (int i = 0; i <= x; i++)
                m[(I + i) & 4095] = V[i];
            break;
        case 0x65:
            for (int i = 0; i <= x; i++)
                V[i] = m[(I + i) & 4095];
            break;
        default: return 0;
        }
        break;
    }
    return 1;
}
static int map(int k) {
    static const char q[] = "x123qweasdzc4rfv";
    if (k == KEY_LEFT) return 4;
    if (k == KEY_RIGHT) return 6;
    if (k == KEY_UP) return 2;
    if (k == KEY_DOWN) return 8;
    const char *p = strchr(q, k);
    return p && k ? p - q : -1;
}
int main(int c, char **v) {
    memcpy(m, F, 80);
    const char *rom = c > 1 ? v[1] : "/roms/catch.ch8";
    int f = open(rom, O_READ);
    if (f < 0 || read(f, m + 0x200, 3584) <= 0) {
        printf("chip8: cannot read %s\n", rom);
        return 1;
    }
    win_open(&w, 64 * K, 32 * K + 24, 400, 90, 0, "CHIP-8");
    srnd(ticks() + 9);
    int ok = 1, rows = 0;
    u32 t = ticks();
    static u8 held[64 * 32];  // phosphor glow hides the flicker CHIP-8's XOR drawing causes
    for (;;) {
        struct event e;
        while (win_event(&w, &e)) {
            if (e.type == EV_KEYDOWN || e.type == EV_KEYUP) {
                int k = map(e.key);
                if (k >= 0) key[k] = e.type == EV_KEYDOWN;
            }
            if (e.type == EV_DOWN) {
                key[e.x < w.w / 2 ? 4 : 6] = 1;
            }
            if (e.type == EV_UP) key[4] = key[6] = 0;
        }
        for (int i = 0; i < 12 && ok; i++)
            ok = step();
        rows += 60;
        while (rows >= 50) {
            rows -= 50;
            if (dt) dt--;
            if (sound) sound--;
        }
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 64; x++) {
                u8 *g = &held[y * 64 + x];
                *g = scr[y][x] ? 255 : *g > 70 ? *g - 70 : 0;
                rect(&w, x * K, y * K, K, K, mix(0x2A1030, 0xFFC36B, *g));
            }
        rect(&w, 0, 32 * K, w.w, 24, 0x1A0A1E);
        text(&w, 8, 32 * K + 4,
             ok ? "arrow keys or click left/right to move" : "illegal instruction: the program stopped",
             0xD9B8D0, 1);
        win_show(&w);
        t += 2;
        int d = t - ticks();
        if (d > 0)
            sleep(d * 10 - 9);
        else
            t = ticks();
    }
}
