/* Made-up body signals and a RAM flash, for host tests and the desktop simulator. Not real recordings. */
#pragma once
#include "lp0_core.h"
#include <math.h>
#include <stdlib.h>
static uint32_t rng_ = 1;
static float rnd(void) {
    rng_ = rng_ * 1664525u + 1013904223u;
    return (float)(rng_ >> 8) / 8388608.0f - 1.0f;
}
static float gauss(void) {
    float s = 0;
    for (int i = 0; i < 12; i++)
        s += rnd();
    return s * 0.5f;
}
typedef struct {
    double t, beat;
    float rr;
} heart_t;
/* time since the beat as a share of the mean interval, so the pulse shape does not stretch beat by beat */
#define SINCE(h, bpm) ((float)(((h).t - (h).beat) * (bpm) / 60.0))
/* advance by dt; bpm mean with beat-to-beat jitter (ms). Returns phase 0..1 */
static float heart(heart_t *h, double dt, float bpm, float jitter_ms) {
    if (h->rr <= 0)
        h->rr = 60.0f / bpm;
    h->t += dt;
    while (h->t - h->beat >= h->rr) {
        h->beat += h->rr;
        h->rr = 60.0f / bpm + jitter_ms * 0.001f * gauss();
    }
    return (float)((h->t - h->beat) / h->rr);
}
static float ppg_wave(float ph) {
    float a = (ph - 0.18f) / 0.09f, b = (ph - 0.48f) / 0.12f;
    return expf(-0.5f * a * a) + 0.35f * expf(-0.5f * b * b);
}
static float ecg_wave(float s, float rr) { /* s = seconds since beat; the T wave comes sooner at high rates */
#define G(c, w, h) ((h) * expf(-0.5f * ((s - (c)) / (w)) * ((s - (c)) / (w))))
    return G(.10f, .020f, .12f) + G(.175f, .008f, -.12f) + G(.20f, .010f, 1.0f) + G(.225f, .009f, -.22f) +
           G(.20f + .22f * sqrtf(rr), .045f * sqrtf(rr), .28f);
}
#ifndef FSIZE
#define FSIZE (64 * 4096)
#endif
static uint8_t fl[FSIZE];
static int fail_after = -1;
static int f_read(uint32_t a, void *b, size_t n) {
    if (a + n > FSIZE)
        return -1;
    memcpy(b, fl + a, n);
    return 0;
}
static int f_write(uint32_t a, const void *b, size_t n) {
    if (a + n > FSIZE)
        return -1;
    for (size_t i = 0; i < n; i++) {
        if (fail_after == 0)
            return -1;
        if (fail_after > 0)
            fail_after--;
        fl[a + i] &= ((const uint8_t *)b)[i];
    }
    return 0;
}
static int erases;
static int f_erase(uint32_t a) {
    if (a % 4096)
        return -1;
    erases++;
    memset(fl + a, 0xFF, 4096);
    return 0;
}
static const lp0_flash_t FLASH = {f_read, f_write, f_erase, FSIZE, 4096};
