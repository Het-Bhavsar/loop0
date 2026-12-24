/* Desktop stand-in for the band: the real firmware core with made-up signals.
 * Frames go over stdin/stdout, each with a 2-byte little-endian length in front. Runs `speed` times real
 * time. */
#include "sim.h"
#include "nand_sim.h"
#include "lp0_health.h"
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>
static void put(lp0_dev_t *d, const uint8_t *f, size_t n) {
    (void)d;
    uint8_t h[2] = {(uint8_t)n, (uint8_t)(n >> 8)};
    if (write(1, h, 2) != 2 || write(1, f, n) != (ssize_t)n)
        exit(0);
}
static int ok1(lp0_dev_t *d, uint8_t e) {
    (void)d;
    (void)e;
    return 0;
}
static int ok3(lp0_dev_t *d) {
    (void)d;
    return 0;
}
static bool skin; /* the frame already touches the wrist */
static uint32_t ecg_t0;
static bool ecg_run;
static int touch(lp0_dev_t *d) {
    return skin || (ecg_run && d->now_ms - ecg_t0 > 1000);
}
static int ok2(lp0_dev_t *d, const uint8_t v[4], uint16_t m) {
    (void)d;
    (void)v;
    (void)m;
    return 0;
}
static int ecg(lp0_dev_t *d, bool on) {
    ecg_run = on;
    ecg_t0 = d->now_ms;
    return 0;
}
static uint32_t base = 1766361600;
static uint32_t now_s;
static void tset(lp0_dev_t *d, uint32_t u, int16_t z) {
    (void)d;
    (void)z;
    base = u - now_s;
}
int main(int c, char **v) {
    int speed = c > 1 ? atoi(v[1]) : 1;
    bool charging = c > 2 && atoi(v[2]);
    skin = c > 3 && atoi(v[3]);
    memset(fl, 0xFF, FSIZE);
    lp0_log_t l;
    lp0_log_open(&l, &FLASH);
    for (int i = 0; i < 1440; i++) {
        float a = sinf(i * 6.2832f / 1440);
        lp0_log_record_t r = {.time = base - (1440 - i) * 60,
                              .hr_x10 = (uint16_t)(640 - 120 * a + 25 * gauss()),
                              .rmssd_ms = (uint16_t)(48 + 18 * a + 5 * gauss()),
                              .temp_c100 = (int16_t)(3340 + 60 * a),
                              .steps = (uint16_t)(a < 0 ? 20 : 0),
                              .confidence = 90,
                              /* one night: 462 minutes asleep, up once for 12 minutes */
                              .flags = LP0_FLAG_WORN | LP0_FLAG_SIMULATED |
                                       (i >= 125 && i < 599 && !(i >= 300 && i < 312) ? LP0_FLAG_ASLEEP : 0)};
        lp0_log_add(&l, &r);
    }
    lp0_safety_t s = {.charging = charging};
    lp0_dev_t d = {
        .send = put, .haptic = ok1, .light = ok2, .battery = ok3, .contact = touch, .ecg = ecg, .set_time = tset, .log = &l, .safety = &s};
    static lp0_raw_t raw;
    nd_new();
    nd_factory(0);
    if (mt29f_init(&chip))
        return 1;
    lp0_raw_open(&raw, &NAND);
    raw.epoch = base;
    d.raw = &raw;
    d.info.battery_pct = 82;
    d.info.fw_minor = 6;
    d.info.flags = LP0_FLAG_SIMULATED | (charging ? LP0_FLAG_CHARGING : 0);
    lp0_ppg_t p;
    lp0_ppg_init(&p);
    lp0_motion_t m = {0};
    static lp0_hrv_t hv;
    heart_t h = {0}, he = {0};
    uint8_t in[600];
    size_t n = 0;
    uint32_t k = 0;
    int16_t eb[32];
    int en = 0, ecg_due = 0;
    for (;;) {
        struct pollfd q = {0, POLLIN, 0};
        int to = 40 / speed;
        if (poll(&q, 1, to) > 0) {
            ssize_t g = read(0, in + n, sizeof in - n);
            if (g <= 0)
                return 0;
            n += g;
            while (n >= 2 && n >= 2u + (in[0] | in[1] << 8)) {
                size_t z = in[0] | in[1] << 8;
                lp0_receive(&d, in + 2, z);
                memmove(in, in + 2 + z, n - 2 - z);
                n -= 2 + z;
            }
        }
        k++;
        d.now_ms = k * 40;
        now_s = k / 25;
        d.info.uptime_s = now_s;
        d.unix_s = base + now_s;
        lp0_alarm_tick(&d);
        lp0_safety_tick(&s, d.now_ms, charging);
        bool live = lp0_ecg_tick(&d);
        lp0_log_pump(&d, 8);
        lp0_log_tick(&l);
        lp0_raw_tick(&raw);
        lp0_raw_pump(&d, 8);
        raw.epoch = base;
        float raw_ = 200000 - 1500 * ppg_wave((heart(&h, 0.04, 62, 35), SINCE(h, 62))) + 60 * gauss();
        float az = 1 + 0.01f * gauss();
        lp0_motion_push(&m, 0, 0, az);
        if (!charging) {
            lp0_raw_ppg(&raw, d.now_ms, (uint32_t)raw_);
            lp0_raw_acc(&raw, d.now_ms, 0, 0, az);
        }
        static bool was_live;
        if (was_live && !live)
            lp0_raw_flush(&raw);
        was_live = live;
        if (d.stream & LP0_STREAM_PPG) {
            uint32_t z = (uint32_t)raw_;
            uint8_t b[8] = {(uint8_t)d.now_ms,
                            (uint8_t)(d.now_ms >> 8),
                            (uint8_t)(d.now_ms >> 16),
                            (uint8_t)(d.now_ms >> 24),
                            (uint8_t)z,
                            (uint8_t)(z >> 8),
                            (uint8_t)(z >> 16),
                            (uint8_t)(z >> 24)};
            lp0_event(&d, LP0_EVT_PPG, b, 8);
        }
        bool sec = lp0_ppg_push(&p, raw_);
        if (lp0_hrv_push(&hv, raw_, true, p.conf > 0.45f ? p.hr : 0) && (d.stream & LP0_STREAM_VITALS)) {
            lp0_hrv_event_t q = {base + now_s, (uint16_t)(hv.hr * 10), (uint16_t)(hv.rmssd * 10), (uint16_t)(hv.sdnn * 10),
                                 (uint8_t)hv.pnn50, hv.beats, hv.good_pct};
            uint8_t b[LP0_HRV_EVENT_SIZE];
            lp0_hrv_event_pack(&q, b);
            lp0_event(&d, LP0_EVT_HRV, b, sizeof b);
        }
        if (sec && (d.stream & LP0_STREAM_VITALS)) {
            lp0_vitals_t x = {.time = base + now_s,
                              .hr_x10 = (uint16_t)(p.hr * 10),
                              .rmssd_ms = (uint16_t)hv.rmssd,
                              .temp_c100 = 3352,
                              .steps = m.steps,
                              .confidence = (uint8_t)(p.conf * 100),
                              .battery_pct = 82,
                              .flags = d.info.flags | LP0_FLAG_WORN};
            uint8_t b[LP0_VITALS_SIZE];
            lp0_vitals_pack(&x, b);
            lp0_event(&d, LP0_EVT_VITALS, b, sizeof b);
        }
        if (live)
            ecg_due += LP0_ECG_HZ;
        else
            en = ecg_due = 0;
        if (live)
            for (; ecg_due >= LP0_PPG_HZ; ecg_due -= LP0_PPG_HZ) {
                heart(&he, 1.0 / LP0_ECG_HZ, 62, 25);
                eb[en++] =
                    (int16_t)(1000 * (ecg_wave((float)(he.t - he.beat), 60.0f / 62) + 0.01f * gauss()));
                if (en == 32) {
                    lp0_event(&d, LP0_EVT_ECG, (uint8_t *)eb, 64);
                    lp0_raw_ecg(&raw, d.now_ms, eb, 32);
                    en = 0;
                }
            }
    }
}
