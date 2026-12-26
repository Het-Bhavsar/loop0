#include "sim.h"
#include <stdio.h>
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
static uint8_t rx[4096];
static size_t rxn;
static int frames, hapt, ecg_on;
static uint32_t tset;
static void s_send(lp0_dev_t *d, const uint8_t *f, size_t n) {
    (void)d;
    frames++;
    memcpy(rx, f, n);
    rxn = n;
}
static int s_h(lp0_dev_t *d, uint8_t e) {
    (void)d;
    hapt = e;
    return 0;
}
static uint8_t lit[4];
static uint16_t lit_ms;
static int s_l(lp0_dev_t *d, const uint8_t v[4], uint16_t m) {
    (void)d;
    memcpy(lit, v, 4);
    lit_ms = m;
    return 0;
}
static int batt, skin;
static int s_b(lp0_dev_t *d) {
    (void)d;
    batt++;
    return 0;
}
static int s_c(lp0_dev_t *d) {
    (void)d;
    return skin;
}
/* run the clock in 40 ms steps like the firmware does. Returns how many ticks sent ECG */
static int run(lp0_dev_t *d, uint32_t ms) {
    int live = 0;
    for (uint32_t e = d->now_ms + ms; d->now_ms != e;) {
        d->now_ms += 40;
        lp0_safety_tick(d->safety, d->now_ms, d->safety->charging);
        live += lp0_ecg_tick(d);
    }
    return live;
}
static int s_e(lp0_dev_t *d, bool on) {
    (void)d;
    ecg_on = on;
    return 0;
}
static void s_t(lp0_dev_t *d, uint32_t u, int16_t z) {
    (void)d;
    (void)z;
    tset = u;
}
static uint8_t cmd(lp0_dev_t *d, uint8_t c, const void *p, uint8_t n) {
    uint8_t b[300];
    size_t k = lp0_frame(b, c, 9, p, n);
    lp0_receive(d, b, k);
    return rx[3];
}
static bool ox_lit;
static int ox_light(lp0_dev_t *d, bool on) {
    (void)d;
    ox_lit = on;
    return 0;
}
/* Is the band on a wrist? The light rests when it is not. Made-up light goes through the real pulse code; after every
   start the light needs 16 s to find its strength, the longest the sensor driver can take, and shows nothing until then. */
