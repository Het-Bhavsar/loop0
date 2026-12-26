#include "lp0_health.h"
#include "pk_filter.h"
#include "pk_hrv.h"
#include "pk_imu.h"
#include "pk_ppg.h"
#include <math.h>

/* ------------------------------------------------------- motion cancelling */
float lp0_clean_push(lp0_clean_t *c, float light, const float g[3]) {
    float in[4] = {light, g[0], g[1], g[2]};
    if (!c->primed) {
        memcpy(c->dc, in, sizeof in);
        c->primed = true;
    }
    for (int k = 0; k < 4; k++) {
        c->dc[k] += 0.06f * (in[k] - c->dc[k]);
        float v = in[k] - c->dc[k];
        c->lp1[k] += 0.62f * (v - c->lp1[k]);
        c->lp2[k] += 0.62f * (c->lp1[k] - c->lp2[k]);
    }
    float now = 0;
    for (int a = 0; a < 3; a++) {
        memmove(c->x[a] + 1, c->x[a], (LP0_CLEAN_TAPS - 1) * sizeof(float));
        c->x[a][0] = c->lp2[a + 1];
        now += fabsf(c->lp2[a + 1]);
    }
    c->level += 0.02f * (now - c->level); /* follows over about 2 s */
    if (c->level < LP0_CLEAN_G) {
        if (c->on)
            memset(c->w, 0, sizeof c->w); /* start fresh next time: the band may have shifted */
        c->on = false;
        return light;
    }
    if (!c->on)
        c->base = c->dc[0];
    c->on = true;
    float y = 0, p = 1e-4f;
    for (int a = 0; a < 3; a++)
        for (int i = 0; i < LP0_CLEAN_TAPS; i++) {
            y += c->w[a][i] * c->x[a][i];
            p += c->x[a][i] * c->x[a][i];
        }
    float e = c->lp2[0] - y;
    for (int a = 0; a < 3; a++)
        for (int i = 0; i < LP0_CLEAN_TAPS; i++)
            c->w[a][i] += 0.02f * e * c->x[a][i] / p;
    /* The filtered light less the motion, on a level that stands still: dc follows the motion a little and would bring it back */
    return c->base + e;
}

/* ------------------------------------------------------------- variability */
/* Butterworth, 0.5 to 4 Hz at 25 Hz, order 2, as Arm's library wants it: b0 b1 b2 -a1 -a2.
 * scipy.signal.butter(2, [0.5, 4], 'bandpass', fs=25, output='sos') */
static const float BAND[10] = {0.117351037f, 0.234702073f, 0.117351037f, 0.807131439f, -0.347973433f,
                               1.0f,         -2.0f,        1.0f,         1.82919844f,  -0.846721329f};
void lp0_hrv_restart(lp0_hrv_t *h) {
    h->n = h->rate_n = 0;
    h->rate_sum = 0;
}
static float middle(float *v, int n) { /* sorts */
    for (int i = 1; i < n; i++)
        for (int k = i; k && v[k] < v[k - 1]; k--) {
            float t = v[k];
            v[k] = v[k - 1];
            v[k - 1] = t;
        }
    return n % 2 ? v[n / 2] : 0.5f * (v[n / 2] + v[n / 2 - 1]);
}
/* the middle size of the changes from..to, as far as the minute has them; 0 if that is too few to tell */
static float usual(const float *step, int n, int from, int to) {
    float v[11];
    int k = 0;
    for (int i = from < 0 ? 0 : from; i <= to && i < n; i++)
        v[k++] = fabsf(step[i]);
    return k < 4 ? 0 : middle(v, k);
}
/* Marks the intervals beside a beat that was found at the wrong moment. Such a beat makes one interval too long and the next too
 * short, or the other way round, so the change between them stands out and both neighbouring changes go the other way. "Stands out"
 * is measured against the whole minute and the beats around it, so a deep breath or a lively minute stays in.
 * Ambiq's filter compares intervals in pairs, 1-2, 3-4, never 2-3, and lets changes up to 30 % pass. */
