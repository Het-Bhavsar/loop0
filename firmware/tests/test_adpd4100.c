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
#define REGS 0x278
typedef struct {
    uint16_t r[REGS];
    uint8_t fifo[512];
    int n, over;
    double t, next;       /* seconds: now, next round of time slots */
    long round;
    double lf, hf;        /* real clock speeds of this part */
    double stamp;
    double light, uv, freq, dc, seen_led, zero_at, green[3], other, all_led;
    bool touched[2];
    int bus_dead, stuck, no_pulse, resets, bad_frames, late_writes;
    uint32_t sig[12][2];
} chip_t;
static chip_t c;
static void power_up(void) { /* reset values that the driver relies on */
    memset(c.r, 0, sizeof c.r);
    c.r[0x07] = 0x8FFF;
    c.r[0x08] = 0x02C2;
    c.r[0x09] = 0x80;
    c.r[0x0B] = 0x02B2;
    c.r[0x0C] = 0x12;
    c.r[0x0D] = 0x2710;
    c.n = c.over = 0;
    c.next = 1e9;
}
static double trim32(void) { return c.hf * (0.80 + 0.40 * c.r[0x09] / 255); }
static double conv(double x) { x += 8192; return x < 0 ? 0 : x > 16383 ? 16383 : floor(x); } /* one 14-bit conversion */
static const double GAIN[8] = {200, 100, 50, 25, 12.5, 0, 0, 0};
static void slot(int s) {
    uint16_t *q = c.r + 0x100 + 0x20 * s, *g = c.r;
    int every = (q[0x12] >> 4 & 0x7F) + 1;
    if (q[0] & 0x8000 && (c.round + 1) % every)
        return;
    int pulses = (q[7] >> 8) * (q[7] & 0xFF);
    double pos[2] = {0}, neg[2] = {0}, us = 32e6 / trim32(); /* a slow clock stretches every microsecond */
    double pair_v = (c.dc + c.uv * 1e-6 * sin(2 * M_PI * c.freq * c.t));
    for (int p = 0; p < pulses; p++) {
        int k = p % 4;
        double x[2] = {0, 0};
        for (int ch = 0; ch < 2; ch++) {
            double gain = GAIN[q[4] >> (3 * ch) & 7];
            if (q[2] == 0x0007 && ch == 0 && (g[0x21] & 1) && !(g[0x20] & 15) && (q[1] & 0x1FF) == 0xE6 && !(q[1] >> 12) &&
                !(q[3] & 0x7000) && (q[8] >> 12) == 1) { /* p.44: the pair empties its 470 pF */
                double rin = (q[0] >> 10 & 3) ? 6500 : 500, f = 1 - exp(-(q[12] >> 8) * us * 1e-6 / (2 * rin * 470e-12));
                x[ch] = pair_v * f * 470e-12 / (0.92e-15 * 200 / gain);
                pair_v *= 1 - f;
            } else if (q[2] == 0x5500 && q[3] == 0x5002 && (q[1] & 0x1FF) == 0xDA && (g[0x20] >> 8) == 0x22) {
                /* four drivers, each with an output A and an output B. What sits on which output is copied from the board's net list */
                double ma[4][2] = {{0}}, a = 0;
                for (int k2 = 0; k2 < 4; k2++) {
                    int f = q[5 + k2 / 2] >> (k2 % 2 * 8) & 0xFF;
                    ma[k2][f >> 7] = (f & 0x7F) * 200 / 127.;
                }
#ifdef LP0_SENSOR_E5
                double gr[3] = {ma[0][0], ma[1][0], 0}, no = ma[0][1] + ma[1][1] + ma[2][0] + ma[2][1] + ma[3][0] + ma[3][1];
#else
                double gr[3] = {ma[0][0], ma[2][0], ma[3][1]}, no = ma[0][1] + ma[1][0] + ma[1][1] + ma[2][1] + ma[3][0];
#endif
                c.other = no, c.all_led = no;
                for (int k2 = 0; k2 < 3; k2++) c.green[k2] = gr[k2], c.all_led += gr[k2], a += gr[k2];
                double at = (q[11] >> 5 & 0xFF) + (q[11] & 31) / 32., fit = fmax(0, 1 - fabs(at - c.zero_at) / 3);
                c.seen_led = fmax(gr[0], fmax(gr[1], gr[2]));
                x[ch] = a * c.light / 2 * (1 + .01 * sin(2 * M_PI * 1.2 * c.t)) * 1000 / (1.02 * 100 / gain) * (q[9] >> 8) / 2 * us * fit;
            } else if (q[2] == 0x0050 && q[3] == 0x5A45 && !(g[0x20] >> 4 & 15)) {
                x[ch] = c.touched[ch] ? 420 : 12;
            }
            bool rev = q[13] >> k & 1, sub = q[13] >> (4 + k) & 1;
            *(sub ? &neg[ch] : &pos[ch]) += conv(rev ? -x[ch] : x[ch]);
        }
    }
    for (int ch = 0; ch < (q[0] & 0x4000 ? 2 : 1); ch++) {
        uint32_t v = pos[ch] > neg[ch] ? (uint32_t)(pos[ch] - neg[ch]) : 0;
        c.sig[s][ch] = v;
        if (!(g[0x2E] >> s & 1)) {
            g[0x30 + 8 * s + 2 * ch] = v & 0xFFFF;
            g[0x31 + 8 * s + 2 * ch] = v >> 16;
        }
        int size = q[16] & 7;
        if (size) {
            CHECK(size == 3, "the model knows 3-byte samples only");
            if (c.n > 512 - size) { c.over = 1; continue; }
            c.fifo[c.n++] = v >> 8, c.fifo[c.n++] = v, c.fifo[c.n++] = v >> 16;
        }
    }
    g[0x01] |= 1 << s;
}
static void advance(double dt) {
    double end = c.t + dt;
    while (c.next <= end) {
        c.t = c.next;
        CHECK((c.r[0x0F] & 6) == 6, "the 1 MHz clock must be on");
        for (int s = 0; s <= (c.r[0x10] >> 8 & 15); s++)
            slot(s);
        c.round++;
        c.next += ((uint32_t)c.r[0x0E] << 16 | c.r[0x0D]) / c.lf;
    }
    c.t = end;
}
static int xfer(void *x, const uint8_t *tx, uint8_t *rx, size_t n) {
    (void)x;
    if (c.bus_dead)
        return -1;
    advance(n * 8 / 4e6);
    memset(rx, 0, n);
    unsigned a = tx[0] << 7 | tx[1] >> 1;
    if (a >= REGS || n < 3 || (n & 1 && a != 0x2F)) {
        c.bad_frames++;
        return 0;
    }
    if (!(tx[1] & 1)) {
        for (size_t i = 2; i < n; i++) {
            if (a == 0x2F) { /* p.26: the buffer address does not move on */
                rx[i] = c.n ? c.fifo[0] : 0xFF;
                if (c.n) memmove(c.fifo, c.fifo + 1, --c.n);
                continue;
            }
            unsigned reg = a + (i - 2) / 2;
            uint16_t v = reg == 0 ? c.over << 13 | c.n : c.r[reg];
            if (reg >= 0x30 && reg < 0x90)
                c.r[0x01] &= ~(1 << (reg - 0x30) / 8); /* reading the data clears its flag */
            rx[i] = i & 1 ? v & 0xFF : v >> 8;
        }
        return 0;
    }
    uint16_t v = tx[2] << 8 | tx[3];
    if (n != 4) { c.bad_frames++; return 0; }
    if (c.stuck)
        return 0;
    bool live = a == 0x00 || a == 0x01 || a == 0x10 || a == 0x2E;
    if ((c.r[0x10] & 1) && !live)
        c.late_writes++; /* p.24: settings may not change while it runs */
    if (a == 0x0F && v & 0x8000) {
        power_up();
        c.resets++;
    } else if (a == 0x00) {
        if (v & 0x8000) c.n = c.over = 0;
    } else if (a == 0x01) {
        c.r[1] &= ~v;
    } else if (a == 0x0A) {
        c.r[a] = v & 0x8000 && c.r[0x0B] & 0x400 ? (uint16_t)(trim32() / c.lf * 128) : v;
    } else if (a == 0x10) {
        if (v & 1 && !(c.r[a] & 1)) c.next = c.t + 200e-6, c.round = 0;
        if (!(v & 1)) c.next = 1e9;
        c.r[a] = v;
    } else
        c.r[a] = v;
    return 0;
}
static void nap(void *x, int ms) { (void)x; advance(ms * 1e-3); }
static uint32_t pulse(void *x) {
    (void)x;
    advance(3e-6);
    if (!c.no_pulse && c.r[0x0C] & 0x8000 && (c.r[0x22] >> 6 & 7) == 1 && (c.r[0x26] >> 4 & 3) == 2 && c.r[0x0B] & 0x400) {
        uint32_t k = (uint32_t)((c.t - c.stamp) * c.lf);
        c.stamp = c.t;
        c.r[0x11] = k, c.r[0x12] = k >> 16, c.r[0x0C] &= 0x7FFF;
    }
    return (uint32_t)llround(c.t * 1e6);
}
static adpd4100_t d;
static void fresh(void) {
    memset(&c, 0, sizeof c);
    c.light = .05;
    c.freq = 10;
    c.lf = 1e6;
    c.hf = 32e6;
    c.zero_at = 16.9;
    power_up();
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
    CHECK(!c.bad_frames && !c.late_writes, "%d bad frames, %d settings changed while running", c.bad_frames, c.late_writes);
    printf("%d checks, %d failed\n", all, bad);
    return bad != 0;
}
