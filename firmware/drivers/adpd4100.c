#include "adpd4100.h"
#include <math.h>
#include <string.h>
enum { FIFO_STATUS = 0x00, INT_DATA = 0x01, CHIP_ID = 0x08, OSC32M, OSC32M_CAL, OSC1M, OSC32K, TS_FREQ, TS_FREQH, SYS_CTL,
       OPMODE, STAMP_L, INPUT_SLEEP = 0x20, INPUT_CFG, GPIO_CFG, GPIO_EXT = 0x26, DATA_HOLD = 0x2E, FIFO_DATA, SIGNAL_A,
       /* time slot A; the others follow every 0x20 */
       TS_CTRL = 0x100, TS_PATH, INPUTS, CATHODE, AFE_TRIM, LED_12, LED_34, COUNTS, PERIOD, LED_PULSE, INTEG_SETUP, INTEG_OS,
       MOD_PULSE, PATTERN, ADC_OFF1, ADC_OFF2, DATA_FORMAT, LIT_FORMAT, DECIMATE };
#define SLOT(n) ((n) * 0x20)
#define B_SIDE 0x80 /* LED_DRIVESIDE: output B of a driver instead of A */
#define EVERY10 (0x8000)       /* TS_CTRL: run once every DECIMATE + 1 rounds */
#define BY10 ((250 / 25 - 1) << 4)
typedef struct {
    uint16_t reg, val;
} rv_t;
static const rv_t common[] = {
    {SYS_CTL, 0x0006},     /* the chip's own 1 MHz clock */
    {INPUT_SLEEP, 0x2200}, /* p.71: photodiodes shorted between samples, electrodes left floating */
    {INPUT_CFG, 0x0001},   /* IN1 and IN2 form one pair */
};
static const rv_t ppg[] = { /* p.28-31 */
    {TS_PATH, 0x40DA},     /* 8 us settling, then the full signal path */
    {INPUTS, 0x5500},      /* PD1 + PD3 to channel 1, PD2 + PD4 to channel 2 */
    {CATHODE, 0x5002},     /* 215 mV of reverse bias. VC2 stays put so that nothing reaches the skin */
    {AFE_TRIM, 0x03C9},    /* 100 k in both channels, 1.265 V */
    {LED_34, 0x0000},      /* set in light() */
    {COUNTS, 0x0100 | ADPD4100_PULSES},
    {PERIOD, 0x0000},
    {LED_PULSE, 0x0210},   /* 2 us of light */
    {INTEG_SETUP, 0x0003}, /* 3 us of integration */
    {PATTERN, 0x00AA},     /* integrator chopping: removes the converter's offset */
    {ADC_OFF1, 0}, {ADC_OFF2, 0},
    {DATA_FORMAT, 0x0000}, /* read from its registers, not the buffer */
    {LIT_FORMAT, 0x0000},
};
static const rv_t ecg[] = { /* p.46, time slot A. Lines that differ for a large offset are set in run() */
    {TS_PATH, 0x00E6}, {INPUTS, 0x0007}, {CATHODE, 0}, {LED_12, 0}, {LED_34, 0}, {PERIOD, 0x1000}, {INTEG_SETUP, 0x0203},
    {INTEG_OS, 0x01A0}, {MOD_PULSE, 0x0210}, {PATTERN, 0}, {ADC_OFF1, 0}, {ADC_OFF2, 0}, {DATA_FORMAT, 0x0003},
    {LIT_FORMAT, 0}, {DECIMATE, 0},
};
static const rv_t touch[] = { /* p.48, time slot B, three electrodes */
    {TS_CTRL, 0x4000 | EVERY10}, {TS_PATH, 0x40DA}, {INPUTS, 0x0050}, {CATHODE, 0x5A45}, {AFE_TRIM, 0xE212}, {LED_12, 0},
    {LED_34, 0}, {COUNTS, 0x0110}, {PERIOD, 0}, {INTEG_SETUP, 0x0003}, {INTEG_OS, 0x0216}, {MOD_PULSE, 0x0210}, {PATTERN, 0},
    {ADC_OFF1, 0}, {ADC_OFF2, 0}, {DATA_FORMAT, 0}, {LIT_FORMAT, 0}, {DECIMATE, BY10},
};
/* 0.92 fC per count at 200 k (p.45: 7.5 pC fills one conversion), 470 pF across the inputs */
#define UV_FINE (2 * 0.92f / 470 * 1000)
#define UV_COARSE (8 * 0.92f / 470 * 1000 / 0.98f) /* 12 pulses empty 98% of the capacitor */
#define N_FINE 2
#define N_COARSE 12
#define TOUCH_MIN 2000 /* counts above "open". Our estimate; measure it on dry skin */
int adpd4100_write(adpd4100_t *d, uint16_t reg, uint16_t v) { /* p.26 */
    uint8_t tx[4] = {reg >> 7, (uint8_t)(reg << 1 | 1), v >> 8, v & 0xFF}, rx[4];
    return d->bus.xfer(d->bus.ctx, tx, rx, 4) ? ADPD4100_BUS : 0;
}
static int read_n(adpd4100_t *d, uint16_t reg, uint8_t *v, int n) {
    uint8_t tx[50] = {reg >> 7, (uint8_t)(reg << 1)}, rx[50];
    if (n > 48 || d->bus.xfer(d->bus.ctx, tx, rx, n + 2))
        return ADPD4100_BUS;
    memcpy(v, rx + 2, n);
    return 0;
}
int adpd4100_read(adpd4100_t *d, uint16_t reg, uint16_t *v) {
    uint8_t b[2];
    int e = read_n(d, reg, b, 2);
    *v = e ? 0 : (uint16_t)(b[0] << 8 | b[1]);
    return e;
}
static int table(adpd4100_t *d, uint16_t base, const rv_t *t, size_t n) { /* write, then prove that it arrived */
    for (size_t i = 0; i < n; i++) {
        uint16_t v;
        if (adpd4100_write(d, base + t[i].reg, t[i].val) || adpd4100_read(d, base + t[i].reg, &v))
            return ADPD4100_BUS;
        if (v != t[i].val)
            return ADPD4100_NOT_SET;
    }
    return 0;
}
#define TABLE(d, base, t) table(d, base, t, sizeof(t) / sizeof *(t))
#define TRY(x)          \
    do {                \
        int e_ = (x);   \
        if (e_)         \
            return e_;  \
    } while (0)
