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
/* one minute at 60 bpm with something odd in it; returns the rmssd, and the truth of its normal beats in *truth */
enum { GLITCHES, DEEP_BREATH, LIVELY_HALF, EARLY_BEAT };
static float odd_minute(int kind, float *truth) {
    heart_t h = {0};
    float t = 0, last = 0, was = 0, bump = -9;
    int k = 0, beats = 0;
    memset(&H, 0, sizeof H);
    lp0_ppg_init(&W);
    for (int i = 0; i < LP0_HRV_N; i++) {
        double b = h.beat;
        heart(&h, 0.04, 60, kind == DEEP_BREATH ? 12 : 15);
        if (h.beat != b) {
            last = (float)(h.beat - b) * 1000;
            beats++;
            if (was > 0 && !(kind == EARLY_BEAT && beats >= 26 && beats <= 28)) {
                t += (last - was) * (last - was);
                k++;
            }
            was = last;
            float breath = ((float)h.beat - 30) / 8;
            if (kind == DEEP_BREATH && breath > 0 && breath < 1)
                h.rr -= 0.18f * sinf(6.28318f * breath);
            if (kind == LIVELY_HALF)
                h.rr = 1 + (h.beat < 30 ? 0.010f : 0.055f) * gauss();
            if (kind == EARLY_BEAT && (beats == 25 || beats == 26))
                h.rr = beats == 25 ? 0.72f : 1.28f;
            if (kind == GLITCHES && rnd() > 0.9f) /* a bump in the light somewhere in one beat of twenty */
                bump = (float)h.t + 0.5f * (rnd() + 1);
        }
        float d = ((float)h.t - bump) / 0.1f;
        hrv(200000 - 1500 * (ppg_wave(SINCE(h, 60)) + 0.6f * expf(-0.5f * d * d) + 0.02f * gauss()), true);
    }
    *truth = sqrtf(t / k);
    return H.rmssd;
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
/* blood oxygen: one reading. ratio = true R; perf = infrared pulse as a share; lag = red and infrared late by so many seconds */
static lp0_spo2_t O;
static int ox_n, ox_last;
static bool ox_lit;
static void ox_send(lp0_dev_t *d, const uint8_t *f, size_t n) {
    (void)d;
    CHECK(f[0] == LP0_EVT_SPO2 && n == LP0_SPO2_EVENT_SIZE + 5, "event %d", f[0]);
    ox_last = f[3 + 10];
    ox_n++;
}
static int ox_light(lp0_dev_t *d, bool on) {
    (void)d;
    ox_lit = on;
    return 0;
}
static int oxygen(float ratio, float perf, float noise, float bpm, float move_from, float move_to, bool pulse, float drift, float artefact) {
    heart_t h = {0};
    static lp0_ppg_t p;
    lp0_ppg_init(&p);
    lp0_spo2_begin(&O);
    float sway = 0;
    for (int i = -250;; i++) { /* the pulse has been read for 10 s when it starts, as on a wrist */
        heart(&h, 0.04, bpm, 25);
        float t = i * .04f, w = pulse ? ppg_wave(SINCE(h, bpm)) : 0, b = drift * sinf(6.2832f * .25f * t); /* breathing */
        sway = .8f * sway + artefact * gauss();
        float g = 200000 * (1 - .0075f * w + b + sway) + 60 * gauss(), r = 150000 * (1 - ratio * perf * w + b + sway) + noise * gauss(),
              q = 180000 * (1 - perf * w + b + sway) + noise * gauss();
        lp0_ppg_push(&p, g);
        if (i < 0)
            continue;
        int e = lp0_spo2_push(&O, g, r, q, !(t >= move_from && t < move_to), p.conf);
        if (e) {
            CHECK(abs(i - 874) < 2, "took %d samples", i);
            CHECK((e == LP0_SPO2_DONE) == (O.spo2 > 0), "state %d with %.1f", e, O.spo2);
            return e;
        }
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
    float off = 0;
    int cases = 0, none = 0;
    for (int o = 72; o <= 100; o += 4)
        for (int bpm = 45; bpm <= 150; bpm += 35)
            for (int k = 0; k < 5; k++) {
                float r = (110 - o) / 25.0f;
                int e = oxygen(r, .010f, 60, bpm, 0, 0, true, .001f, 0);
                CHECK(e == LP0_SPO2_DONE, "%d %% at %d bpm: state %d, %d good parts", o, bpm, e, O.good);
                if (e == LP0_SPO2_DONE) off = fmaxf(off, fabsf(O.spo2 - o));
                cases++;
            }
    CHECK(off < 2, "off by %.1f", off);
    printf("blood oxygen, %d made-up readings from 72 to 100 on the textbook line: worst error of the arithmetic %.1f\n", cases, off);
    float weak = 0; /* a faint pulse: right, or no number. Never a wrong one */
    for (int k = 0; k < 200; k++) {
        int e = oxygen(.52f, .0015f + .00002f * k, 150, 65, 0, 0, true, .001f, 0);
        none += e != LP0_SPO2_DONE;
        if (e == LP0_SPO2_DONE) weak = fmaxf(weak, fabsf(O.spo2 - 97));
    }
    CHECK(weak < 4 && none > 0, "faint pulse: off by %.1f, %d without a number", weak, none);
    printf("faint pulse: %d of 200 gave no number, worst error of the others %.1f\n", none, weak);
    CHECK(oxygen(.52f, .01f, 60, 65, 6, 9, true, .001f, 0) == LP0_SPO2_DONE && fabsf(O.spo2 - 97) < 2, "a short move, then still: %.1f", O.spo2);
    CHECK(oxygen(.52f, .01f, 60, 65, 6, 25, true, .001f, 0) == LP0_SPO2_MOVED, "moving most of the time");
    CHECK(oxygen(.52f, .01f, 60, 65, 0, 0, false, .001f, 0) == LP0_SPO2_WEAK, "no pulse: a band on a table");
    CHECK(oxygen(2.2f, .01f, 60, 65, 0, 0, true, .001f, 0) == LP0_SPO2_WEAK, "55 %%: outside the line, no number");
    CHECK(oxygen(.1f, .01f, 60, 65, 0, 0, true, .001f, 0) == LP0_SPO2_WEAK, "107 %%: the light is wrong, no number");
    int shaken = 0; /* light that shakes alike in all colours pulls R towards 1, which reads as 85 %: the classic false alarm */
    int given = 0;
    for (int a = 0; a < 9; a++)
        for (int k = 0; k < 100; k++)
            if (oxygen(.52f, .01f, 60, 65, 0, 0, true, 0, .0005f * a) == LP0_SPO2_DONE)
                given++, shaken += O.spo2 < 93;
    CHECK(shaken == 0 && given >= 200, "%d false low readings of %d", shaken, given);
    printf("shaking light the motion sensor missed, 900 readings: %d refused, %d falsely low by 4 or more\n", 900 - given, shaken);
    { /* the run as the phone sees it */
        lp0_safety_t sf = {0};
        lp0_dev_t dv = {.send = ox_send, .spo2 = ox_light, .safety = &sf};
        float v[3] = {2e5f, 1.5e5f, 1.8e5f};
        for (int c = 0; c < 3; c++) {
            ox_n = ox_last = 0;
            dv.spo2_on = ox_lit = true, sf.charging = false;
            O.run = false;
            int ticks = 0;
            for (; dv.spo2_on && ticks < 5000; ticks++) {
                dv.now_ms += 40;
                if (c == 1 && ticks == 200) sf.charging = true;
                lp0_spo2_tick(&dv, &O, c == 2 ? NULL : v, true, 1);
            }
            CHECK(!ox_lit && ox_last == (c == 1 ? LP0_SPO2_CHARGER : LP0_SPO2_WEAK), "case %d ended with %d, light %d", c, ox_last, ox_lit);
            CHECK(ticks <= 1130 && ox_n >= ticks / 25 - 1, "case %d: %d ticks, %d events", c, ticks, ox_n);
        }
    }
    const char *odd[] = {"glitches in the light", "one deep breath", "calm, then lively", "one early beat"};
    for (int kind = 0; kind < 4; kind++) {
        float is = 0, read = 0, wrong = 0;
        int with = 0, high = 0;
        for (int i = 0; i < 40; i++) {
            float r = odd_minute(kind, &truth);
            if (r <= 0)
                continue;
            is += truth;
            read += r;
            wrong += fabsf(r - truth);
            high += r > 2 * truth;
            with++;
        }
        printf("variability, %-21s: true %4.1f ms, read %4.1f ms, off by %4.1f, %d of 40 minutes good, %d of them twice too high\n", odd[kind],
               is / with, read / with, wrong / with, with, high);
        CHECK(with >= 36, "%s: only %d of 40 minutes gave a number", odd[kind], with);
        CHECK(high <= 2, "%s: %d minutes read more than twice the truth", odd[kind], high);
        CHECK(wrong < 0.15f * is + 3 * with, "%s: off by %.1f of %.1f", odd[kind], wrong / with, is / with);
    }
    if (bad)
        printf("%d of %d checks FAILED\n", bad, done);
    else
        printf("health: all %d checks passed\n", done);
    return bad != 0;
}
