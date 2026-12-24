#include "app.h"
#include <math.h>
#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/fuel_gauge.h>
#include <zephyr/drivers/haptics.h>
#include <zephyr/drivers/haptics/drv2605.h>
#include <zephyr/drivers/led.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(loop0, LOG_LEVEL_INF);
#define DEV(a) DEVICE_DT_GET(DT_ALIAS(a))
static const struct device *const temp = DEV(skin_temp), *const gauge = DEV(gauge),
                                  *const hapt = DEV(haptic), *const light = DEV(light),
                                  *const nor = DEV(log_flash), *const wdt = DEV(watchdog0);
static int f_read(uint32_t a, void *b, size_t n) {
    return flash_read(nor, a, b, n);
}
static int f_write(uint32_t a, const void *b, size_t n) {
    return flash_write(nor, a, b, n);
}
static int f_erase(uint32_t a) {
    return flash_erase(nor, a, 4096);
}
static const lp0_flash_t flash = {f_read, f_write, f_erase, 8u << 20, 4096};
static lp0_ppg_t ppg;
static lp0_motion_t motion;
static lp0_clean_t clean;
static lp0_hrv_t hrv;
static lp0_sleep_t rest;
static lp0_log_t logbook;
static lp0_safety_t safety;
static lp0_dev_t band;
static lp0_raw_t *raw; /* NULL = no raw log */
static K_MUTEX_DEFINE(lock);
static uint32_t t0; /* unix time at boot */
/* The four lights. The main loop decides what they show; a command from the phone wins until it runs out. */
static uint8_t bar_now[4], bar_app[4], bar_mode;
static uint32_t bar_t0, bar_app_until, bar_show_until, bar_ready_until, bar_low_at;
static bool bar_app_on, bar_show_on, bar_ready_on;
static void bar_put(const uint8_t v[4]) {
    if (!device_is_ready(light) || !memcmp(v, bar_now, 4)) {
        return;
    }
    static const uint8_t ch[4] = {2, 1, 0, 3}; /* the driver counts blue, green, red, white; our lights sit on R, G, B, W */
    for (int i = 0; i < 4; i++) {
        led_set_brightness(light, ch[i], v[i]);
    }
    memcpy(bar_now, v, 4);
}
static bool running(bool *on, uint32_t until, uint32_t now) {
    return *on = *on && (int32_t)(now - until) < 0;
}
static void bar_tick(uint32_t now, uint8_t pct) {
    static bool was_charging;
    uint8_t v[4], m = LP0_BAR_OFF;
    if (was_charging && !safety.charging) { /* off the charger: all four, then the battery */
        bar_ready_on = bar_show_on = true;
        bar_ready_until = now + 2000;
        bar_show_until = now + 5000;
    }
    was_charging = safety.charging;
    if (running(&bar_app_on, bar_app_until, now)) {
        bar_put(bar_app);
        return;
    }
    if (safety.ecg_phase) {
        m = LP0_BAR_ECG;
    } else if (ble_pairing()) {
        m = LP0_BAR_PAIR;
    } else if (safety.charging) {
        m = LP0_BAR_CHARGING;
    } else if (running(&bar_ready_on, bar_ready_until, now)) {
        m = LP0_BAR_READY;
    } else if (running(&bar_show_on, bar_show_until, now)) {
        m = LP0_BAR_BATTERY;
    } else if (pct && pct < 10) { /* 0 means the gauge has not answered */
        m = LP0_BAR_LOW;
        if (now - bar_low_at > 60000) {
            bar_low_at = bar_t0 = now;
        }
    }
    if (m != bar_mode) {
        bar_mode = m;
        bar_t0 = now;
    }
    lp0_bar(m, pct, now - bar_t0, v);
    bar_put(v);
}
static int do_light(lp0_dev_t *d, const uint8_t level[4], uint16_t ms) {
    if (!device_is_ready(light)) {
        return -1;
    }
    for (int i = 0; i < 4; i++) {
        bar_app[i] = level[i] * 100 / 255;
    }
    bar_app_on = true;
    bar_app_until = d->now_ms + MIN(ms, 5000);
    return 0;
}
static int do_battery(lp0_dev_t *d) {
    if (!device_is_ready(light)) {
        return -1;
    }
    bar_show_on = true;
    bar_show_until = d->now_ms + 3000;
    return 0;
}
static int do_contact(lp0_dev_t *d) {
    ARG_UNUSED(d);
    return afe_contact();
}
static int do_haptic(lp0_dev_t *d, uint8_t effect) {
    ARG_UNUSED(d);
    if (!device_is_ready(hapt)) {
        return -1;
    }
    static struct drv2605_rom_data rom;
    rom = (struct drv2605_rom_data){
        .trigger = DRV2605_MODE_INTERNAL_TRIGGER, .library = DRV2605_LIBRARY_LRA, .seq_regs = {effect, 0}};
    union drv2605_config_data c = {.rom_data = &rom};
    return drv2605_haptic_config(hapt, DRV2605_HAPTICS_SOURCE_ROM, &c) || haptics_start_output(hapt) ? -1 : 0;
}
static int do_ecg(lp0_dev_t *d, bool on) {
    ARG_UNUSED(d);
    return afe_ecg(on);
}
static void do_time(lp0_dev_t *d, uint32_t u, int16_t tz) {
    ARG_UNUSED(d);
    ARG_UNUSED(tz);
    t0 = u - k_uptime_get_32() / 1000;
    if (raw) {
        raw->epoch = t0;
    }
}
int main(void) {
    int e = power_init();
    if (e) {
        LOG_ERR("power pins %d", e);
    }
    /* a hang longer than 4 s resets the chip; the GreenPAK watches from outside as well */
    struct wdt_timeout_cfg w = {.window = {0, 4000}, .flags = WDT_FLAG_RESET_SOC};
    int ch = device_is_ready(wdt) ? wdt_install_timeout(wdt, &w) : -1;
    if (ch >= 0) {
        wdt_setup(wdt, 0);
    }
    lp0_ppg_init(&ppg);
    lp0_sleep_reset(&rest);
    imu_init();
    bool log_ok = device_is_ready(nor) && lp0_log_open(&logbook, &flash) == 0;
    raw = raw_init();
    power_leds(true); /* the front end wants its LED supply present; its own LED drivers are still off */
    k_msleep(5);
    bool afe_ok = afe_init() == 0;
    if (!afe_ok) {
        power_leds(false);
    }
    band = (lp0_dev_t){.send = ble_send,
                       .haptic = do_haptic,
                       .light = do_light,
                       .battery = do_battery,
                       .contact = do_contact,
                       .ecg = do_ecg,
                       .set_time = do_time,
                       .room = ble_room,
                       .log = log_ok ? &logbook : NULL,
                       .raw = raw,
                       .safety = &safety};
    band.info.fw_minor = 6;
    /* E6: a load switch raises the radio's supply slowly (Ambiq ERR125). Give it 10 ms from power-up at the very least */
    k_msleep(20);
    e = ble_init(&band, &lock);
    LOG_INF("radio %d, log %d, raw log %d, front end %d%s", e, log_ok, raw != NULL, afe_ok,
            afe_simulated() ? " (simulated signals)" : "");
    if (afe_ok) {
        safety.led_on = true;
        safety.led_since = safety.last_frame = k_uptime_get_32();
    }
    uint32_t tick = 0, steps0 = 0;
    bool ecg_was = false, charging_was = false;
    int16_t ecg[64];
    int en = 0;
    lp0_vitals_t v = {0};
    lp0_charge_t charge = {0};
    for (int64_t next = k_uptime_get();; next += 1000 / LP0_PPG_HZ) {
        k_sleep(K_TIMEOUT_ABS_MS(next));
        k_mutex_lock(&lock, K_FOREVER);
        uint32_t now = k_uptime_get_32();
        band.now_ms = now;
        tick++;
        bool led_was = safety.led_on;
        lp0_safety_tick(&safety, now, power_charging());
        if (led_was && !safety.led_on) {
            power_leds(false);
            LOG_ERR("front end stopped, LEDs off");
        }
        afe_on_charger(safety.charging);
        bool ecg_live = lp0_ecg_tick(&band); /* switches the ECG off when it must end */
        band.unix_s = t0 + now / 1000;
        lp0_alarm_tick(&band);
        bool stuck = lp0_charge_stuck(&charge, now, safety.charging, v.battery_pct);
        bar_tick(now, v.battery_pct);
        static float g[3]; /* the last known one, if the sensor misses a turn */
        if (imu_take(g)) {
            lp0_motion_push(&motion, g[0], g[1], g[2]);
            lp0_sleep_push(&rest, g, ppg.conf > 0.45f && safety.led_on);
            if (raw && !safety.charging) {
                lp0_raw_acc(raw, now, g[0], g[1], g[2]);
            }
        }
        if (safety.charging) {
            lp0_sleep_reset(&rest);
        }
        if (safety.charging || !safety.led_on) { /* no old number left standing */
            lp0_hrv_restart(&hrv);
            v.rmssd_ms = 0;
        }
        bool moving = motion.activity > 0.06f;
        float green;
        bool fresh = false;
        int got = safety.led_on ? afe_ppg(&green) : -EIO;
        if (got && got != -EAGAIN) {
            lp0_hrv_restart(&hrv); /* samples were lost */
        }
        if (got == 0) {
            safety.last_frame = now;
            fresh = lp0_ppg_push(&ppg, lp0_clean_push(&clean, green, g));
            /* beat times come from the light as measured: the motion filter would shift them */
            if (!safety.charging && lp0_hrv_push(&hrv, green, !moving && !clean.on, ppg.conf > 0.45f ? ppg.hr : 0)) {
                v.rmssd_ms = (uint16_t)lroundf(hrv.rmssd);
                if (band.stream & LP0_STREAM_VITALS) {
                    lp0_hrv_event_t q = {.time = band.unix_s,
                                   .hr_x10 = (uint16_t)(hrv.hr * 10),
                                   .rmssd_x10 = (uint16_t)(hrv.rmssd * 10),
                                   .sdnn_x10 = (uint16_t)(hrv.sdnn * 10),
                                   .pnn50 = (uint8_t)hrv.pnn50,
                                   .beats = hrv.beats,
                                   .good_pct = hrv.good_pct};
                    uint8_t b[LP0_HRV_EVENT_SIZE];
                    lp0_hrv_event_pack(&q, b);
                    lp0_event(&band, LP0_EVT_HRV, b, sizeof b);
                }
            }
            if (raw && !safety.charging) {
                lp0_raw_ppg(raw, now, (uint32_t)green);
            }
            if (band.stream & LP0_STREAM_PPG) {
                uint32_t q[2] = {now, (uint32_t)green};
                lp0_event(&band, LP0_EVT_PPG, (uint8_t *)q, 8);
            }
        }
        en += afe_ecg_read(ecg + en, ARRAY_SIZE(ecg) - en);
        if (!ecg_live) {
            en = 0;
        }
        if (en >= 32) {
            lp0_event(&band, LP0_EVT_ECG, (uint8_t *)ecg, 64);
            if (raw) { /* kept on the band too: a weak link no longer costs samples */
                lp0_raw_ecg(raw, now, ecg, 32);
            }
            en -= 32;
            memmove(ecg, ecg + 32, en * 2);
        }
        if (tick % (10 * LP0_PPG_HZ) == 1) {
            struct sensor_value t;
            union fuel_gauge_prop_val p;
            if (device_is_ready(temp) && !sensor_sample_fetch(temp) &&
                !sensor_channel_get(temp, SENSOR_CHAN_AMBIENT_TEMP, &t)) {
                v.temp_c100 = (int16_t)(sensor_value_to_double(&t) * 100);
            }
            if (device_is_ready(gauge) &&
                !fuel_gauge_get_prop(gauge, FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE_PCT, &p)) {
                v.battery_pct = p.relative_state_of_charge_pct;
            }
        }
        if (fresh) {
            v.time = t0 + now / 1000;
            v.hr_x10 = ppg.conf > 0.45f ? (uint16_t)(ppg.hr * 10) : 0;
            v.steps = motion.steps;
            v.confidence = (uint8_t)(ppg.conf * 100);
            v.flags = (safety.charging ? LP0_FLAG_CHARGING : 0) | (v.hr_x10 ? LP0_FLAG_WORN : 0) |
                      (moving ? LP0_FLAG_MOVING : 0) | (afe_simulated() ? LP0_FLAG_SIMULATED : 0) |
                      (safety.fault ? LP0_FLAG_SENSOR_FAULT : 0) | (stuck ? LP0_FLAG_NOT_CHARGING : 0) |
                      (rest.asleep && !safety.charging ? LP0_FLAG_ASLEEP : 0);
            band.info.flags = v.flags;
            band.info.battery_pct = v.battery_pct;
            band.info.uptime_s = now / 1000;
            if (band.stream & LP0_STREAM_VITALS) {
                uint8_t b[LP0_VITALS_SIZE];
                lp0_vitals_pack(&v, b);
                lp0_event(&band, LP0_EVT_VITALS, b, sizeof b);
            }
            ble_standard(v.hr_x10 / 10, v.battery_pct);
        }
        if (log_ok && tick % (60 * LP0_PPG_HZ) == 0) {
            lp0_log_record_t r = {.time = v.time,
                                  .hr_x10 = v.hr_x10,
                                  .rmssd_ms = v.rmssd_ms,
                                  .temp_c100 = v.temp_c100,
                                  .steps = (uint16_t)(motion.steps - steps0),
                                  .confidence = v.confidence,
                                  .flags = v.flags};
            steps0 = motion.steps;
            if (lp0_log_add(&logbook, &r)) {
                LOG_WRN("log write failed");
            }
        }
        if (raw) {
            if ((ecg_was && !ecg_live) || (safety.charging && !charging_was)) {
                lp0_raw_flush(raw);
            }
            lp0_raw_tick(raw);
            lp0_raw_pump(&band, 4);
        }
        ecg_was = ecg_live;
        charging_was = safety.charging;
        if (log_ok) {
            lp0_log_tick(&logbook);
        }
        lp0_log_pump(&band, 2);
        power_kick();
        if (ch >= 0) {
            wdt_feed(wdt, ch);
        }
        k_mutex_unlock(&lock);
    }
    return 0;
}
