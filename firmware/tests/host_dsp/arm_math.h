/* Stand-in for the few CMSIS-DSP calls that nsx-physiokit makes, for host tests only. The band uses Arm's library.
 * Compared with Arm's CMSIS-DSP v1.17.0 by `make dsp CMSIS_DSP=folder`. */
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
typedef float float32_t;
#ifndef PI
#define PI 3.14159265358979f
#endif
typedef struct {
    uint32_t numStages;
    float32_t *pState;
    const float32_t *pCoeffs;
} arm_biquad_casd_df1_inst_f32;
static inline void arm_fill_f32(float32_t v, float32_t *d, uint32_t n) {
    while (n--)
        *d++ = v;
}
static inline void arm_dot_prod_f32(const float32_t *a, const float32_t *b, uint32_t n, float32_t *r) {
    float32_t s = 0;
    while (n--)
        s += *a++ * *b++;
    *r = s;
}
static inline void arm_mean_f32(const float32_t *a, uint32_t n, float32_t *r) {
    float32_t s = 0;
    for (uint32_t i = 0; i < n; i++)
        s += a[i];
    *r = s / (float32_t)n;
}
static inline void arm_std_f32(const float32_t *a, uint32_t n, float32_t *r) { /* divides by n - 1, as Arm's does */
    float32_t m, s = 0;
    arm_mean_f32(a, n, &m);
    for (uint32_t i = 0; i < n; i++)
        s += (a[i] - m) * (a[i] - m);
    *r = n > 1 ? sqrtf(s / (float32_t)(n - 1)) : 0;
}
static inline void arm_rms_f32(const float32_t *a, uint32_t n, float32_t *r) {
    float32_t s;
    arm_dot_prod_f32(a, a, n, &s);
    *r = sqrtf(s / (float32_t)n);
}
static inline void arm_offset_f32(const float32_t *a, float32_t v, float32_t *d, uint32_t n) {
    while (n--)
        *d++ = *a++ + v;
}
static inline void arm_scale_f32(const float32_t *a, float32_t v, float32_t *d, uint32_t n) {
    while (n--)
        *d++ = *a++ * v;
}
static inline void arm_sub_f32(const float32_t *a, const float32_t *b, float32_t *d, uint32_t n) {
    while (n--)
        *d++ = *a++ - *b++;
}
static inline void arm_max_f32(const float32_t *a, uint32_t n, float32_t *r, uint32_t *at) {
    *r = a[0];
    *at = 0;
    for (uint32_t i = 1; i < n; i++)
        if (a[i] > *r) {
            *r = a[i];
            *at = i;
        }
}
static inline float32_t arm_cos_f32(float32_t x) {
    return cosf(x);
}
static inline void arm_biquad_cascade_df1_init_f32(arm_biquad_casd_df1_inst_f32 *s, uint8_t n, const float32_t *c,
                                                   float32_t *st) {
    s->numStages = n;
    s->pCoeffs = c;
    s->pState = st;
    arm_fill_f32(0, st, 4u * n);
}
static inline void arm_biquad_cascade_df1_f32(const arm_biquad_casd_df1_inst_f32 *s, const float32_t *in, float32_t *out,
                                              uint32_t n) {
    const float32_t *c = s->pCoeffs;
    float32_t *z = s->pState; /* x1 x2 y1 y2 */
    for (uint32_t k = 0; k < s->numStages; k++, c += 5, z += 4, in = out)
        for (uint32_t i = 0; i < n; i++) {
            float32_t x = in[i], y = c[0] * x + c[1] * z[0] + c[2] * z[1] + c[3] * z[2] + c[4] * z[3];
            z[1] = z[0];
            z[0] = x;
            z[3] = z[2];
            z[2] = y;
            out[i] = y;
        }
}