static int clocks(adpd4100_t *d) { /* p.22. Untrimmed clocks would put a scale error on every heart rate */
    uint16_t lo, hi, v;
    d->osc_hz = 1e6f;
    d->osc32 = 0x80;
    if (!d->bus.pulse)
        return 0; /* nominal speed: the caller chose not to measure */
    TRY(adpd4100_write(d, OSC1M, 0x06B2));
    TRY(adpd4100_write(d, GPIO_CFG, 1 << 6)); /* GPIO2 is an input */
    TRY(adpd4100_write(d, GPIO_EXT, 2 << 4)); /* and it takes the time stamps */
    d->bus.sleep_ms(d->bus.ctx, 5);
    TRY(adpd4100_write(d, OSC32K, 0x8012));
    uint32_t a = d->bus.pulse(d->bus.ctx);
    d->bus.sleep_ms(d->bus.ctx, 1);
    TRY(adpd4100_read(d, OSC32K, &v));
    if (v & 0x8000)
        return ADPD4100_CLOCK; /* the pulse never arrived */
    TRY(adpd4100_write(d, OSC32K, 0x8012));
    d->bus.sleep_ms(d->bus.ctx, 500);
    uint32_t us = d->bus.pulse(d->bus.ctx) - a;
    d->bus.sleep_ms(d->bus.ctx, 1);
    TRY(adpd4100_read(d, STAMP_L, &lo));
    TRY(adpd4100_read(d, STAMP_L + 1, &hi));
    float hz = us ? ((uint32_t)hi << 16 | lo) * 1e6f / us : 0;
    if (hz < 0.8e6f || hz > 1.2e6f)
        return ADPD4100_CLOCK;
    d->osc_hz = hz;
    float best = 1e9f;
    for (int bit = 0x80, trim = 0; bit; bit >>= 1) { /* a higher trim runs faster: search for 32 MHz */
        TRY(adpd4100_write(d, OSC32M, trim | bit));
        TRY(adpd4100_write(d, OSC32M_CAL, 0x8000));
        v = 0x8000;
        for (int i = 0; i < 20 && v & 0x8000; i++) {
            d->bus.sleep_ms(d->bus.ctx, 1);
            TRY(adpd4100_read(d, OSC32M_CAL, &v));
        }
        if (v & 0x8000)
            return ADPD4100_CLOCK;
        float err = v / 128.0f * hz - 32e6f;
        if (fabsf(err) < best) {
            best = fabsf(err);
            d->osc32 = trim | bit;
        }
        if (err < 0)
            trim |= bit;
    }
    if (best > 3e6f)
        return ADPD4100_CLOCK;
    TRY(adpd4100_write(d, OSC32M, d->osc32));
    TRY(adpd4100_write(d, GPIO_CFG, 0));
    return adpd4100_write(d, OSC1M, 0x02B2); /* measuring circuit off again */
}
static int led_code(int c) {
    int cap = ADPD4100_LED_MAX_MA * 127 / 200;
    return c < 1 ? 1 : c > cap ? cap : c;
}
int adpd4100_init(adpd4100_t *d) {
    uint16_t id = 0;
    int e = ADPD4100_BUS;
    d->mode = ADPD4100_STOP;
    for (int i = 0; i < 10 && (id & 0xFF) != 0xC2; i++) {
        e = adpd4100_read(d, CHIP_ID, &id);
        d->bus.sleep_ms(d->bus.ctx, 5);
    }
    if (e || (id & 0xFF) != 0xC2)
        return e ? e : ADPD4100_WRONG_CHIP;
    TRY(adpd4100_write(d, SYS_CTL, 0x8000));
    d->bus.sleep_ms(d->bus.ctx, 5);
    TRY(TABLE(d, 0, common));
    d->led = led_code(6); /* about 10 mA */
    d->tone_led[0] = d->tone_led[1] = led_code(12);
    return clocks(d);
}
static int go(adpd4100_t *d, bool on) {
    uint16_t slots = d->mode == ADPD4100_PPG_ECG || d->mode == ADPD4100_PPG_SPO2 ? 0x0200 : 0; /* three time slots, or one */
    return adpd4100_write(d, OPMODE, slots | on);
}
static int light(adpd4100_t *d, uint16_t base) {
    d->led = led_code(d->led);
#ifdef LP0_SENSOR_E5
    return adpd4100_write(d, base + LED_12, (uint16_t)(d->led << 8 | d->led)); /* green 1 on LED1A, green 2 on LED2A */
#else
    TRY(adpd4100_write(d, base + LED_12, d->led));                                     /* green on LED1A. LED2A is infrared: stays off */
    return adpd4100_write(d, base + LED_34, (uint16_t)((B_SIDE | d->led) << 8 | d->led)); /* green on LED3A and LED4B. LED4A is red */
#endif
}
static int tones(adpd4100_t *d) { /* slot B: red on LED4A and nothing else. Slot C: infrared on LED2A and nothing else */
    TRY(adpd4100_write(d, SLOT(1) + LED_12, 0));
    TRY(adpd4100_write(d, SLOT(1) + LED_34, (uint16_t)(d->tone_led[0] << 8)));
    TRY(adpd4100_write(d, SLOT(2) + LED_12, (uint16_t)(d->tone_led[1] << 8)));
    return adpd4100_write(d, SLOT(2) + LED_34, 0);
}
int adpd4100_run(adpd4100_t *d, adpd4100_mode_t m) {
#ifdef LP0_SENSOR_E5
    if (m == ADPD4100_PPG_SPO2) /* which pin drives which colour there was never worked out */
        return ADPD4100_NONE;
#endif
    TRY(adpd4100_write(d, OPMODE, 0)); /* p.24: settings may change only in standby */
    if (m != d->mode)
        d->ecg_high = false; /* start each recording on the fine setting */
    d->mode = m;
    d->ecg_n = d->touch_n = d->ecg_clip = 0;
    d->ppg_new = d->tone_new = false;
    d->settle = ADPD4100_SPO2_SETTLE;
    d->agc_wait = m == ADPD4100_PPG_SPO2 ? 5 : ADPD4100_PPG_HZ;
    d->ecg_skip = ADPD4100_ECG_HZ / 4;
    if (m == ADPD4100_STOP)
        return 0;
    bool two = m == ADPD4100_PPG_ECG;
    uint16_t at = two ? SLOT(2) : SLOT(0);
    uint32_t n = (uint32_t)lroundf(d->osc_hz / (two ? ADPD4100_ECG_HZ : ADPD4100_PPG_HZ));
    TRY(adpd4100_write(d, TS_FREQ, n & 0xFFFF));
    TRY(adpd4100_write(d, TS_FREQH, n >> 16));
    TRY(TABLE(d, at, ppg));
    TRY(adpd4100_write(d, at + TS_CTRL, 0x4000 | (two ? EVERY10 : 0))); /* both channels */
    TRY(adpd4100_write(d, at + DECIMATE, two ? BY10 : 0));
    TRY(adpd4100_write(d, at + INTEG_OS, d->integ ? d->integ : 0x0214));
    TRY(light(d, at));
    if (m == ADPD4100_PPG_SPO2) {
        for (int s = 1; s < 3; s++) {
            TRY(TABLE(d, SLOT(s), ppg));
            TRY(adpd4100_write(d, SLOT(s) + TS_CTRL, 0x4000));
            TRY(adpd4100_write(d, SLOT(s) + DECIMATE, 0));
            TRY(adpd4100_write(d, SLOT(s) + INTEG_OS, d->integ ? d->integ : 0x0214));
        }
        TRY(tones(d));
    }
    if (two) {
        TRY(TABLE(d, SLOT(0), ecg));
        TRY(TABLE(d, SLOT(1), touch));
        TRY(adpd4100_write(d, TS_CTRL, d->ecg_high ? 0x0400 : 0));       /* 6.5 k or 500 ohm */
        TRY(adpd4100_write(d, AFE_TRIM, d->ecg_high ? 0x02C3 : 0x02C1)); /* 25 k or 100 k */
        TRY(adpd4100_write(d, COUNTS, 0x0100 | (d->ecg_high ? N_COARSE : N_FINE)));
    }
    TRY(adpd4100_write(d, FIFO_STATUS, 0x8000)); /* empty the buffer */
    TRY(adpd4100_write(d, INT_DATA, 0x0FFF));
    return go(d, true);
}
static int slot_values(adpd4100_t *d, int s, uint32_t v[2]) { /* both channels from the same moment */
    uint8_t b[8];
    TRY(adpd4100_write(d, DATA_HOLD, 1 << s));
    int e = read_n(d, SIGNAL_A + 8 * s, b, 8), e2 = adpd4100_write(d, DATA_HOLD, 0);
    for (int i = 0; i < 2; i++) /* low half first */
        v[i] = (uint32_t)b[4 * i + 2] << 24 | (uint32_t)b[4 * i + 3] << 16 | (uint32_t)b[4 * i] << 8 | b[4 * i + 1];
    return e ? e : e2;
}
static bool heart(adpd4100_t *d, uint32_t raw) { /* false = the setting must change */
    int n = d->ecg_high ? N_COARSE : N_FINE;
    float x = (float)raw - 8192.0f * n;
    if (d->ecg_skip) {
        d->ecg_skip--;
        d->ecg_dc = x;
        return true;
    }
    if (!d->ecg_high) { /* the first pulse carries nearly everything, so one conversion is the limit */
        d->ecg_clip = fabsf(x) > 7600 ? d->ecg_clip + 1 : 0;
        if (d->ecg_clip > ADPD4100_ECG_HZ / 10)
            return false;
    }
    d->ecg_dc += 0.0125f * (x - d->ecg_dc); /* 0.5 Hz high-pass */
    if (d->ecg_n == 128)
        memmove(d->ecg, d->ecg + 1, 127 * sizeof *d->ecg), d->ecg_n--;
    d->ecg[d->ecg_n++] = (x - d->ecg_dc) * (d->ecg_high ? UV_COARSE : UV_FINE);
    return true;
}
int adpd4100_poll(adpd4100_t *d) {
    uint16_t st;
    uint32_t v[2];
    if (d->mode == ADPD4100_STOP)
        return 0;
    bool two = d->mode == ADPD4100_PPG_ECG;
    TRY(adpd4100_read(d, INT_DATA, &st));
    int s = two ? 2 : 0;
    bool three = d->mode == ADPD4100_PPG_SPO2;
    if (three && (st & 7) != 7) /* in the middle of a round: all three next time, so they belong together */
        return 0;
    if (st >> s & 1) {
        TRY(slot_values(d, s, v));
        d->ppg = (float)v[0] + (float)v[1];
        d->ppg_peak = (float)(v[0] > v[1] ? v[0] : v[1]) / (8192.0f * ADPD4100_PULSES);
        d->ppg_new = true;
    }
    if (three) {
        for (int k = 0; k < 2; k++) {
            TRY(slot_values(d, 1 + k, v));
            d->tone[k] = (float)v[0] + (float)v[1];
            d->tone_peak[k] = (float)(v[0] > v[1] ? v[0] : v[1]) / (8192.0f * ADPD4100_PULSES);
        }
        d->tone_new = true;
    }
    if (!two)
        return 0;
    if (st >> 1 & 1) {
        TRY(slot_values(d, 1, v));
        d->touch_n++;
        for (int i = 0; i < 2; i++)
            d->touch[i] = d->touch_n < 3 ? (float)v[i] : d->touch[i] + 0.4f * ((float)v[i] - d->touch[i]);
    }
    TRY(adpd4100_read(d, FIFO_STATUS, &st));
    if (st & 0x2000) { /* it overflowed: samples are missing, so start again */
        int e = adpd4100_run(d, d->mode);
        return e ? e : ADPD4100_LOST;
    }
    for (int left = (st & 0x7FF) / 3; left > 0;) {
        uint8_t b[48];
        int n = left < 16 ? left : 16;
        TRY(read_n(d, FIFO_DATA, b, 3 * n));
        left -= n;
        for (int i = 0; i < n; i++) /* p.21: bits 15-8, 7-0, 23-16 */
            if (!heart(d, (uint32_t)b[3 * i + 2] << 16 | (uint32_t)b[3 * i] << 8 | b[3 * i + 1])) {
                d->ecg_high = true;
                return adpd4100_run(d, d->mode);
            }
    }
    return 0;
}
int adpd4100_ppg(adpd4100_t *d, float *light_out) {
    if (!d->ppg_new)
        return ADPD4100_NONE;
    d->ppg_new = false;
    *light_out = d->ppg * (10.0f / d->led); /* so a change of LED current does not look like a heartbeat */
    return 0;
}
int adpd4100_red_ir(adpd4100_t *d, float v[2]) {
    if (!d->tone_new)
        return ADPD4100_NONE;
    d->tone_new = false;
    for (int k = 0; k < 2; k++) {
        v[k] = d->tone[k] * (10.0f / d->tone_led[k]);
        if (d->tone_peak[k] > 0.97f || d->tone_peak[k] < 0.01f)
            return ADPD4100_BUS;
    }
    return 0;
}
int adpd4100_ecg_uv(adpd4100_t *d, int16_t *uv, int max) {
    int n = d->ecg_n < max ? d->ecg_n : max;
    for (int i = 0; i < n; i++) {
        float v = d->ecg[i];
        uv[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    d->ecg_n -= n;
    memmove(d->ecg, d->ecg + n, d->ecg_n * sizeof *d->ecg);
    return n;
}
static int look(adpd4100_t *d) { /* a short run of the touch test when no recording is on */
    adpd4100_mode_t was = d->mode;
    int e = adpd4100_run(d, ADPD4100_PPG_ECG);
    for (int i = 0; !e && i < 8; i++) {
        d->bus.sleep_ms(d->bus.ctx, 40);
        e = adpd4100_poll(d);
    }
    int got = d->touch_n, e2 = adpd4100_run(d, was);
    return e ? e : e2 ? e2 : got >= 4 ? 0 : ADPD4100_NONE;
}
int adpd4100_contact(adpd4100_t *d) {
    if (!d->open_known)
        return ADPD4100_NONE;
    if (d->mode != ADPD4100_PPG_ECG)
        TRY(look(d));
    else if (d->touch_n < 4)
        return 0; /* still settling: not touched yet */
    return d->touch[0] - d->open[0] > TOUCH_MIN && d->touch[1] - d->open[1] > TOUCH_MIN; /* p.47: skin raises both */
}
int adpd4100_learn_open(adpd4100_t *d) {
    TRY(look(d));
    for (int i = 0; i < 2; i++) /* open is the lowest reading there can be, so a hand on it now cannot spoil it for good */
        if (!d->open_known || d->touch[i] < d->open[i])
            d->open[i] = d->touch[i];
    d->open_known = true;
    return 0;
}
static int level(int c, float peak) {
    if (peak > 0.80f)
        c = c * 3 / 4;
    else if (peak < 0.25f)
        c = c * 5 / 4 + 1;
    return led_code(c);
}
static int agc3(adpd4100_t *d) { /* a change of current in the middle would spoil the ratio, so only at the start */
    if (!d->settle)
        return 0;
    d->settle--;
    if (d->agc_wait-- > 0)
        return 0;
    int g = level(d->led, d->ppg_peak), r = level(d->tone_led[0], d->tone_peak[0]), i = level(d->tone_led[1], d->tone_peak[1]);
    if (g == d->led && r == d->tone_led[0] && i == d->tone_led[1])
        return 0;
    d->led = g, d->tone_led[0] = r, d->tone_led[1] = i;
    d->agc_wait = 3;
    TRY(go(d, false));
    TRY(light(d, SLOT(0)));
    TRY(tones(d));
    return go(d, true);
}
int adpd4100_agc(adpd4100_t *d) {
    if (d->mode == ADPD4100_PPG_SPO2)
        return agc3(d);
    if (d->mode != ADPD4100_PPG) /* changing the current needs standby, which would break a recording */
        return 0;
    if (d->agc_wait > 0) {
        d->agc_wait--;
        return 0;
    }
    int c = level(d->led, d->ppg_peak);
    if (c == d->led)
        return 0;
    d->led = c;
    d->agc_wait = 2 * ADPD4100_PPG_HZ;
    TRY(go(d, false));
    TRY(light(d, SLOT(0)));
    return go(d, true);
}
int adpd4100_tune(adpd4100_t *d) { /* p.30: the best start gives the largest reading. Whole microseconds first, then 31.25 ns steps */
    uint16_t best = 0;
    float top = -1;
    int from = 14 << 5, to = 22 << 5, step = 32;
    for (int pass = 0; pass < 2; pass++) {
        for (int k = from; k <= to; k += step) {
            d->integ = k;
            TRY(adpd4100_run(d, ADPD4100_PPG));
            d->bus.sleep_ms(d->bus.ctx, 90);
            TRY(adpd4100_poll(d));
            if (d->ppg_new && d->ppg > top) {
                top = d->ppg;
                best = k;
            }
        }
        from = best - 32, to = best + 32, step = 1;
    }
    d->integ = best;
    TRY(adpd4100_run(d, ADPD4100_PPG));
    return best;
}
