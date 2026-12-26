/* Pulse, variability, motion cancelling and sleep, on made-up signals. They show that the code does what it says.
 * They do not show how well it works on a real wrist. */
#include "../core/lp0_health.h"
#include "sim.h"
#include <stdio.h>
static int bad, done;
#define CHECK(c, ...)                                                                                                  \
    do {                                                                                                               \
        done++;                                                                                                        \
        if (!(c)) {                                                                                                    \
            bad++;                                                                                                     \
            printf("FAILED %s:%d ", __FILE__, __LINE__);                                                               \
            printf(__VA_ARGS__);                                                                                       \
            puts("");                                                                                                  \
        }                                                                                                              \
    } while (0)
static lp0_hrv_t H;
static lp0_ppg_t W;
static bool hrv(float v, bool still) { /* as in main.c */
    lp0_ppg_push(&W, v);
    return lp0_hrv_push(&H, v, still, W.conf > 0.45f ? W.hr : 0);
}
/* a run of minutes; returns the mean rmssd, and the truth of the same beats in *truth */
static float minutes(int count, float bpm, float jitter, float noise, float *truth, float *hr, int *good) {
    heart_t h = {0};
    float s = 0, t = 0, r = 0, last = 0, was = 0;
    int c = 0, k = 0;
    memset(&H, 0, sizeof H);
    lp0_ppg_init(&W);
    for (int i = 0; i < LP0_HRV_N * count; i++) {
        double b = h.beat;
        float ph = heart(&h, 0.04, bpm, jitter);
        (void)ph;
        if (h.beat != b) { /* a beat has just ended: its length is known */
            last = (float)(h.beat - b) * 1000;
            if (was > 0) {
                t += (last - was) * (last - was);
                k++;
            }
            was = last;
        }
        if (hrv(200000 - 1500 * (ppg_wave(SINCE(h, bpm)) + noise * gauss()), true) && H.hr > 0) {
            s += H.rmssd;
            r += H.hr;
            c++;
        }
    }
    *truth = sqrtf(t / k);
    *hr = c ? r / c : 0;
    *good = c;
    return c ? s / c : 0;
}
/* pulse with an arm swinging at `step` Hz whose motion leaks into the light, as a filtered copy of two axes */
static float moving_pulse(float bpm, float step, float leak, bool clean) {
    lp0_ppg_t p;
    lp0_clean_t c = {0};
    heart_t h = {0};
    lp0_ppg_init(&p);
    float a1 = 0, a2 = 0, err = 0;
    int n = 0;
    for (int i = 0; i < 25 * 120; i++) {
        heart(&h, 0.04, bpm, 5);
        float t = i * 0.04f, w = 6.28318f * step * t;
        float g[3] = {0.30f * sinf(w) + 0.10f * sinf(2 * w + 1) + 0.01f * gauss(),
                      0.20f * cosf(w) + 0.05f * sinf(3 * w) + 0.01f * gauss(), 1 + 0.15f * sinf(2 * w) + 0.01f * gauss()};
        a2 = a1;
        a1 = 0.7f * a1 + g[0] - 0.5f * g[1];
        float v = 200000 - 1500 * ppg_wave(SINCE(h, bpm)) + leak * (a1 + 0.4f * a2) + 40 * gauss();
        if (lp0_ppg_push(&p, clean ? lp0_clean_push(&c, v, g) : v) && t > 40) {
            err += fabsf((p.conf > 0.45f ? p.hr : 0) - bpm);
            n++;
        }
    }
    return err / n;
}
static lp0_sleep_t Z;
static void lie(float minutes_, float every_min, bool pulse, float shake) { /* turns 30 degrees every so often */
    static float a;
    for (int i = 0; i < (int)(minutes_ * 60 * 25); i++) {
        if (every_min > 0 && i % (int)(every_min * 60 * 25) == 0)
            a = a > 0 ? 0 : 0.52f;
        float g[3] = {cosf(a) + shake * gauss(), 0.002f * gauss(), sinf(a) + shake * gauss()};
        lp0_sleep_push(&Z, g, pulse && i % 25 == 0);
        CHECK(isfinite(Z.angle) && isfinite(Z.enmo) && Z.enmo >= 0, "angle %f enmo %f", Z.angle, Z.enmo);
    }
}
int main(void) {
    float truth, hr;
    int good;
    for (int bpm = 40; bpm <= 140; bpm += 20) {
        float r = minutes(5, bpm, 20, 0.01f, &truth, &hr, &good);
        printf("variability at %3d bpm: true %4.1f ms, read %4.1f ms, pulse %5.1f, %d of 5 minutes good\n", bpm, truth, r, hr, good);
        CHECK(good >= 4 && fabsf(hr - bpm) < 1.0f, "pulse %.1f of %d, good %d", hr, bpm, good);
        CHECK(fabsf(r - truth) < 0.15f * truth + 2, "rmssd %.1f, true %.1f", r, truth);
    }
    for (int bpm = 160; bpm <= 210; bpm += 10) { /* past its limit it must stay silent, not guess */
        float r = minutes(5, bpm, 20, 0.01f, &truth, &hr, &good);
        CHECK(good == 0 && r == 0, "%d bpm gave rmssd %.1f at %.1f bpm", bpm, r, hr);
    }
    for (int j = 0; j <= 80; j += 20) {
        float r = minutes(10, 60, j, 0.01f, &truth, &hr, &good);
        printf("variability at 60 bpm: true %5.1f ms, read %5.1f ms, %d of 10 minutes good\n", truth, r, good);
        CHECK(good >= 9 && fabsf(r - truth) < 0.15f * truth + 3, "rmssd %.1f, true %.1f", r, truth);
    }
    memset(&H, 0, sizeof H); /* nothing to find, and nothing at all */
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < LP0_HRV_N * 5; i++)
            if (hrv(200000 + (k ? 0 : 300 * gauss()), true))
                CHECK(H.rmssd == 0 && H.hr == 0, "%s gave %.0f bpm, rmssd %.0f", k ? "a flat line" : "noise", H.hr, H.rmssd);
    { /* moved for 30 s of the minute: no number */
        heart_t h = {0};
        for (int i = 0; i < LP0_HRV_N; i++) {
            heart(&h, 0.04, 60, 20);
            hrv(200000 - 1500 * ppg_wave(SINCE(h, 60)), i > 750);
        }
        CHECK(H.rmssd == 0 && H.good_pct < 60, "moving gave rmssd %.0f, %d%% good", H.rmssd, H.good_pct);
    }
    float with = 0, without = 0, worst = 0;
    int runs = 0;
    for (float step = 1.4f; step < 3.2f; step += 0.3f)
        for (int bpm = 70; bpm <= 170; bpm += 20) {
            if (fabsf(step * 60 - bpm) < 12 || fabsf(step * 30 - bpm) < 12)
                continue; /* the known limit, below */
            float a = moving_pulse(bpm, step, 6000, false), b = moving_pulse(bpm, step, 6000, true);
            without += a;
            with += b;
            worst = b > worst ? b : worst;
            runs++;
        }
    printf("arm swinging, %d cases: pulse wrong by %.1f bpm on average without cancelling, %.1f with it (worst %.1f)\n", runs,
           without / runs, with / runs, worst);
    CHECK(with < 0.25f * without && with / runs < 5, "cancelling: %.1f to %.1f", without / runs, with / runs);
    float same = moving_pulse(120, 2.0f, 6000, true);
    printf("arm swinging at exactly the pulse rate (120): wrong by %.1f bpm. Not a promise: here the two look alike\n", same);
    float still = moving_pulse(70, 0, 0, true);
    CHECK(still < 1.5f, "a still wrist got worse: %.1f", still);
    { /* a still wrist: the light must come through untouched */
        lp0_clean_t c = {0};
        float g[3] = {0, 0, 1};
        for (int i = 0; i < 500; i++) {
            float v = 200000 + 100 * gauss();
            CHECK(lp0_clean_push(&c, v, g) == v, "changed the light with no motion");
        }
    }
    lp0_sleep_reset(&Z);
    lie(4.8f, 0, true, 0.002f);
    CHECK(!Z.asleep, "asleep before 5 minutes");
    lie(1, 0, true, 0.002f);
    CHECK(Z.asleep, "still for 6 minutes, not asleep");
    lie(1, 0.5f, true, 0.02f);
    CHECK(!Z.asleep, "turning over, still asleep");
    lie(30, 2, true, 0.02f);
    CHECK(!Z.asleep, "turning every 2 minutes counted as sleep");
    lp0_sleep_reset(&Z);
    lie(60, 0, false, 0.001f);
    CHECK(!Z.asleep, "a band lying on a table fell asleep");
    { /* below 1 g, where Ambiq's own formula fails */
        float g[3] = {0, 0, 0.98f};
        lp0_sleep_reset(&Z);
        for (int i = 0; i < 125; i++)
            lp0_sleep_push(&Z, g, true);
        CHECK(Z.enmo == 0 && fabsf(Z.angle - 90) < 0.1f, "0.98 g gave enmo %f angle %f", Z.enmo, Z.angle);
    }
    printf("sleep: starts after 5 still minutes, ends on a turn, never without a pulse\n");
    if (bad)
        printf("%d of %d checks FAILED\n", bad, done);
    else
        printf("health: all %d checks passed\n", done);
    return bad != 0;
}