typedef struct {
    lp0_worn_t w;
    lp0_ppg_t p;
    heart_t h;
    uint32_t now, lit_at;
    bool lit;
    float drift;
} wrist_t;
typedef struct {
    float pulse; /* size of the beat, 0 = no skin under the light. The noise is 60 */
    float shake; /* g */
    bool keep;
} scene_t;
static int wear(wrist_t *b, int secs, scene_t s) { /* returns the seconds with the light on */
    int on = 0;
    for (int i = 0; i < secs * 25; i++) {
        b->now += 40;
        b->drift = b->drift * 0.9995f + 8 * gauss();
        heart(&b->h, 0.04, 58, 40);
        float light = 200000 + b->drift + 60 * gauss() - s.pulse * ppg_wave(SINCE(b->h, 58));
        if (b->lit)
            lp0_ppg_push(&b->p, b->now - b->lit_at < 16000 ? 200000 + 60 * gauss() : light);
        float g[3] = {s.shake * gauss(), 0.6f + s.shake * gauss(), 0.8f + s.shake * gauss()};
        bool want = lp0_worn_tick(&b->w, b->now, g, b->lit && b->p.conf > 0.45f, s.keep);
        if (want && !b->lit) {
            lp0_ppg_init(&b->p);
            b->lit_at = b->now;
        }
        b->lit = want;
        on += want;
    }
    return on / 25;
}
static void worn_test(void) {
    const scene_t table = {0, 0.003f, false}, asleep = {300, 0.004f, false}, faint = {120, 0.004f, false}, loose = {0, 0.004f, false},
                  bag = {0, 0.2f, false}, move = {300, 0.2f, false}, shown = {0, 0.003f, true};
    for (uint32_t t0 = 0;; t0 = 0xFFFFFFFFu - 4 * 3600000u) { /* also across the clock wrap */
        static wrist_t b;
        memset(&b, 0, sizeof b);
        b.now = t0;
        CHECK(wear(&b, 170, table) == 170, "a fresh start gets three minutes");
        CHECK(wear(&b, 30, table) < 30 && !b.lit, "then the light rests");
        int on = wear(&b, 8 * 3600, table);
        printf("light on a table: on for %.1f %% of 8 hours\n", on / 288.);
        CHECK(on < 8 * 3600 * 0.15, "rests on a table, on for %d s of 8 h", on);
        wear(&b, 1, move);
        CHECK(b.lit, "taken in the hand: on within a second");
        CHECK(wear(&b, 40, move) == 40 && wear(&b, 7 * 3600, asleep) == 7 * 3600, "worn all night, hardly moving: never rests");
        on = wear(&b, 7 * 3600, faint);
        printf("faint pulse, hardly moving: on for %.1f %% of 7 hours\n", on / 252.);
        CHECK(on > 7 * 3600 * 0.98, "a faint pulse is enough, on for %d s of 7 h", on);
        wear(&b, 3600, loose); /* the band sits badly in the night */
        CHECK(!b.lit || b.w.patience == LP0_LOOK_MS, "no pulse for an hour, not moving: rests, looks in between");
        int s = 0;
        while (s < 1000 && !(b.lit && b.p.conf > 0.45f))
            wear(&b, 1, asleep), s++;
        CHECK(s <= LP0_REST_MS / 1000 + LP0_LOOK_MS / 1000, "pulse back without a movement: found after %d s", s);
        CHECK(wear(&b, 1800, asleep) == 1800, "and then it stays");
        CHECK(wear(&b, 3600, bag) == 3600, "moving without a pulse: keeps looking, it may be a run");
        CHECK(wear(&b, 3600, shown) == 3600, "someone is watching, or it charges: stays on");
        CHECK(wear(&b, 170, table) == 170, "three minutes after that");
        wear(&b, 30, table);
        CHECK(!b.lit, "rests again");
        wear(&b, 1, shown);
        CHECK(b.lit, "opened in the app: on at once");
        lp0_worn_t w = {0};
        const float lie[3] = {0, 0, 1};
        uint32_t n = t0;
        for (; lp0_worn_tick(&w, n, lie, false, false); n += 40) {
        }
        for (; !lp0_worn_tick(&w, n, lie, false, false); n += 40) {
        }
        bool stays = true;
        for (uint32_t k = 0; k < 60000; k += 40)
            stays &= lp0_worn_tick(&w, n + k, lie, k > LP0_LOOK_MS - 4000, false);
        CHECK(stays, "a pulse that comes in the last seconds of a look is not cut off");
        if (t0)
            break;
    }
}
int main(void) {
    CHECK(lp0_crc16((const uint8_t *)"123456789", 9) == 0x29B1, "crc");
    /* pulse: clean, noisy, drifting */
    float worst = 0;
    for (int bpm = 40; bpm <= 200; bpm += 5)
        for (int lvl = 0; lvl < 3; lvl++) {
            lp0_ppg_t p;
            lp0_ppg_init(&p);
            heart_t h = {0};
            float noise[] = {0.01f, 0.08f, 0.15f};
            for (int i = 0; i < 25 * 40; i++) {
                float v = 200000 - 1500 * ppg_wave((heart(&h, 0.04, bpm, 3), SINCE(h, bpm))) +
                          1500 * noise[lvl] * gauss() + 4000 * sinf(i * 0.04f * 2 * 3.14159f * 0.05f);
                lp0_ppg_push(&p, v);
            }
            float e = fabsf(p.hr - bpm);
            if (e > worst)
                worst = e;
            CHECK(e < 3.0f, "pulse %d level %d read %.1f conf %.2f", bpm, lvl, p.hr, p.conf);
        }
    printf("pulse: worst error %.2f bpm over 40 to 200 bpm, 3 noise levels\n", worst);
    {
        lp0_ppg_t p;
        lp0_ppg_init(&p);
        for (int i = 0; i < 1500; i++)
            lp0_ppg_push(&p, 200000 + 300 * gauss());
        CHECK(p.conf < 0.45f, "noise alone looked like a pulse: conf %.2f hr %.1f", p.conf, p.hr);
        printf("no pulse, only noise: confidence %.2f, rate shown %.0f\n", p.conf, p.hr);
    }
    for (int j = 20; j <= 80; j += 20) {
        lp0_ppg_t p;
        lp0_ppg_init(&p);
        heart_t h = {0};
        float s = 0;
        int c = 0;
        for (int i = 0; i < 25 * 300; i++)
            if (lp0_ppg_push(&p, 200000 - 1500 * ppg_wave((heart(&h, 0.04, 60, j), SINCE(h, 60))) +
                                     15 * gauss()) &&
                i > 1500) {
                s += p.rmssd;
                c++;
            }
        printf("variability: true RMSSD %.0f ms, read %.0f ms\n", j * 1.414f, s / c);
        CHECK(fabsf(s / c - j * 1.414f) < 0.35f * j * 1.414f, "rmssd");
    }
    float eworst = 0; /* heart trace */
    for (int bpm = 45; bpm <= 180; bpm += 15) {
        lp0_ecg_t e = {0};
        heart_t h = {0};
        int beats = 0;
        for (int i = 0; i < LP0_ECG_HZ * 30; i++) {
            heart(&h, 1.0 / LP0_ECG_HZ, bpm, 1);
            float v = ecg_wave((float)(h.t - h.beat), 60.0f / bpm) + 0.03f * gauss() +
                      0.3f * sinf(i * 0.0061f) + 0.03f * sinf(i * 2 * 3.14159f * 50 / LP0_ECG_HZ);
            beats += lp0_ecg_push(&e, v);
        }
        if (fabsf(e.hr - bpm) > eworst)
            eworst = fabsf(e.hr - bpm);
        CHECK(fabsf(e.hr - bpm) < 1.5f, "ecg %d read %.1f", bpm, e.hr);
        CHECK(abs(beats - (int)(28 * bpm / 60.0f)) <= 3, "ecg beats %d at %d", beats, bpm);
    }
    printf("ecg rate: worst error %.2f bpm over 45 to 180 bpm\n", eworst);
    {
        lp0_motion_t m = {0};
        for (int i = 0; i < 25 * 60; i++) {
            float s = sinf(2 * 3.14159f * 1.8f * i / 25.0f);
            lp0_motion_push(&m, 0.02f * gauss(), 0, 1 + 0.25f * s);
        }
        printf("steps: 108 taken, counted %u\n", m.steps);
        CHECK(abs((int)m.steps - 108) <= 5, "steps %u", m.steps);
        lp0_motion_t q = {0};
        for (int i = 0; i < 1500; i++)
            lp0_motion_push(&q, 0.01f * gauss(), 0.01f * gauss(), 1);
        CHECK(q.steps == 0, "steps at rest %u", q.steps);
    }
    /* log: wrap, reboot, power cut, damage */
    memset(fl, 0xFF, FSIZE);
    lp0_log_t l;
    CHECK(!lp0_log_open(&l, &FLASH) && l.next == 0, "empty log");
    lp0_log_record_t r = {0}, g;
    uint32_t total = l.slots * 2 + 37;
    for (uint32_t i = 0; i < total; i++) {
        r.time = 1000 + i * 60;
        r.hr_x10 = (uint16_t)(600 + i % 90);
        CHECK(!lp0_log_add(&l, &r), "add");
        if (i % 977 == 0) {
            lp0_log_t q;
            lp0_log_open(&q, &FLASH);
            CHECK(q.next == l.next && q.first == l.first, "reopen at %u gives %u..%u want %u..%u", i, q.first,
                  q.next, l.first, l.next);
        }
    }
    CHECK(!lp0_log_get(&l, l.next - 1, &g) && g.time == 1000 + (total - 1) * 60, "newest");
    CHECK(!lp0_log_get(&l, l.first, &g) && g.index == l.first, "oldest");
    CHECK(lp0_log_get(&l, l.first - 1, &g), "expired must be gone");
    printf("log: %u records written into %u slots, kept %u\n", total, l.slots, l.next - l.first);
    fail_after = 7;
    lp0_log_add(&l, &r);
    fail_after = -1;
    {
        lp0_log_t q;
        lp0_log_open(&q, &FLASH);
        r.time = 77;
        CHECK(!lp0_log_add(&q, &r), "add after power cut");
        CHECK(!lp0_log_get(&q, q.next - 1, &g) && g.time == 77, "record after power cut");
        CHECK(lp0_log_get(&q, q.next - 2, &g), "half-written record must be refused");
        l = q;
    }
    /* safety */
    lp0_safety_t s = {0};
    s.ecg_on = true;
    s.ecg_until = 30000;
    CHECK(!lp0_safety_tick(&s, 1000, false), "ecg may run");
    CHECK(lp0_safety_tick(&s, 1100, true) && !s.ecg_on, "charger must stop ecg");
    CHECK(!lp0_safety_ecg_allowed(&s), "ecg blocked on charger");
    s = (lp0_safety_t){0};
    s.led_on = true;
    s.led_since = 0;
    for (uint32_t t = 0; t < 5000; t += 100) {
        s.last_frame = t;
        lp0_safety_tick(&s, t, false);
    }
    CHECK(s.led_on, "healthy leds stay on");
    for (uint32_t t = 5000; t < 7200; t += 100)
        lp0_safety_tick(&s, t, false);
    CHECK(!s.led_on && s.fault, "stuck leds must go off");
    s = (lp0_safety_t){0};
    {
        lp0_safety_t w = {0};
        w.ecg_on = true;
        w.ecg_until = 500;
        CHECK(!lp0_safety_tick(&w, 0xFFFFFF00u, false), "clock wrap keeps ecg");
        CHECK(lp0_safety_tick(&w, 600, false), "clock wrap ends ecg");
    }
    /* protocol */
    lp0_dev_t d = {
        .send = s_send, .haptic = s_h, .light = s_l, .battery = s_b, .contact = s_c, .ecg = s_e, .set_time = s_t, .log = &l, .safety = &s};
    CHECK(cmd(&d, LP0_CMD_GET_INFO, 0, 0) == 0 && rxn == 5 + 1 + LP0_INFO_SIZE, "info");
    uint8_t t6[6] = {1, 2, 3, 4, 74, 1};
    CHECK(!cmd(&d, LP0_CMD_SET_TIME, t6, 6) && tset == 0x04030201, "time");
    CHECK(cmd(&d, LP0_CMD_SET_TIME, t6, 5) == LP0_ST_BAD_ARGUMENT, "short time");
    uint8_t u = 14;
    CHECK(!cmd(&d, LP0_CMD_HAPTIC, &u, 1) && hapt == 14, "haptic");
    CHECK(cmd(&d, 99, 0, 0) == LP0_ST_UNKNOWN, "unknown");
    /* alarm: rings on time, every 2 s for a minute, stops when told, never at a wrong hour. Also across the clock wrap */
    for (uint32_t t0 = 50000;; t0 = 0xFFFFF000u) {
        uint8_t al[5] = {0, 0, 0, 0, 47};
#define AT(x) (al[0] = (uint8_t)(x), al[1] = (uint8_t)((x) >> 8), al[2] = (uint8_t)((x) >> 16), al[3] = (uint8_t)((x) >> 24), cmd(&d, LP0_CMD_ALARM, al, 5))
        const uint32_t U = 1800000000u;
        d.unix_s = U;
        d.now_ms = t0;
        CHECK(AT(U) == LP0_ST_BAD_ARGUMENT && AT(U - 5) == LP0_ST_BAD_ARGUMENT && AT(U + 9 * 86400u) == LP0_ST_BAD_ARGUMENT && !d.alarm_at, "alarm in the past or too far");
        al[4] = 0;
        CHECK(AT(U + 10) == LP0_ST_BAD_ARGUMENT, "alarm without a buzz");
        al[4] = 47;
        CHECK(!AT(U + 10), "alarm set");
        int buzz = 0, first = -1, last = -1;
        for (int i = 0; i < 25 * 90; i++) {
            d.now_ms = t0 + i * 40;
            d.unix_s = U + i / 25;
            hapt = 0;
            lp0_alarm_tick(&d);
            if (hapt == 47) {
                buzz++;
                last = i / 25;
                if (first < 0)
                    first = i / 25;
            }
        }
        CHECK(buzz == 30 && first == 10 && last == 68 && !d.alarm_on && !d.alarm_at, "alarm rings 30 times in one minute");
        d.unix_s = U;
        CHECK(!AT(U + 1), "alarm again");
        d.unix_s = U + 1;
        lp0_alarm_tick(&d);
        CHECK(d.alarm_on && rx[0] == LP0_EVT_ALARM_STATE && rx[3] == 1, "alarm reports");
        CHECK(!AT(0) && !d.alarm_on, "alarm stopped by the phone");
        d.now_ms += 5000;
        hapt = 0;
        lp0_alarm_tick(&d);
        CHECK(!hapt, "silent after the stop");
        /* double tap: stops a ringing alarm, else asks for the battery. The motor's own shaking must not count */
        CHECK(lp0_double_tap(&d) && !d.alarm_on, "tap without an alarm shows the battery");
        d.unix_s = U;
        CHECK(!AT(U + 1), "alarm to tap away");
        d.unix_s = U + 1;
        lp0_alarm_tick(&d); /* buzzes now */
        uint32_t b0 = d.now_ms;
        d.now_ms = b0 + LP0_TAP_QUIET_MS - 1;
        CHECK(!lp0_double_tap(&d) && d.alarm_on, "a tap during the buzz is not trusted");
        hapt = 0;
        d.now_ms = b0 + LP0_ALARM_BUZZ_MS;
        lp0_alarm_tick(&d);
        CHECK(!hapt, "but it holds the next buzz back");
        rx[0] = 0;
        CHECK(!lp0_double_tap(&d) && !d.alarm_on && rx[0] == LP0_EVT_ALARM_STATE && rx[3] == 2, "so the next tap stops the alarm, and the phone hears it");
        d.now_ms += 5000;
        lp0_alarm_tick(&d);
        CHECK(!hapt, "silent after the tap");
        CHECK(!cmd(&d, LP0_CMD_HAPTIC, &u, 1) && !lp0_double_tap(&d), "a buzz from the phone is no tap");
        d.now_ms += LP0_TAP_QUIET_MS;
        CHECK(lp0_double_tap(&d), "after it, a tap counts again");
        /* a person who taps in step with the buzz, whatever the first moment: heard at the second try */
        for (uint32_t first = 0; first < 2000; first += 40) {
            d.now_ms += 5000;
            d.unix_s = U;
            CHECK(!AT(U + 1), "alarm");
            d.unix_s = U + 1;
            for (uint32_t t1 = d.now_ms; d.now_ms - t1 <= first + 2000; d.now_ms += 40) {
                lp0_alarm_tick(&d);
                if (d.now_ms - t1 == first || d.now_ms - t1 == first + 2000)
                    lp0_double_tap(&d);
            }
            CHECK(!d.alarm_on, "a tap every 2 s stops the alarm at the second one");
        }
        /* the motor fools the chip at every buzz: the alarm must still ring its minute out */
        d.unix_s = U;
        CHECK(!AT(U + 1), "alarm with a false tap at every buzz");
        d.unix_s = U + 1;
        buzz = 0;
        for (uint32_t t1 = d.now_ms, tap = 0; d.now_ms - t1 < 70000; d.now_ms += 40) {
            hapt = 0;
            lp0_alarm_tick(&d);
            if (hapt) {
                buzz++;
                tap = d.now_ms + 600;
            }
            if (d.now_ms == tap)
                lp0_double_tap(&d);
            if (d.now_ms - t1 < 59000)
                CHECK(d.alarm_on, "false taps never stop it");
        }
        CHECK(buzz >= 20 && !d.alarm_on, "false taps leave most of the buzzes");
        hapt = 0;
        CHECK(!AT(U + 100), "alarm before a clock jump");
        d.unix_s = U + 100 + LP0_ALARM_LATE_S + 1;
        lp0_alarm_tick(&d);
        CHECK(!hapt && !d.alarm_on && !d.alarm_at, "far too late: dropped");
        /* charging watch */
        lp0_charge_t c = {0};
        uint32_t m = 60000;
        CHECK(!lp0_charge_stuck(&c, t0, true, 40) && !lp0_charge_stuck(&c, t0 + 29 * m, true, 40) && lp0_charge_stuck(&c, t0 + 31 * m, true, 40), "no gain in 30 minutes");
        CHECK(!lp0_charge_stuck(&c, t0 + 32 * m, true, 41) && !lp0_charge_stuck(&c, t0 + 60 * m, true, 41) && lp0_charge_stuck(&c, t0 + 63 * m, true, 41), "a gain clears it");
        CHECK(!lp0_charge_stuck(&c, t0 + 64 * m, false, 41) && !lp0_charge_stuck(&c, t0 + 200 * m, false, 41) && !lp0_charge_stuck(&c, t0 + 201 * m, true, 41), "off the charger");
        CHECK(!lp0_charge_stuck(&c, t0 + 202 * m, true, 97) && !lp0_charge_stuck(&c, t0 + 300 * m, true, 97), "nearly full is no fault");
        if (t0 == 0xFFFFF000u)
            break;
    }
    u = 30;
    s.charging = true;
    CHECK(cmd(&d, LP0_CMD_ECG_START, &u, 1) == LP0_ST_REFUSED_CHARGING && !ecg_on, "ecg on charger");
    s.fault = true;
    CHECK(cmd(&d, LP0_CMD_ECG_START, &u, 1) == LP0_ST_REFUSED_CHARGING && !ecg_on, "ecg on charger after a sensor fault");
    s.charging = false;
    CHECK(cmd(&d, LP0_CMD_ECG_START, &u, 1) == LP0_ST_NO_SENSOR && !ecg_on, "ecg after a sensor fault");
    s.fault = false;
    CHECK(!cmd(&d, LP0_CMD_ECG_START, &u, 1) && ecg_on && s.ecg_on, "ecg start");
    CHECK(cmd(&d, LP0_CMD_ECG_START, &u, 1) == LP0_ST_BUSY, "second start");
    CHECK(!cmd(&d, LP0_CMD_ECG_STOP, 0, 0) && !ecg_on && !s.ecg_on && !s.ecg_phase, "ecg stop");
#define LAST (rx[0] == LP0_EVT_ECG_STATE ? rx[3] : 0)
    for (uint32_t t0 = 0;; t0 = 0xFFFFF000u) { /* again across the 49-day clock wrap */
        d.now_ms = t0;
        skin = 1;
        CHECK(cmd(&d, LP0_CMD_ECG_START, &u, 1) == LP0_ST_FRAME_ON_SKIN && !ecg_on, "frame on wrist refused");
        skin = -1;
        CHECK(cmd(&d, LP0_CMD_ECG_START, &u, 1) == LP0_ST_NO_SENSOR && !ecg_on, "no contact sensor");
        skin = 0;
        CHECK(!cmd(&d, LP0_CMD_ECG_START, &u, 1) && ecg_on, "start untouched");
        CHECK(run(&d, 4000) == 0 && s.ecg_phase == 1, "nothing sent before the finger");
        skin = 1;
        int live = run(&d, 30000);
        CHECK(live == 750 && s.ecg_on, "live %d", live);
        CHECK(LAST == LP0_ECG_RECORDING, "recording event");
        run(&d, 80);
        CHECK(!ecg_on && !s.ecg_phase && LAST == LP0_ECG_FINISHED, "30 s after the finger, it ends");
        skin = 0;
        CHECK(!cmd(&d, LP0_CMD_ECG_START, &u, 1), "again");
        run(&d, 10400);
        CHECK(!ecg_on && LAST == LP0_ECG_NO_FINGER, "gives up without a finger");
        cmd(&d, LP0_CMD_ECG_START, &u, 1);
        run(&d, 400);
        skin = 1;
        run(&d, 2000);
        skin = 0;
        CHECK(run(&d, 400) == 10, "a short slip is forgiven");
        skin = 1;
        run(&d, 400);
        CHECK(ecg_on, "still recording");
        skin = 0;
        run(&d, 600);
        CHECK(!ecg_on && LAST == LP0_ECG_FINGER_LIFTED, "a real lift ends it");
        cmd(&d, LP0_CMD_ECG_START, &u, 1);
        skin = 1;
        run(&d, 1000);
        s.charging = true;
        run(&d, 40);
        CHECK(!ecg_on && LAST == LP0_ECG_CHARGER, "charger ends it");
        s.charging = false;
        if (t0)
            break;
    }
    skin = 0;
    /* lights */
    uint8_t li[6] = {1, 2, 3, 4, 0xF4, 1};
    CHECK(!cmd(&d, LP0_CMD_LIGHT, li, 6) && !memcmp(lit, li, 4) && lit_ms == 500, "light");
    CHECK(cmd(&d, LP0_CMD_LIGHT, li, 5) == LP0_ST_BAD_ARGUMENT, "old light format");
    CHECK(!cmd(&d, LP0_CMD_SHOW_BATTERY, 0, 0) && batt == 1, "show battery");
    for (int pct = 0; pct <= 255; pct++) {
        uint8_t v[4], n = 0;
        int q = pct > 100 ? 100 : pct, want = q == 0 ? 1 : (q + 24) / 25;
        lp0_bar(LP0_BAR_BATTERY, (uint8_t)pct, 0, v);
        for (int i = 0; i < 4; i++)
            n += v[i] == 100;
        CHECK(n == want && v[0], "battery %d lights %d", pct, n);
        for (uint32_t t = 0; t < 4000; t += 40) {
            uint8_t w[4];
            lp0_bar(LP0_BAR_CHARGING, (uint8_t)pct, t, w);
            for (int i = 0; i < 4; i++)
                CHECK(w[i] <= 60 && (i < q / 25 ? w[i] == 60 : i > q / 25 ? !w[i] : 1), "charging %d", pct);
        }
    }
    for (uint32_t t = 0; t < 3000; t += 40) {
        uint8_t v[4];
        lp0_bar(LP0_BAR_PAIR, 50, t, v);
        CHECK(v[0] + v[1] + v[2] + v[3] == 100 && v[3 - t / 240 % 4], "pair sweep");
        lp0_bar(LP0_BAR_LOW, 5, t, v);
        CHECK(!v[1] && !v[2] && !v[3] && (v[0] == 100) == (t < 150), "low blink");
    }
    u = 61;
    CHECK(cmd(&d, LP0_CMD_ECG_START, &u, 1) == LP0_ST_BAD_ARGUMENT, "ecg too long");
    { /* blood oxygen: refused where it cannot work, never together with an ECG */
        bool was = s.charging, had = s.fault;
        uint8_t ph = s.ecg_phase, five = 5;
        s.charging = s.fault = false, s.ecg_phase = 0, d.spo2 = NULL, d.spo2_on = false;
        CHECK(cmd(&d, LP0_CMD_SPO2_START, 0, 0) == LP0_ST_NO_SENSOR && !d.spo2_on, "no red and infrared");
        d.spo2 = ox_light;
        s.charging = true;
        CHECK(cmd(&d, LP0_CMD_SPO2_START, 0, 0) == LP0_ST_REFUSED_CHARGING && !ox_lit, "on the charger");
        s.charging = false, s.fault = true;
        CHECK(cmd(&d, LP0_CMD_SPO2_START, 0, 0) == LP0_ST_NO_SENSOR && !ox_lit, "after a sensor fault");
        s.fault = false, s.ecg_phase = 1;
        CHECK(cmd(&d, LP0_CMD_SPO2_START, 0, 0) == LP0_ST_BUSY && !ox_lit, "during an ECG");
        s.ecg_phase = 0;
        CHECK(cmd(&d, LP0_CMD_SPO2_START, &five, 1) == LP0_ST_BAD_ARGUMENT, "takes no argument");
        CHECK(!cmd(&d, LP0_CMD_SPO2_START, 0, 0) && d.spo2_on && ox_lit, "start");
        CHECK(cmd(&d, LP0_CMD_SPO2_START, 0, 0) == LP0_ST_BUSY && cmd(&d, LP0_CMD_ECG_START, &five, 1) == LP0_ST_BUSY, "one at a time");
        CHECK(!cmd(&d, LP0_CMD_SPO2_STOP, 0, 0) && !d.spo2_on && !ox_lit, "stop");
        CHECK(!cmd(&d, LP0_CMD_SPO2_STOP, 0, 0), "stop twice");
        s.charging = was, s.fault = had, s.ecg_phase = ph;
    }
    uint8_t er[4] = {1, 2, 3, 4};
    CHECK(cmd(&d, LP0_CMD_LOG_ERASE, er, 4) == LP0_ST_BAD_ARGUMENT && d.log->next, "erase needs its key");
    uint8_t rd[8] = {0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF};
    frames = 0;
    CHECK(!cmd(&d, LP0_CMD_LOG_READ, rd, 8), "log read");
    while (lp0_log_pump(&d, 8)) {
    }
    CHECK(rx[0] == LP0_EVT_LOG_END, "log end");
    printf("log sync: %d frames for %u slots\n", frames, l.next - l.first);
    /* erasing 2,048 sectors at once would take 92 s; the watchdog bites after 4 */
    uint8_t key[4] = {0x53, 0x41, 0x52, 0x45};
    uint32_t end = l.next;
    erases = 0;
    CHECK(!cmd(&d, LP0_CMD_LOG_ERASE, key, 4) && erases == 1, "erase command: %d sectors in one go", erases);
    CHECK(l.first == l.next && l.next >= end, "empty at once, numbers go on");
    uint32_t from = l.next;
    for (int i = 0; l.wipe && i < 1000; i++) {
        int was = erases;
        lp0_log_tick(&l);
        CHECK(erases - was <= 1, "one sector per tick");
        if (i % 3 == 0) {
            lp0_log_record_t r = {.time = 5000 + i};
            CHECK(!lp0_log_add(&l, &r), "add while erasing");
        }
    }
    CHECK(!l.wipe, "erase finishes");
    for (uint32_t i = from; i < l.next; i++) {
        lp0_log_record_t r;
        CHECK(!lp0_log_get(&l, i, &r) && r.time >= 5000, "record %u added while erasing", i);
    }
    for (int s = 0; s < FSIZE; s += 4096) {
        lp0_log_record_t r;
        bool blank = fl[s] == 0xFF && fl[s + 1] == 0xFF && fl[s + 2] == 0xFF && fl[s + 3] == 0xFF;
        uint32_t i = fl[s] | fl[s + 1] << 8 | fl[s + 2] << 16 | (uint32_t)fl[s + 3] << 24;
        CHECK(blank || (i >= from && !lp0_log_get(&l, i, &r)), "old data left in sector %d", s / 4096);
    }
    lp0_log_t again;
    lp0_log_open(&again, &FLASH);
    CHECK(again.next == l.next, "found again after a restart");
    for (int i = 0; i < 400000; i++) {
        uint8_t b[64];
        int n = (int)((rnd() + 1) * 31.9f);
        for (int k = 0; k < n; k++)
            b[k] = (uint8_t)((rnd() + 1) * 127.9f);
        if (n > 5 && i % 2) {
            b[2] = (uint8_t)(n - 5);
            b[0] %= 15;
            if (b[0] == LP0_CMD_LOG_ERASE)
                b[0] = 0;
            uint16_t c = lp0_crc16(b, n - 2);
            b[n - 2] = (uint8_t)c;
            b[n - 1] = (uint8_t)(c >> 8);
        }
        lp0_receive(&d, b, n);
        lp0_log_pump(&d, 2);
        lp0_ecg_tick(&d);
    }
    CHECK(d.log->next >= d.log->first, "state after 400,000 random frames");
    printf("random input: 400,000 frames, no crash\n");
    lp0_minute_t mi = {0}; /* the log holds the average of the minute, not its last second */
    CHECK(lp0_minute_take(&mi) == 0, "a minute without a pulse");
    for (int i = 0; i < 60; i++)
        lp0_minute_push(&mi, i < 20 ? 0 : i < 40 ? 500 : 601);
    uint16_t av = lp0_minute_take(&mi);
    CHECK(av == 551, "average of the seconds with a pulse: %d", av);
    CHECK(lp0_minute_take(&mi) == 0, "the next minute starts empty");
    worn_test();
    printf("%d checks, %d failed\n", all, bad);
    return bad != 0;
}