static void drop_mistimed(lp0_hrv_t *h, int iv) {
    int n = iv - 1;
    float *step = h->work, *size = h->work + n; /* the peak finder is done with it */
    for (int i = 0; i < iv; i++)
        h->mask[i] = h->rr[i] < 300 || h->rr[i] > 2000;
    for (int i = 0; i < n; i++) {
        step[i] = (float)h->rr[i + 1] - (float)h->rr[i];
        size[i] = fabsf(step[i]);
    }
    float minute = middle(size, n);
    for (int i = 0; i < n; i++) {
        float x = fabsf(step[i]), shorter = (float)(h->rr[i] < h->rr[i + 1] ? h->rr[i] : h->rr[i + 1]);
        float around = fmaxf(usual(step, n, i - 5, i + 5), fmaxf(usual(step, n, i - 8, i - 1), usual(step, n, i + 1, i + 8)));
        bool back = (i == 0 || step[i - 1] * step[i] < 0) && (i == n - 1 || step[i + 1] * step[i] < 0);
        if ((back && x > LP0_HRV_ODD * fmaxf(minute, around) && x > 40) || x > 0.4f * shorter)
            h->mask[i] = h->mask[i + 1] = 1;
    }
}
static void hrv_minute(lp0_hrv_t *h) {
    h->hr = h->rmssd = h->sdnn = h->pnn50 = 0;
    h->beats = h->good_pct = 0;
    float mean = 0, z[8];
    for (int i = 0; i < LP0_HRV_N; i++)
        mean += h->light[i] / LP0_HRV_N;
    for (int i = 0; i < LP0_HRV_N; i++)
        h->light[i] = mean - h->light[i]; /* more blood = less light */
    arm_biquad_casd_df1_inst_f32 f = {.numStages = 2, .pCoeffs = BAND, .pState = z};
    pk_init_biquad_filter_f32(&f);
    pk_apply_biquad_filtfilt_f32(&f, h->light, h->buf, LP0_HRV_N, h->work); /* both ways: beats keep their time */
    /* Ambiq's peak finder, with the values its header gives */
    ppg_peak_f32_t p = {.peakWin = 0.111f, .beatWin = 0.667f, .beatOffset = 0.02f, .peakDelayWin = 0.3f,
                        .sampleRate = LP0_PPG_HZ, .state = h->work, .peaks = h->peak};
    int n = (int)pk_ppg_find_peaks_f32(&p, h->buf, LP0_HRV_N, h->peak), m = 0;
    /* its shortest beat is 8 samples, so 60 s holds at most 188 */
    for (int i = 0; i < n; i++) {
        int k = (int)h->peak[i];
        if (k < LP0_PPG_HZ || k >= LP0_HRV_N - LP0_PPG_HZ) /* the filter settles in the first and last second */
            continue;
        float a = h->buf[k - 1], b = h->buf[k], c = h->buf[k + 1], d = a - 2 * b + c;
        float off = fabsf(d) > 1e-9f ? 0.5f * (a - c) / d : 0;
        off = off > 1 ? 1 : off < -1 ? -1 : off;
        h->peak[m] = (uint32_t)k;
        h->ms[m++] = (uint32_t)lroundf(((float)k + off) * 1000.0f / LP0_PPG_HZ);
    }
    if (m < 12)
        return;
    pk_ppg_compute_rr_intervals(h->ms, (uint32_t)m, h->rr);
    int iv = m - 1; /* the last entry only repeats the one before it */
    drop_mistimed(h, iv);
    int good = 0;
    for (int i = 0; i < iv; i++) {
        for (uint32_t k = h->peak[i]; k <= h->peak[i + 1]; k++)
            h->mask[i] |= h->bad[k];
        good += !h->mask[i];
    }
    h->beats = (uint8_t)good;
    h->good_pct = (uint8_t)(100 * good / iv);
    float rate = h->rate_n ? h->rate_sum / (float)h->rate_n : 0;
    if (good < 12 || h->good_pct < LP0_HRV_GOOD_PCT)
        return;
    hrv_td_metrics_t r = {0};
    pk_hrv_compute_time_metrics_from_rr_intervals(h->rr, (uint32_t)iv, h->mask, &r, 1000);
    float hr = 60000.0f / r.meanNN;
    /* Ambiq's finder skips beats at high rates, which looks like a slower, uneven heart. The rate from the whole wave
     * (lp0_ppg) does not, so the two must agree. */
    if (hr > LP0_HRV_MAX_BPM || rate <= 0 || fabsf(hr - rate) > 0.05f * rate)
        return;
    h->hr = hr;
    h->rmssd = r.rmsSD;
    h->sdnn = r.sdNN;
    h->pnn50 = r.pnn50;
}
bool lp0_hrv_push(lp0_hrv_t *h, float light, bool still, float rate) {
    if (rate > 0) {
        h->rate_sum += rate;
        h->rate_n++;
    }
    h->light[h->n] = light;
    h->bad[h->n++] = !still;
    if (h->n < LP0_HRV_N)
        return false;
    hrv_minute(h);
    lp0_hrv_restart(h);
    return true;
}

