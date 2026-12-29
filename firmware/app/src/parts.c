/* The small parts on the shared I2C wires: skin temperature, gauge, motor, lights, and the GreenPAK, which listens there too.
 * parts_init() starts their drivers, one by one: before main, all of them on stuck wires would nearly use up the watchdog's 4 s. One
 * bad moment then would cost a part until the next restart, and a motor that is missing means an alarm nobody feels. So a driver that
 * did not start is tried again, by parts_tick() and before every buzz.
 * Motor and lights hang on the cell itself: a dip there can reset them while the processor runs on. So their settings are compared
 * each time they wake up, and written again if they are gone. */
#include "app.h"
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/logging/log.h>
#include <zephyr/pm/device.h>
LOG_MODULE_REGISTER(parts, LOG_LEVEL_INF);
#define SET 6
static const struct device *const dev[PART_COUNT] = {DEVICE_DT_GET(DT_ALIAS(skin_temp)), DEVICE_DT_GET(DT_ALIAS(gauge)),
                                                     DEVICE_DT_GET(DT_ALIAS(haptic)), DEVICE_DT_GET(DT_ALIAS(light))},
                         *const wires = DEVICE_DT_GET(DT_NODELABEL(i2c5));
static const struct i2c_dt_spec at[2] = {I2C_DT_SPEC_GET(DT_ALIAS(haptic)), I2C_DT_SPEC_GET(DT_ALIAS(light))};
/* DRV2605L: rated voltage, clamp, kind of motor, control 3. LP5562: four currents, clock, who drives each light */
static const uint8_t reg[2][SET] = {{0x16, 0x17, 0x1A, 0x1D}, {0x05, 0x06, 0x07, 0x0F, 0x08, 0x70}}, regs[2] = {4, 6};
/* at[]/reg[]/regs[] above are indexed by (part - PART_MOTOR): PART_LIGHTS must stay right after PART_MOTOR */
BUILD_ASSERT(PART_LIGHTS - PART_MOTOR == 1, "at[]/reg[]/regs[] assume motor then lights, in that order");
static uint8_t val[2][SET];
static bool known[2]; /* val holds what the driver has set */
/* If a part holds the wires down, every request takes the 500 ms of i2c_ambiq.c or more and fails. A few of them in one turn, and the pulse
 * is gone, a few more and the watchdog bites. So the first one closes this gate for all */
static bool stuck;
void parts_asked(int64_t since) {
    stuck |= k_uptime_get() - since >= 400;
}
bool parts_wires(void) {
    return !stuck;
}
bool part_ok(int p) {
    return !stuck && device_is_ready(dev[p]);
}
/* True = now: 10 s after it went wrong, then after a minute, after 10, then every hour */
bool retry(retry_t *r, bool bad, bool hold, uint32_t now) {
    static const uint32_t wait[] = {10000, 60000, 600000, 3600000};
    if (!bad || !r->was) {
        if (!bad && r->was) {
            r->at = now; /* works again. What fails every few seconds must not start over with 10 s each time */
        } else if (!bad && now - r->at > 600000) {
            r->n = 0;
        } else if (bad) {
            r->at = now;
        }
        r->was = bad;
        return false;
    }
    if (now - r->at < wait[r->n] || hold) {
        return false;
    }
    r->at = now;
    r->n += r->n < 3;
    return true;
}
static void settings(int k) { /* remembers them, or puts them back */
    for (int i = 0; i < regs[k] && !stuck; i++) {
        int64_t t = k_uptime_get();
        uint8_t v;
        int e = i2c_reg_read_byte_dt(&at[k], reg[k][i], &v);
        parts_asked(t);
        if (e) {
            return;
        }
        if (!known[k]) {
            val[k][i] = v;
        } else if (v != val[k][i]) {
            LOG_WRN("part %d has started again by itself", k);
            i2c_reg_write_byte_dt(&at[k], reg[k][i], val[k][i]);
        }
        known[k] |= i == regs[k] - 1;
    }
}
bool part_awake(int p, bool on) { /* true = it is in the state asked for */
    if (!part_ok(p)) {
        return false;
    }
    int64_t t = k_uptime_get();
    int e = pm_device_action_run(dev[p], on ? PM_DEVICE_ACTION_RESUME : PM_DEVICE_ACTION_SUSPEND);
    parts_asked(t);
    if (!e && on) {
        settings(p - PART_MOTOR);
    }
    return !e || e == -EALREADY;
}
bool part_start(int p) {
    if (stuck) {
        stuck = i2c_recover_bus(wires) != 0;
    }
    if (part_ok(p)) {
        return true;
    }
    if (stuck) {
        return false;
    }
    int64_t t = k_uptime_get();
    int e = device_init(dev[p]); /* the motor's takes 0.1 s */
    if (e) {
        parts_asked(t);
        return false;
    }
    LOG_WRN("part %d works again", p);
    if (p >= PART_MOTOR) {
        settings(p - PART_MOTOR);
        part_awake(p, false);
    }
    return true;
}
/* The GreenPAK. Pin 12 says "no signs of life from the processor": while this loop runs that means a broken wire. And register 0xCB
 * holds the version of its file: a blank chip never lets the light on, and nobody would know why */
#define GPAK_ADDR 0x08
#define GPAK_VERSION 1 /* electronics/greenpak, as in loop0_greenpak_image.h */
static const struct gpio_dt_spec tripped = GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), supervisor_irq_gpios);
static uint8_t guard_asks;
static bool guard_known;
static uint32_t guard_ok_at;
bool parts_guard_bad(uint32_t now) {
    return now - guard_ok_at > 3000 || (!guard_known && guard_asks >= 5);
}
static void guard(uint32_t now) {
    if (gpio_pin_get_dt(&tripped) != 1) {
        guard_ok_at = now;
    }
    if (!guard_known && !stuck && guard_asks < 5 && now > guard_asks * 10000u + 2000) {
        int64_t t = k_uptime_get();
        uint8_t v = 0;
        guard_known = !i2c_reg_read_byte(wires, GPAK_ADDR, 0xCB, &v) && v == GPAK_VERSION;
        parts_asked(t);
        guard_asks++;
    }
}
void parts_init(void) {
    gpio_pin_configure_dt(&tripped, GPIO_INPUT);
    guard_ok_at = k_uptime_get_32();
    for (int p = 0; p < PART_COUNT; p++) {
        if (!stuck && !device_is_ready(dev[p])) {
            int64_t t = k_uptime_get();
            device_init(dev[p]);
            parts_asked(t);
            dog_feed();
        }
        if (p >= PART_MOTOR && part_ok(p)) {
            settings(p - PART_MOTOR);
            part_awake(p, false);
        }
    }
}
void parts_tick(uint32_t now, bool hold) {
    static retry_t w, r[PART_COUNT];
    guard(now);
    if (retry(&w, stuck, hold, now)) {
        stuck = i2c_recover_bus(wires) != 0;
    }
    for (int p = 0; p < PART_COUNT; p++) {
        if (retry(&r[p], !device_is_ready(dev[p]), hold || stuck, now)) {
            part_start(p);
            return; /* one a turn */
        }
    }
}
