#pragma once
#include "net.h"
static float expf_(float x) {
    if (x < -60) return 0;
    int n = (int)(x * 1.442695f - (x < 0));
    float r = x - n * .6931472f,
          s = 1 + r * (1 + r * (.5f + r * (.1666667f + r * (.0416667f + r * .0083333f))));
    union {
        float f;
        u32 u;
    } k = {.u = (u32)(n + 127) << 23};
    return s * k.f;
}
static void net(const float *in, float *o) {  // 64 -> 48 -> 10, ReLU, softmax
    float h[HID];
    for (int j = 0; j < HID; j++) {
        float s = B1[j];
        for (int i = 0; i < 64; i++)
            s += in[i] * W1[i * HID + j];
        h[j] = s > 0 ? s : 0;
    }
    float mx = -1e9f, t = 0;
    for (int k = 0; k < 10; k++) {
        float s = B2[k];
        for (int j = 0; j < HID; j++)
            s += h[j] * W2[j * 10 + k];
        o[k] = s;
        if (s > mx) mx = s;
    }
    for (int k = 0; k < 10; k++)
        t += o[k] = expf_(o[k] - mx);
    for (int k = 0; k < 10; k++)
        o[k] /= t;
}