/* ------------------------------------------------------------------- sleep */
void lp0_sleep_reset(lp0_sleep_t *s) {
    memset(s, 0, sizeof *s);
    s->pulse_ago = LP0_SLEEP_PULSE_S * LP0_PPG_HZ;
}
bool lp0_sleep_push(lp0_sleep_t *s, const float g[3], bool worn_pulse) {
    const uint32_t gone = LP0_SLEEP_PULSE_S * LP0_PPG_HZ;
    s->pulse_ago = worn_pulse ? 0 : s->pulse_ago < gone ? s->pulse_ago + 1 : gone;
    for (int a = 0; a < 3; a++)
        s->sum[a] += g[a];
    float e = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]) - 1.0f; /* not Ambiq's: theirs fails below 1 g */
    s->enmo_sum += e > 0 ? e : 0;
    if (++s->n < LP0_SLEEP_EPOCH)
        return false;
    float x = s->sum[0] / s->n, y = s->sum[1] / s->n, z = s->sum[2] / s->n, ax, ay, az;
    pk_imu_compute_tilt_angles_f32(&x, &y, &z, &ax, &ay, &az, 1);
    float deg = az * 57.29578f;
    bool turned = !s->have || fabsf(deg - s->angle) > LP0_SLEEP_DEG;
    s->still = turned ? 0 : s->still < 1000000 ? s->still + 1 : s->still;
    s->angle = deg;
    s->enmo = s->enmo_sum / s->n;
    s->have = true;
    s->n = 0;
    s->enmo_sum = 0;
    memset(s->sum, 0, sizeof s->sum);
    if (s->pulse_ago >= gone)
        s->still = 0;
    s->asleep = s->still >= LP0_SLEEP_EPOCHS;
    return true;
}

