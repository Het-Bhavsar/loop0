/* The band's real main loop, app/src/main.c, on a computer: made-up light, motion, power and phone, and made-up time.
 * Each case is a band of its own, from its first start. */
#include "sim.h"
#define main band_main
#define f_read band_read /* sim.h has its own */
#define f_write band_write
#define f_erase band_erase
#include "../app/src/main.c"
#undef main
#undef f_read
#undef f_write
#undef f_erase
#include "../drivers/bq21061.h"
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#define CHECK(c, ...)                                                                                                  \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s, line %d, at %.1f s: ", title, __LINE__, ms / 1000.);                                      \
            printf(__VA_ARGS__);                                                                                       \
            puts("");                                                                                                  \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)
const struct device devs[DEV_COUNT] = {{0}, {1}, {2}, {3}, {4}, {5}};
static const char *title;
static int64_t ms;
/* the world */
static bool skin, shaking, pack, finger, sensor_dead, sensor_missing;
/* what the band did */
static bool supply, chip_on, ecg_mode, red_mode, motor = true, lamps = true; /* Zephyr starts both drivers awake */
static int64_t play_until = -1, played;
static uint8_t lamp[4];
static bool tapped;
static int64_t lit_ms, chip_t0, ecg_n0;
static int vitals, ecg_frames, blood, moves, forgot;
static int64_t start_at; /* uptime when the case begins */
static bool temp_dead;
static int flash_changes;
static uint8_t replies[256];
static void (*script)(void); /* called every 40 ms, before the band's turn */
static jmp_buf out;
/* time */
int64_t k_uptime_get(void) { return ms; }
uint32_t k_uptime_get_32(void) { return (uint32_t)ms; }
int32_t k_msleep(int32_t n) {
    ms += n;
    return 0;
}
int32_t k_sleep(k_timeout_t t) {
    if (supply && chip_on)
        lit_ms += t.abs_ms > ms ? t.abs_ms - ms : 0;
    ms = t.abs_ms > ms ? t.abs_ms : ms;
    script();
    return 0;
}
int k_mutex_lock(struct k_mutex *m, k_timeout_t t) {
    (void)t;
    return m->held++;
}
int k_mutex_unlock(struct k_mutex *m) { return m->held--, 0; }
void say(const char *f, ...) { (void)f; }
/* small parts */
bool device_is_ready(const struct device *d) { return d != NULL; }
int flash_read(const struct device *d, long a, void *b, size_t n) { return (void)d, a + n > FSIZE ? (memset(b, 0xFF, n), 0) : f_read((uint32_t)a, b, n); }
int flash_write(const struct device *d, long a, const void *b, size_t n) { return (void)d, flash_changes++, FLASH.write((uint32_t)a, b, n); }
int flash_erase(const struct device *d, long a, size_t n) { return (void)d, (void)n, flash_changes++, FLASH.erase((uint32_t)a); }
int led_set_brightness(const struct device *d, uint32_t ch, uint8_t pct) {
    (void)d;
    CHECK(lamps, "a light was set while its driver sleeps");
    return lamp[ch] = pct, 0;
}
int pm_device_action_run(const struct device *d, enum pm_device_action a) {
    bool on = a == PM_DEVICE_ACTION_RESUME, *w = d->id == DEV_haptic ? &motor : &lamps;
    CHECK(d->id == DEV_haptic || d->id == DEV_light, "wrong part put to sleep");
    if (*w == on)
        return -EALREADY;
    if (d->id == DEV_haptic && !on)
        CHECK(ms >= play_until, "the buzz was cut off");
    if (d->id == DEV_light && !on)
        CHECK(!lamp[0] && !lamp[1] && !lamp[2] && !lamp[3], "the lights went out by themselves");
    return *w = on, 0;
}
int i2c_reg_read_byte_dt(const struct i2c_dt_spec *b, uint8_t reg, uint8_t *v) {
    CHECK(b->dev->id == DEV_haptic && reg == 0x0C, "wrong register");
    return *v = ms < play_until, 0;
}
int sensor_sample_fetch(const struct device *d) { return (void)d, temp_dead ? -EIO : 0; }
int sensor_channel_get(const struct device *d, enum sensor_channel c, struct sensor_value *v) { return (void)d, (void)c, v->val1 = skin ? 33 : 24, v->val2 = 0, 0; }
double sensor_value_to_double(const struct sensor_value *v) { return v->val1; }
int fuel_gauge_get_prop(const struct device *d, int p, union fuel_gauge_prop_val *v) { return (void)d, (void)p, v->relative_state_of_charge_pct = (uint8_t)(90 - (ms - start_at) / 600000), 0; }
int drv2605_haptic_config(const struct device *d, int s, const union drv2605_config_data *c) { return (void)d, (void)s, (void)c, 0; }
int haptics_start_output(const struct device *d) {
    (void)d;
    CHECK(motor, "buzz on a sleeping motor driver");
    return play_until = ms + 2300, played++, 0;
}
int wdt_install_timeout(const struct device *d, const struct wdt_timeout_cfg *c) { return (void)d, (void)c, 0; }
int wdt_setup(const struct device *d, uint8_t o) { return (void)d, (void)o, 0; }
int wdt_feed(const struct device *d, int ch) { return (void)d, (void)ch, 0; }
/* power */
int power_init(void) { return 0; }
bool power_charging(void) { return pack; }
/* the charger chip, only its registers. Its watchdog is in test_bq21061.c */
static uint8_t bq_reg[256];
static int bq_w(void *a, uint8_t reg, uint8_t v) {
    (void)a;
    bq_reg[reg] = v;
    return 0;
}
static int bq_r(void *a, uint8_t reg, uint8_t *v) {
    (void)a;
    *v = bq_reg[reg];
    return 0;
}
static lp0_bq_t bq = {.write = bq_w, .read = bq_r, .ma = 65, .mv = 4200};
int power_charge_tick(uint32_t now, bool on, int16_t temp) { return lp0_bq_tick(&bq, now, on, temp); }
bool power_quiet(uint32_t now) { return lp0_bq_quiet(&bq, now); }
void power_leds(bool on) {
    CHECK(on || !chip_on || sensor_dead || sensor_missing, "the supply went before the sensor stopped");
    supply = on;
}
void power_kick(void) {}
/* motion */
int imu_init(void) { return 0; }
bool imu_double_tap(void) {
    bool t = tapped;
    return tapped = false, t;
}
bool imu_take(float g[3]) {
    for (int a = 0; a < 3; a++)
        g[a] = (a == 2) + (shaking ? 0.2f : 0.003f) * gauss();
    return true;
}
/* the light sensor */
int afe_init(void) { return chip_on = !sensor_missing, sensor_missing ? -EIO : 0; }
bool afe_simulated(void) { return false; }
int afe_light(bool on) {
    CHECK(supply, "the sensor was switched without its LED supply");
    chip_on = on;
    chip_t0 = ms;
    return 0;
}
int afe_ppg(float *green) {
    static heart_t h;
    heart(&h, 0.04, 62, 35);
    if (sensor_dead || !chip_on)
        return -EIO;
    *green = 200000 + 60 * gauss() - (skin && !pack && ms - chip_t0 > 8000 ? 1500 * ppg_wave(SINCE(h, 62)) : 0);
    return 0;
}
int afe_ecg(bool on) {
    CHECK(!on || (supply && chip_on), "ECG started on a sleeping sensor");
    return ecg_mode = on, ecg_n0 = ms, 0;
}
int afe_ecg_read(int16_t *uv, int max) {
    int n = ecg_mode && chip_on && supply && max >= 10 ? 10 : 0;
    memset(uv, 0, n * sizeof *uv);
    return n;
}
int afe_contact(void) { return ecg_mode && finger; }
void afe_on_charger(bool c) { (void)c; }
int afe_spo2(bool on) {
    CHECK(!on || (supply && chip_on), "blood oxygen started on a sleeping sensor");
    return red_mode = on, 0;
}
int afe_red_ir(float v[2]) { return v[0] = 150000, v[1] = 180000, red_mode ? 0 : -EAGAIN; }
lp0_raw_t *raw_init(void) { return NULL; }
/* the phone */
int ble_init(lp0_dev_t *d, struct k_mutex *m) { return (void)d, (void)m, 0; }
bool ble_room(lp0_dev_t *d) { return (void)d, true; }
bool ble_pairing(void) { return false; }
bool ble_paired(void) { return true; }
bool ble_forget(void) { return ++forgot; }
void ble_tick(void) {}
void update_init(lp0_dev_t *d) { (void)d; }
void update_tick(uint32_t now, bool phone) { (void)now, (void)phone; }
void ble_standard(uint16_t b, uint8_t p) { (void)b, (void)p; }
void ble_send(lp0_dev_t *d, const uint8_t *f, size_t n) {
    (void)d, (void)n;
    if (f[0] == LP0_EVT_VITALS) {
        vitals++;
    }
    ecg_frames += f[0] == LP0_EVT_ECG;
    blood += f[0] == LP0_EVT_SPO2;
    moves += f[0] == LP0_EVT_MOTION && f[2] == LP0_MOTION_EVENT_SIZE;
    if (f[0] & LP0_REPLY)
        replies[f[0] & 0x7F] = f[3];
}
static void phone(uint8_t cmd, const uint8_t *p, uint8_t n) {
    uint8_t b[64];
    replies[cmd] = 0xEE;
    band.now_ms = (uint32_t)ms;
    lp0_receive(&band, b, lp0_frame(b, cmd, 1, p, n));
}
#define AT(s) (ms / 40 == (int64_t)((s) * 1000) / 40)
#define END longjmp(out, 1)
static lp0_log_record_t newest(void) {
    lp0_log_record_t r = {0};
    CHECK(logbook.next > 0 && !lp0_log_get(&logbook, logbook.next - 1, &r), "no minute in the log");
    return r;
}
static void table(void) { /* left on a table for two hours, then worn */
    static int64_t at;
    if (AT(170))
        CHECK(chip_on && supply, "the light gets three minutes");
    if (AT(200))
        CHECK(!chip_on && !supply, "the light and its supply are off");
    if (AT(200))
        at = lit_ms;
    if (AT(7200)) {
        double share = (lit_ms - at) / 70000.;
        printf("main loop, two hours on a table: light on for %.0f %%\n", share);
        CHECK(share < 15, "rests, on for %.0f %%", share);
        lp0_log_record_t r = newest();
        CHECK(logbook.next >= 119, "%u minutes in the log", logbook.next);
        CHECK(!(r.flags & LP0_FLAG_WORN) && !r.hr_x10, "not worn");
        CHECK(ms / 1000 - r.time < 62, "the clock in the log stands still at %u", r.time);
        CHECK(band.info.battery_pct <= 79, "the battery figure stands still at %d", band.info.battery_pct);
        CHECK(!(band.info.flags & LP0_FLAG_SENSOR_FAULT), "resting is no fault");
        skin = shaking = true;
    }
    if (AT(7200.2))
        CHECK(chip_on && supply, "picked up: on at once");
    if (AT(7205))
        shaking = false;
    if (AT(7235))
        CHECK(band.info.flags & LP0_FLAG_WORN, "a pulse within half a minute");
    if (ms > 7300000)
        CHECK(chip_on && supply, "stays on while worn");
    if (AT(9000))
        END;
}
static void ecg_from_rest(void) {
    uint8_t len = 10;
    if (AT(250)) {
        CHECK(!chip_on, "resting");
        phone(LP0_CMD_ECG_START, &len, 1);
        CHECK(replies[LP0_CMD_ECG_START] == LP0_ST_OK, "ECG refused: %d", replies[LP0_CMD_ECG_START]);
    }
    if (AT(253))
        finger = true;
    if (AT(270)) {
        CHECK(ecg_frames > 70, "10 s of ECG, got %d frames", ecg_frames);
        phone(LP0_CMD_SPO2_START, NULL, 0);
        CHECK(replies[LP0_CMD_SPO2_START] == LP0_ST_OK, "blood oxygen refused");
    }
    if (AT(1200)) {
        CHECK(blood > 0, "blood oxygen answered");
        CHECK(!band.spo2_on && !chip_on && !supply, "rests again afterwards");
        END;
    }
}
static void watched(void) { /* the app shows live values */
    uint8_t on = LP0_STREAM_VITALS, off = 0;
    static int was;
    if (AT(250)) {
        CHECK(!chip_on, "resting");
        phone(LP0_CMD_STREAM, &on, 1);
    }
    if (AT(250.1))
        CHECK(chip_on && supply, "on for the app");
    if (AT(1000)) {
        CHECK(chip_on && vitals > 700, "stays on while someone looks, %d values", vitals);
        phone(LP0_CMD_STREAM, &off, 1);
        was = vitals;
    }
    if (AT(1200)) {
        CHECK(!chip_on && vitals == was, "rests when they stop");
        END;
    }
}
static void charger(void) {
    if (AT(250)) {
        CHECK(!chip_on, "resting");
        pack = true;
    }
    if (AT(250.2) || AT(3000))
        CHECK(chip_on, "runs on the charger, so it can learn the untouched level");
    if (AT(3000))
        pack = false;
    if (AT(3300)) {
        CHECK(!chip_on && !supply, "rests after the charger");
        END;
    }
}
static void put_on_pack(void) { /* the pack looks for metal first: the band must draw next to nothing */
    uint8_t buzz = 1;
    if (AT(20)) {
        bq_reg[0x13] = 8;
        tapped = true; /* the battery shows, and the band goes on the pack */
    }
    if (AT(21)) {
        CHECK(lamps, "lights before");
        pack = true;
    }
    if (AT(22))
        phone(LP0_CMD_HAPTIC, &buzz, 1);
    if (ms > 21080 && ms < 24400) {
        CHECK(!(lamp[0] | lamp[1] | lamp[2] | lamp[3]), "dark on the pack");
        CHECK(!played, "the motor waits");
        CHECK(bq_reg[0x13] == 8, "10 mA until the pack has looked");
    }
    if (AT(25)) {
        CHECK(bq_reg[0x13] == 52 && bq_reg[0x12] == 60, "then 65 mA to 4.2 V");
        CHECK(lamps, "and the charging lights");
        phone(LP0_CMD_HAPTIC, &buzz, 1);
    }
    if (AT(26)) {
        CHECK(played == 1, "the motor works again");
        END;
    }
}
static void hot_or_blind(void) { /* the charging current follows the temperature, and a dead sensor counts as hot */
    if (AT(5)) {
        skin = pack = true; /* 33 C */
        bq_reg[0x13] = 52;  /* the chip still knows the current of the last time */
    }
    if (AT(6))
        CHECK(bq_reg[0x13] == 8, "10 mA from the first moment on the pack");
    if (AT(20))
        CHECK(bq_reg[0x13] == 52 && bq_reg[0x65] == 0x39, "full current, not above 45 C");
    if (AT(30))
        temp_dead = true;
    if (AT(75)) {
        CHECK(bq_reg[0x13] == 8, "no temperature: 10 mA, got code %d", bq_reg[0x13]);
        CHECK(band.info.flags & LP0_FLAG_CHARGING, "still charging");
        END;
    }
}
static void minute_on_pack(void) { /* a minute ends while the pack looks for metal: writing would draw current */
    static int before;
    if (AT(58.5))
        pack = true;
    if (AT(58.6))
        before = flash_changes;
    if (AT(61.8))
        CHECK(flash_changes == before, "nothing is written in the quiet seconds");
    if (AT(63)) {
        CHECK(flash_changes > before && logbook.next == 1, "the minute is written afterwards");
        END;
    }
}
static void motion_stream(void) {
    uint8_t on = LP0_STREAM_MOTION, stop = 0;
    if (AT(250))
        phone(LP0_CMD_STREAM, &on, 1);
    if (AT(260)) {
        CHECK(moves > 240 && moves < 260, "25 a second, got %d in 10 s", moves);
        CHECK(!chip_on, "the light goes on resting");
        phone(LP0_CMD_STREAM, &stop, 1);
        phone(LP0_CMD_ECG_STOP, NULL, 0); /* nothing runs */
        CHECK(replies[LP0_CMD_ECG_STOP] == LP0_ST_OK && !ecg_n0, "a stop without a start touches nothing");
        END;
    }
}
static void forget(void) { /* only on the charger, and only four quick double taps */
    for (int i = 0; i < 6; i++)
        if (AT(10 + i))
            tapped = true;
    if (AT(20)) {
        CHECK(!forgot, "never on the wrist");
        pack = true;
    }
    for (int i = 0; i < 5; i++)
        if (AT(30 + 4 * i))
            tapped = true;
    if (AT(60))
        CHECK(!forgot, "not with slow taps");
    for (int i = 0; i < 4; i++)
        if (AT(80 + 2 * i))
            tapped = true;
    if (AT(87)) {
        CHECK(forgot == 1 && lamps && lamp[0] == 100 && lamp[3] == 100, "forgotten, and the lights say so");
        CHECK(played == 1, "and it buzzes");
        END;
    }
}
static void clock_wrap(void) { /* the short clock begins again after 49.7 days: the time of day must not */
    static uint32_t at;
    uint8_t p[6] = {0}, al[5] = {0};
    if (AT((start_at + 5000) / 1000.)) {
        uint32_t t = 1800000000;
        memcpy(p, &t, 4); /* little-endian, like the band */
        phone(LP0_CMD_SET_TIME, p, 6);
        at = t + 120;
        memcpy(al, &at, 4);
        al[4] = 1;
        band.unix_s = t;
        phone(LP0_CMD_ALARM, al, 5);
        CHECK(replies[LP0_CMD_ALARM] == LP0_ST_OK, "alarm set");
    }
    if (AT((start_at + 100000) / 1000.)) {
        CHECK((uint32_t)ms < 100000, "the short clock has begun again");
        CHECK(band.unix_s == 1800000095, "the time of day is %u", band.unix_s);
        CHECK(band.info.uptime_s > 4294967, "uptime goes on");
        CHECK(newest().time >= 1800000000, "and the log's");
    }
    if (AT((start_at + 130000) / 1000.)) {
        CHECK(played > 0, "the alarm rings");
        END;
    }
}
static void broken(void) { /* the sensor stops answering while it is worn */
    if (ms < 1000)
        skin = true;
    if (AT(60)) {
        CHECK(band.info.flags & LP0_FLAG_WORN, "worn");
        sensor_dead = true;
    }
    if (AT(65)) {
        CHECK(!supply && (band.info.flags & LP0_FLAG_SENSOR_FAULT), "the phone is told within 5 s");
        CHECK(!(band.info.flags & LP0_FLAG_WORN), "and no old pulse stands");
        uint8_t len = 30;
        phone(LP0_CMD_ECG_START, &len, 1);
        CHECK(replies[LP0_CMD_ECG_START] == LP0_ST_NO_SENSOR, "an ECG says the sensor is out: %d", replies[LP0_CMD_ECG_START]);
        phone(LP0_CMD_SPO2_START, NULL, 0);
        CHECK(replies[LP0_CMD_SPO2_START] == LP0_ST_NO_SENSOR, "blood oxygen too: %d", replies[LP0_CMD_SPO2_START]);
        shaking = true;
    }
    if (ms > 65000)
        CHECK(!supply, "never switched on again");
    if (AT(1000)) {
        CHECK(ms / 1000 - newest().time < 62, "the log goes on");
        END;
    }
}
static void drivers(void) { /* motor and light driver sleep unless they are needed */
    uint8_t buzz = 1;
    if (AT(10))
        CHECK(!motor && !lamps, "asleep: motor %d, lights %d", !motor, !lamps);
    if (AT(20))
        phone(LP0_CMD_HAPTIC, &buzz, 1);
    if (AT(21))
        CHECK(played == 1 && motor, "buzzes");
    if (AT(22))
        phone(LP0_CMD_HAPTIC, &buzz, 1); /* again before the first has ended */
    if (AT(26))
        CHECK(played == 2 && !motor, "asleep again within 2 s");
    if (AT(30))
        tapped = true;
    if (AT(31))
        CHECK(lamps && (lamp[0] | lamp[1] | lamp[2] | lamp[3]), "a double tap shows the battery");
    if (AT(37)) {
        CHECK(!lamps && !motor, "asleep after the battery was shown");
        pack = true;
    }
    if (AT(60)) {
        CHECK(lamps, "lights on the charger");
        pack = false;
    }
    if (AT(80)) {
        CHECK(!lamps && !motor, "asleep after the charger");
        END;
    }
}
static void missing(void) { /* the sensor was never there */
    shaking = true;
    if (AT(5)) {
        CHECK(!supply && (band.info.flags & LP0_FLAG_SENSOR_FAULT), "the phone is told");
        END;
    }
}
static int play(const char *t, void (*s)(void)) {
    fflush(stdout);
    pid_t p = fork();
    if (!p) {
        title = t;
        script = s;
        sensor_missing = s == missing;
        if (s == clock_wrap)
            ms = start_at = 4294967296 / 40 * 40 - 60000;
        memset(fl, 0xFF, sizeof fl);
        if (!setjmp(out))
            band_main();
        fflush(stdout);
        _exit(0);
    }
    int st;
    waitpid(p, &st, 0);
    return st != 0;
}
int main(void) {
    int bad = play("table", table) + play("ECG from rest", ecg_from_rest) + play("watched", watched) + play("charger", charger) + play("put on the pack", put_on_pack) +
              play("broken sensor", broken) + play("missing sensor", missing) + play("motor and lights", drivers) + play("charging heat", hot_or_blind) + play("minute on the pack", minute_on_pack) +
              play("motion stream", motion_stream) + play("forget the phone", forget) + play("clock after 49.7 days", clock_wrap);
    printf("main loop: %d of 13 cases failed\n", bad);
    return bad != 0;
}
