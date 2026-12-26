/* Desktop stand-in for the band: the real firmware core with made-up signals.
 * Frames go over stdin/stdout, each with a 2-byte little-endian length in front. Runs `speed` times real
 * time. band_sim speed charging frame_on_skin [now_unix_s days minutes_east]: with the last three the log holds that many
 * days up to now, with nights at local time, a run on some evenings and small changes from day to day.
 * LOOP0_NIGHT=1: the last night is not written but measured: made-up motion (25 Hz) and pulse go through the band's own
 * motion, sleep and minute code. LOOP0_NIGHT=file: the same with a recording, 4 floats a sample (x, y, z in g, bpm or 0),
 * and the log holds only that night. */
#include "sim.h"
#include "night_sim.h"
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
static bool red_on;
static int spo2(lp0_dev_t *d, bool on) {
    (void)d;
    red_on = on;
    return 0;
}
static uint32_t base = 1766361600;
static uint32_t now_s;
static void tset(lp0_dev_t *d, uint32_t u, int16_t z) {
    (void)d;
    (void)z;
    base = u - now_s;
}
/* one made-up minute: m is the local minute of the day, day counts up */
static lp0_log_record_t minute_of(uint32_t t, int day, int m) {
    float shift = 4.0f * sinf(day * 1.7f), a = sinf((m - 1380 + (m < 700 ? 1440 : 0)) * 6.2832f / 960);
    bool night = m >= 1386 + (day * 13) % 25 || m < 395 + (day * 7) % 22, up = m >= 150 && m < 153 + day % 5;
    int run = m - 1085;
    bool runs = day % 3 == 1 && run >= 0 && run < 34, walk = (m > 505 && m < 530) || (m > 1050 && m < 1072);
    float hr = night ? 55 + shift - 5 * a + (up ? 9 : 0) : 74 + shift * 0.5f + 6 * sinf(m * 0.021f) + (walk ? 24 : 0);
    if (runs)
        hr = 118 + 34 * sinf((run + 4) * 3.1416f / 42);
    return (lp0_log_record_t){.time = t,
                              .hr_x10 = (uint16_t)(10 * hr + 12 * gauss()),
                              .rmssd_ms = (uint16_t)(runs || walk ? 0 : (night ? 49 - 1.6f * shift + 6 * a : 34) + 4 * gauss()),
                              .temp_c100 = (int16_t)(night ? 3345 + 25 * a + 6 * sinf(day * 2.3f) : 3240 + 40 * sinf(m * 0.01f)),
                              .steps = (uint16_t)(runs ? 158 : walk ? 104 : night ? (up ? 12 : 0) : (m % 9 == 0) * 14),
                              .confidence = (uint8_t)(runs ? 62 : 90),
                              .flags = (uint8_t)(LP0_FLAG_WORN | LP0_FLAG_SIMULATED | (night && !up ? LP0_FLAG_ASLEEP : 0) | (runs || walk || (night && up) ? LP0_FLAG_MOVING : 0))};
}
/* one minute through the code of the band, the same steps as in app/src/main.c */
static bool night_minute(FILE *f, int from, lp0_log_record_t *r) {
    static lp0_motion_t mo;
    static lp0_sleep_t sl;
    static lp0_minute_t mi;
    if (!from)
        lp0_sleep_reset(&sl);
    float g[4] = {0};
    for (int i = 0; i < 1500; i++) {
        if (!f)
            night_sample(from * 1500 + i, g);
        else if (fread(g, sizeof *g, 4, f) != 4)
            return false;
        lp0_motion_push(&mo, g[0], g[1], g[2]);
        lp0_sleep_push(&sl, g, g[3] > 0);
        if (i % 25 == 24)
            lp0_minute_push(&mi, (uint16_t)(10 * g[3] + 0.5f));
    }
    if (!isfinite(mo.activity))
        abort(); /* a recording or a made-up night with broken numbers */
    r->hr_x10 = lp0_minute_take(&mi);
    r->flags = (uint8_t)((r->hr_x10 ? LP0_FLAG_WORN : 0) | LP0_FLAG_SIMULATED | (mo.activity > LP0_MOVING ? LP0_FLAG_MOVING : 0) | (sl.asleep ? LP0_FLAG_ASLEEP : 0));
    return true;
}
int main(int c, char **v) {
    int speed = c > 1 ? atoi(v[1]) : 1;
    bool charging = c > 2 && atoi(v[2]);
    skin = c > 3 && atoi(v[3]);
    memset(fl, 0xFF, FSIZE);
    lp0_log_t l;
    lp0_log_open(&l, &FLASH);
    int days = c > 5 ? atoi(v[5]) : 0;
    if (c > 4)
        base = (uint32_t)strtoul(v[4], NULL, 10) / 60 * 60;
    int east = c > 6 ? atoi(v[6]) : 0;
    const char *night = getenv("LOOP0_NIGHT");
    if (night && strcmp(night, "1")) {
        FILE *f = fopen(night, "rb");
        if (!f)
            return 2;
        fseek(f, 0, SEEK_END);
        int n = (int)(ftell(f) / (1500 * 16));
        rewind(f);
        lp0_log_record_t r = {.rmssd_ms = 50, .temp_c100 = 3350, .confidence = 90};
        for (int i = 0; i < n && night_minute(f, i, &r); i++) {
            r.time = base - (uint32_t)(n - i) * 60;
            lp0_log_add(&l, &r);
        }
        fclose(f);
        days = 0;
    }
    /* from 22:50 local time, the last one that is over */
    uint32_t bed = base + (uint32_t)(east * 60);
    bed = (bed - NIGHT_MIN * 60 - 1370 * 60) / 86400 * 86400 + 1370 * 60 - (uint32_t)(east * 60);
    for (int i = 0; i < days * 1440; i++) {
        uint32_t t = base - (uint32_t)(days * 1440 - i) * 60, here = t + (uint32_t)(east * 60);
        lp0_log_record_t r = minute_of(t, (int)(here / 86400 % 1000), (int)(here / 60 % 1440));
        if (night && t >= bed && t < bed + NIGHT_MIN * 60)
            night_minute(NULL, (int)(t - bed) / 60, &r);
        lp0_log_add(&l, &r);
    }
    for (int i = 0; i < 1440 && !days && !night; i++) {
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
        .send = put, .haptic = ok1, .light = ok2, .battery = ok3, .contact = touch, .ecg = ecg, .spo2 = spo2, .set_time = tset, .log = &l, .safety = &s};
    static lp0_raw_t raw;
    nd_new();
    nd_factory(0);
    if (mt29f_init(&chip))
        return 1;
    lp0_raw_open(&raw, &NAND);
    raw.epoch = base;
    d.raw = &raw;
    d.frame_max = getenv("LOOP0_FRAME_MAX") ? (uint16_t)atoi(getenv("LOOP0_FRAME_MAX")) : 0;
    d.info.battery_pct = 82;
    d.info.fw_minor = 12;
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
        heart(&h, 0.04, 62, 35);
        float wave = ppg_wave(SINCE(h, 62)), raw_ = 200000 - 1500 * wave + 60 * gauss();
        float tri[3] = {raw_, 150000 * (1 - 0.0052f * wave) + 40 * gauss(), 180000 * (1 - 0.0100f * wave) + 40 * gauss()}; /* ratio 0.52 */
        static lp0_spo2_t ox;
        if (red_on && !charging)
            lp0_raw_red_ir(&raw, d.now_ms, (uint32_t)tri[1], (uint32_t)tri[2]);
        lp0_spo2_tick(&d, &ox, red_on ? tri : NULL, true, p.conf);
        float az = 1 + 0.01f * gauss();
        lp0_motion_push(&m, 0, 0, az);
        if (!charging) {
            lp0_raw_ppg(&raw, d.now_ms, (uint32_t)raw_);
            lp0_raw_acc(&raw, d.now_ms, 0, 0, az);
        }
        static bool was_live, was_red;
        if ((was_live && !live) || (was_red && !red_on))
            lp0_raw_flush(&raw);
        was_live = live;
        was_red = red_on;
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
