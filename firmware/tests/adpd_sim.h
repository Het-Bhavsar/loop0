/* A stand-in for the ADPD4100 at the level of its registers, built from the public datasheet (Rev 0). It proves the driver's logic,
 * not the chip: a shared misreading would not show. The file that includes it brings its own CHECK. */
#pragma once
#include "../drivers/adpd4100.h"
#include <math.h>
#include <string.h>
#define REGS 0x278
typedef struct {
    uint16_t r[REGS];
    uint8_t fifo[512];
    int n, over;
    double t, next;       /* seconds: now, next round of time slots */
    long round;
    double lf, hf;        /* real clock speeds of this part */
    double stamp;
    double ma_slot[3][3], red, ir, ac_red, ac_ir; /* green, red, infrared mA seen in each slot; answer of the skin */
    double light, uv, freq, dc, seen_led, zero_at, green[3], other, all_led;
    bool touched[2];
    int bus_dead, stuck, no_pulse, resets, bad_frames, late_writes;
    uint32_t sig[12][2];
    double (*pulse_wave)(double), (*heart_wave)(double); /* a body instead of plain sine waves: blood in the skin 0 to 1, ECG in uV */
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
    double pair_v = (c.dc + (c.heart_wave ? c.heart_wave(c.t) : c.uv * sin(2 * M_PI * c.freq * c.t)) * 1e-6);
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
                double red = 0, ir = 0, beat = c.pulse_wave ? -c.pulse_wave(c.t) : sin(2 * M_PI * 1.2 * c.t);
#ifndef LP0_SENSOR_E5
                red = ma[3][0], ir = ma[1][0];
#endif
                if (s < 3) c.ma_slot[s][0] = c.seen_led, c.ma_slot[s][1] = red, c.ma_slot[s][2] = ir;
                x[ch] = (a * c.light * (1 + .01 * beat) + red * c.red * (1 + c.ac_red * beat) + ir * c.ir * (1 + c.ac_ir * beat)) / 2 * 1000 / (1.02 * 100 / gain) * (q[9] >> 8) / 2 * us * fit;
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
static void trigger(void) { /* a high pulse on GPIO2 */
    if (!c.no_pulse && c.r[0x0C] & 0x8000 && (c.r[0x22] >> 6 & 7) == 1 && (c.r[0x26] >> 4 & 3) == 2 && c.r[0x0B] & 0x400) {
        uint32_t k = (uint32_t)((c.t - c.stamp) * c.lf);
        c.stamp = c.t;
        c.r[0x11] = k, c.r[0x12] = k >> 16, c.r[0x0C] &= 0x7FFF;
    }
}
static void power_on(void) { /* a new chip on typical skin */
    memset(&c, 0, sizeof c);
    c.light = .05;
    c.freq = 10;
    c.lf = 1e6;
    c.hf = 32e6;
    c.zero_at = 16.9;
    power_up();
}