/* ----------------------------------------------------------- blood oxygen */
void lp0_spo2_begin(lp0_spo2_t *s) {
    memset(s, 0, sizeof *s);
}
static void spo2_part(lp0_spo2_t *s) {
    int n = LP0_SPO2_PART;
    double g = s->mean[0] / n, r = s->mean[1] / n, i = s->mean[2] / n;
    if (s->moved)
        s->moves++;
    else if (s->conf > LP0_SPO2_CLEAR * (float)n && g > 0 && r > 0 && i > 0 && s->gg > 0 && s->rr > 0 && s->ii > 0 && s->gr > LP0_SPO2_MATCH * sqrt(s->gg * s->rr) &&
             s->gi > LP0_SPO2_MATCH * sqrt(s->gg * s->ii)) {
        s->r[s->good] = (float)((s->gr / r) / (s->gi / i));
        s->pi[s->good++] = (float)(100 * 2.83 * sqrt(s->ii / n) / i); /* peak to peak of a sine with this energy */
    }
    s->gg = s->rr = s->ii = s->gr = s->gi = 0;
    memset(s->mean, 0, sizeof s->mean);
    s->moved = false;
    s->conf = 0;
    s->part++;
}
int lp0_spo2_push(lp0_spo2_t *s, float green, float red, float ir, bool still, float conf) {
    float in[3] = {green, red, ir};
    if (!s->primed) {
        memcpy(s->dc, in, sizeof in);
        s->primed = true;
    }
    for (int k = 0; k < 3; k++) { /* the same filters for all three, so they stay in step and shrink alike */
        s->dc[k] += 0.06f * (in[k] - s->dc[k]);
        s->lp1[k] += 0.62f * (in[k] - s->dc[k] - s->lp1[k]);
        s->lp2[k] += 0.62f * (s->lp1[k] - s->lp2[k]);
    }
    if (++s->n <= LP0_SPO2_SETTLE)
        return 0;
    double g = s->lp2[0], r = s->lp2[1], i = s->lp2[2];
    s->gg += g * g, s->rr += r * r, s->ii += i * i, s->gr += g * r, s->gi += g * i;
    for (int k = 0; k < 3; k++)
        s->mean[k] += in[k];
    s->moved |= !still;
    s->conf += conf;
    if ((s->n - LP0_SPO2_SETTLE) % LP0_SPO2_PART)
        return 0;
    spo2_part(s);
    if (s->part < LP0_SPO2_PARTS)
        return 0;
    if (s->good < LP0_SPO2_NEED)
        return s->moves > LP0_SPO2_PARTS - LP0_SPO2_NEED ? LP0_SPO2_MOVED : LP0_SPO2_WEAK;
    s->ratio = middle(s->r, s->good);
    s->perfusion = middle(s->pi, s->good);
    float o = 110 - 25 * s->ratio;
    if (s->r[s->good - 1] - s->r[0] > LP0_SPO2_SPREAD || o < 70 || o > 104) /* outside this the line means nothing */
        return LP0_SPO2_WEAK;
    s->spo2 = o > 100 ? 100 : o;
    return LP0_SPO2_DONE;
}
static void spo2_say(lp0_dev_t *d, const lp0_spo2_t *s, uint8_t state) {
    int all = LP0_SPO2_SETTLE + LP0_SPO2_PARTS * LP0_SPO2_PART;
    bool ok = state == LP0_SPO2_DONE;
    lp0_spo2_event_t q = {.time = d->unix_s,
                          .spo2_x10 = (uint16_t)(ok ? lroundf(s->spo2 * 10) : 0),
                          .ratio_x1000 = (uint16_t)(ok ? lroundf(s->ratio * 1000) : 0),
                          .perfusion_x1000 = (uint16_t)(ok ? fminf(s->perfusion * 1000, 65535) : 0),
                          .state = state,
                          .progress_pct = (uint8_t)(100 * s->n / all)};
    uint8_t b[LP0_SPO2_EVENT_SIZE];
    lp0_spo2_event_pack(&q, b);
    lp0_event(d, LP0_EVT_SPO2, b, sizeof b);
}
void lp0_spo2_tick(lp0_dev_t *d, lp0_spo2_t *s, const float v[3], bool still, float conf) {
    if (!d->spo2_on) {
        s->run = false;
        return;
    }
    if (!s->run) {
        lp0_spo2_begin(s);
        s->run = true;
        s->t0 = s->sec = d->now_ms;
    }
    int end = 0;
    if (d->safety->charging)
        end = LP0_SPO2_CHARGER;
    else if (v)
        end = lp0_spo2_push(s, v[0], v[1], v[2], still, conf);
    if (!end && d->now_ms - s->t0 > 45000) /* light that is out of range, or a front end that stopped */
        end = LP0_SPO2_WEAK;
    if (end) {
        d->spo2_on = s->run = false;
        d->spo2(d, false);
        spo2_say(d, s, (uint8_t)end);
    } else if (d->now_ms - s->sec >= 1000) {
        s->sec += 1000;
        spo2_say(d, s, LP0_SPO2_MEASURING);
    }
}
