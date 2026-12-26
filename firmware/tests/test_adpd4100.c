/* Runs the real ADPD4100 driver against a model of the chip built from the public datasheet (Rev 0).
 * It proves the driver's logic, not the chip: nothing here has touched silicon. */
#include "../drivers/adpd4100.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad, all;
#define CHECK(c, ...)                                                                                        \
    do {                                                                                                     \
        all++;                                                                                               \
        if (!(c)) {                                                                                          \
            bad++;                                                                                           \
            printf("FAIL line %d: ", __LINE__);                                                              \
            printf(__VA_ARGS__);                                                                             \
            puts("");                                                                                        \
        }                                                                                                    \
    } while (0)
#include "adpd_sim.h"
static void nap(void *x, int ms) { (void)x; advance(ms * 1e-3); }
static uint32_t pulse(void *x) {
    (void)x;
    advance(3e-6);
    trigger();
    return (uint32_t)llround(c.t * 1e6);
}
static adpd4100_t d;
static void fresh(void) {
    power_on();
    d = (adpd4100_t){.bus = {xfer, nap, pulse, NULL}};
}
int main(void) {
    float g;
    int16_t uv[128];
    fresh();
    CHECK(adpd4100_init(&d) == 0 && c.resets == 1, "start-up");
    CHECK(!(c.r[0x10] & 1), "must not run by itself");
    CHECK(!(c.r[0x0B] & 0x400) && !c.r[0x22], "measuring circuit and trigger input must be off again");
    /* faults at start */
    fresh(); c.r[8] = 0x02C0;
    CHECK(adpd4100_init(&d) == ADPD4100_WRONG_CHIP && !c.resets, "wrong chip");
    fresh(); c.bus_dead = 1;
    CHECK(adpd4100_init(&d) == ADPD4100_BUS, "dead bus");
    fresh(); c.stuck = 1;
    CHECK(adpd4100_init(&d) == ADPD4100_NOT_SET, "writes that do not arrive");
    fresh(); c.no_pulse = 1;
    CHECK(adpd4100_init(&d) == ADPD4100_CLOCK, "no time stamp");
    fresh(); c.lf = 0.5e6;
    CHECK(adpd4100_init(&d) == ADPD4100_CLOCK, "clock far out of range");
    /* slow and fast parts must still sample at the right speed */
    for (double lf = .88; lf < 1.13; lf += .04)
        for (double hf = .9; hf < 1.11; hf += .1)
            for (int two = 0; two < 2; two++) {
                fresh(); c.lf = lf * 1e6; c.hf = hf * 32e6;
                CHECK(adpd4100_init(&d) == 0, "start with clocks %.2f %.2f", lf, hf);
                CHECK(fabs(trim32() / 32e6 - 1) < .003, "32 MHz clock off by %.2f%%", 100 * (trim32() / 32e6 - 1));
                adpd4100_run(&d, two ? ADPD4100_PPG_ECG : ADPD4100_PPG);
                double hz = c.lf / ((uint32_t)c.r[0x0E] << 16 | c.r[0x0D]), want = two ? 250 : 25;
                CHECK(fabs(hz / want - 1) < 3e-4, "%.3f Hz, wanted %.0f", hz, want);
            }
    /* light: rate, level control, cap */
    for (int s = 0; s < 6; s++) {
        fresh();
        c.light = (double[]){.02, .05, .1, .3, 1.0, 3.0}[s]; /* uA for each mA, all four photodiodes */
        adpd4100_init(&d);
        adpd4100_run(&d, ADPD4100_PPG);
        int n = 0, sat = 0;
        float max_led = 0, last = 0, jump = 0;
        for (int i = 0; i < 25 * 120; i++) {
            nap(0, 40);
            CHECK(adpd4100_poll(&d) == 0, "poll");
            if (adpd4100_ppg(&d, &g) == 0) {
                n++;
                if (i > 2900 && d.ppg_peak > .97f) sat++;
                if (i > 2900 && last) jump = fmaxf(jump, fabsf(g / last - 1));
                last = g;
                CHECK(adpd4100_agc(&d) == 0, "level control");
            }
            max_led = fmaxf(max_led, c.seen_led);
        }
        CHECK(abs(n - 3000) <= 20, "25 Hz expected, got %d in 120 s", n);
        for (int i = 0; i < 3; i++)
            CHECK((c.green[i] > 0) == (i < ADPD4100_GREENS) && (!c.green[i] || c.green[i] == c.seen_led), "green %d gets %.1f mA", i + 1, c.green[i]);
        CHECK(c.other == 0, "red, infrared or an unused output is lit in the heart rate slot: %.1f mA", c.other);
        CHECK(c.all_led <= 400, "all LEDs together %.0f mA, the chip allows 400", c.all_led);
        CHECK(max_led <= ADPD4100_LED_MAX_MA + .01, "LED current %.1f mA", max_led);
        CHECK(c.light < .05 || (d.ppg_peak > .2f && d.ppg_peak < .85f), "skin %.2f: level %.2f", c.light, d.ppg_peak);
        CHECK(!sat && jump < .02, "skin %.2f: saturated %d, jump %.3f", c.light, sat, jump);
        printf("  skin %.2f uA/mA: LED settles at %.1f mA, %.0f%% of range\n", c.light, c.seen_led, 100 * d.ppg_peak);
    }
#ifdef LP0_SENSOR_E5
    fresh(); adpd4100_init(&d);
    CHECK(adpd4100_run(&d, ADPD4100_PPG_SPO2) == ADPD4100_NONE, "E5: no red and infrared, the colours' pins are not known");
#else
    /* blood oxygen: each slot lights its own colour, all three keep in step, the ratio comes through */
    for (int s = 0; s < 4; s++)
        for (int q = 0; q < 3; q++) {
            fresh();
            c.light = .05, c.red = (double[]){.05, .1, .4, 1.5}[s], c.ir = (double[]){.1, .05, .6, 1}[s];
            c.ac_red = (double[]){.004, .0052, .010}[q], c.ac_ir = .01;
            adpd4100_init(&d);
            adpd4100_run(&d, ADPD4100_PPG);
            for (int i = 0; i < 100; i++) nap(0, 40), adpd4100_poll(&d), adpd4100_ppg(&d, &g), adpd4100_agc(&d);
            CHECK(adpd4100_run(&d, ADPD4100_PPG_SPO2) == 0, "start");
            int n = 0, n3 = 0, moved = 0;
            float v[2], lo[2] = {1e12f, 1e12f}, hi[2] = {0, 0};
            uint8_t was[3] = {0};
            for (int i = 0; i < 25 * 35; i++) {
                nap(0, 40);
                CHECK(adpd4100_poll(&d) == 0, "poll");
                if (adpd4100_ppg(&d, &g)) continue;
                n++;
                int e = adpd4100_red_ir(&d, v);
                CHECK(e == 0 || i < 125, "red and infrared missing at %d", i);
                adpd4100_agc(&d);
                if (i < 125) { was[0] = d.led, was[1] = d.tone_led[0], was[2] = d.tone_led[1]; continue; }
                n3 += e == 0;
                moved += was[0] != d.led || was[1] != d.tone_led[0] || was[2] != d.tone_led[1];
                for (int k = 0; k < 2; k++) lo[k] = fminf(lo[k], v[k]), hi[k] = fmaxf(hi[k], v[k]);
            }
            CHECK(n > 860 && n3 > 740, "25 Hz of all three: %d green, %d complete", n, n3);
            CHECK(!moved, "the current changed during the reading");
            for (int a = 0; a < 3; a++)
                for (int b = 0; b < 3; b++)
                    CHECK((c.ma_slot[a][b] > 0) == (a == b), "slot %d, colour %d: %.1f mA", a, b, c.ma_slot[a][b]);
            CHECK(c.ma_slot[1][1] <= ADPD4100_LED_MAX_MA + .01 && c.ma_slot[2][2] <= ADPD4100_LED_MAX_MA + .01, "current cap");
            CHECK(d.tone_peak[0] > .15f && d.tone_peak[0] < .9f && d.tone_peak[1] > .15f && d.tone_peak[1] < .9f, "levels %.2f %.2f", d.tone_peak[0], d.tone_peak[1]);
            double r = (hi[0] - lo[0]) / (hi[0] + lo[0]) / ((hi[1] - lo[1]) / (hi[1] + lo[1]));
            CHECK(fabs(r - c.ac_red / c.ac_ir) < .03, "ratio %.3f, true %.3f", r, c.ac_red / c.ac_ir);
            adpd4100_run(&d, ADPD4100_PPG);
            memset(c.ma_slot, 0, sizeof c.ma_slot);
            nap(0, 400);
            CHECK(!c.ma_slot[1][1] && !c.ma_slot[2][2] && c.ma_slot[0][0] > 0 && c.other == 0, "red and infrared must be off again");
            CHECK(!c.late_writes, "settings changed while running");
        }
    printf("  blood oxygen: red, infrared and green each in its own time slot, ratio within 0.03\n");
#endif
    /* finding the integrator start on the bench */
    fresh();
    adpd4100_init(&d);
    int k = adpd4100_tune(&d);
    CHECK(abs(k - (int)lround(16.9 * 32)) <= 1, "integrator start %d", k);
    CHECK(d.integ == k && c.r[0x10B] == k, "the result must be in use");
    /* touch detection */
    fresh();
    adpd4100_init(&d);
    adpd4100_run(&d, ADPD4100_PPG);
    CHECK(adpd4100_contact(&d) < 0, "must say 'cannot tell' before it has learned what open looks like");
    c.touched[0] = c.touched[1] = true;
    CHECK(adpd4100_learn_open(&d) == 0, "learn with a hand on it");
    c.touched[0] = c.touched[1] = false;
    CHECK(adpd4100_learn_open(&d) == 0 && d.mode == ADPD4100_PPG, "learn open");
    for (int m = 0; m < 4; m++) {
        c.touched[0] = m & 1, c.touched[1] = m >> 1;
        CHECK(adpd4100_contact(&d) == (m == 3), "touch pattern %d", m);
    }
    /* recording: rate, size, and electrodes that sit far apart in voltage */
    for (int dc = -400; dc <= 400; dc += 50)
        for (int amp = 0; amp <= 2000; amp += 500) {
            c.uv = amp;
            c.dc = dc * 1e-3;
            c.touched[0] = true, c.touched[1] = false;
            adpd4100_run(&d, ADPD4100_PPG);
            adpd4100_run(&d, ADPD4100_PPG_ECG);
            int n = 0, lo = 0, hi = 0, light = 0;
            for (int i = 0; i < 25 * 20; i++) {
                nap(0, 40);
                adpd4100_poll(&d);
                if (i == 100) c.touched[1] = true; /* the finger lands */
                if (i == 90) CHECK(adpd4100_contact(&d) == 0, "no finger yet");
                if (i == 108) CHECK(adpd4100_contact(&d) == 1, "finger seen within 0.3 s");
                if (i == 400) c.touched[1] = false;
                if (i == 409) CHECK(adpd4100_contact(&d) == 0, "lift seen within 0.35 s");
                light += adpd4100_ppg(&d, &g) == 0;
                int got = adpd4100_ecg_uv(&d, uv, 128);
                n += got;
                for (int j = 0; j < got && i > 150 && i < 390; j++) {
                    lo = uv[j] < lo ? uv[j] : lo;
                    hi = uv[j] > hi ? uv[j] : hi;
                }
            }
            CHECK(d.ecg_high == (abs(dc) >= 50), "%d mV apart: coarse setting %d", dc, d.ecg_high);
            CHECK(abs(n - 250 * 20) < 170, "250 Hz expected, got %d in 20 s", n);
            CHECK(light >= 490 && light <= 501, "light keeps running, got %d", light);
            CHECK(fabs((hi - lo) / 2. - amp) <= (d.ecg_high ? 32 : 10) + .03 * amp, "%d mV apart, %d uV read as %.1f", dc, amp, (hi - lo) / 2.);
        }
    /* buffer overflow is reported and recovered */
    nap(0, 3000);
    CHECK(adpd4100_poll(&d) == ADPD4100_LOST, "overflow reported");
    nap(0, 40);
    CHECK(adpd4100_poll(&d) == 0, "running again");
    adpd4100_run(&d, ADPD4100_PPG);
    CHECK(c.r[0x10] == 1 && c.r[0x103] == 0x5002, "ECG part must be off");
    adpd4100_run(&d, ADPD4100_STOP);
    nap(0, 500);
    CHECK(!(c.r[0x10] & 1), "stopped");
    /* off the wrist the light rests, and comes back */
    CHECK(adpd4100_run(&d, ADPD4100_PPG) == 0 && (c.r[0x10] & 1), "started again");
    int back = 0;
    for (int i = 0; i < 50; i++) {
        nap(0, 40);
        CHECK(adpd4100_poll(&d) == 0, "reads after the rest");
        back += adpd4100_ppg(&d, &g) == 0;
    }
    CHECK(back >= 48 && back <= 51, "25 light samples a second after the rest, got %d in 2 s", back);
    adpd4100_run(&d, ADPD4100_STOP);
    nap(0, 200);
    CHECK(adpd4100_contact(&d) >= 0 && !(c.r[0x10] & 1), "the touch test works from rest and leaves it resting");
    CHECK(!c.bad_frames && !c.late_writes, "%d bad frames, %d settings changed while running", c.bad_frames, c.late_writes);
    printf("%d checks, %d failed\n", all, bad);
    return bad != 0;
}
