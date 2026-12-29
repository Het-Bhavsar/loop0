/* Stand-ins for the few Zephyr calls in app/src/main.c, so that the band's real main loop runs on a computer. Time only
 * passes in k_sleep. Names and argument order as in Zephyr 4.5.1; what they do is in test_app.c. */
#pragma once
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define ARG_UNUSED(x) (void)(x)
#define BUILD_ASSERT(c, ...) _Static_assert(c, "" __VA_ARGS__)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define CLAMP(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
#define APP_VERSION_MAJOR 0
#define APP_VERSION_MINOR 12
struct device {
    int id;
};
enum { DEV_skin_temp, DEV_gauge, DEV_haptic, DEV_light, DEV_log_flash, DEV_watchdog0, DEV_i2c5, DEV_COUNT };
extern const struct device devs[DEV_COUNT];
#define DT_ALIAS(a) DEV_##a
#define DEVICE_DT_GET(n) (&devs[n])
#define DT_NODELABEL(a) DEV_##a
bool device_is_ready(const struct device *d);
int device_init(const struct device *d);
struct gpio_dt_spec {
    int pin;
};
#define DT_PATH(x) 0
#define GPIO_DT_SPEC_GET(n, p) {0} /* the only pin here: the GreenPAK's answer */
#define GPIO_INPUT 1
int gpio_pin_configure_dt(const struct gpio_dt_spec *p, int f);
int gpio_pin_get_dt(const struct gpio_dt_spec *p);
struct k_mutex {
    int held;
};
#define K_MUTEX_DEFINE(m) struct k_mutex m
typedef struct {
    int64_t abs_ms;
} k_timeout_t;
#define K_FOREVER ((k_timeout_t){-1})
#define K_TIMEOUT_ABS_MS(t) ((k_timeout_t){t})
int k_mutex_lock(struct k_mutex *m, k_timeout_t t);
int k_mutex_unlock(struct k_mutex *m);
int32_t k_sleep(k_timeout_t t);
int32_t k_msleep(int32_t ms);
int64_t k_uptime_get(void);
uint32_t k_uptime_get_32(void);
#define SYS_REBOOT_WARM 0
_Noreturn void sys_reboot(int type);
int flash_read(const struct device *d, long a, void *b, size_t n);
int flash_write(const struct device *d, long a, const void *b, size_t n);
int flash_erase(const struct device *d, long a, size_t n);
int led_set_brightness(const struct device *d, uint32_t ch, uint8_t pct);
struct sensor_value {
    int32_t val1, val2;
};
enum sensor_channel { SENSOR_CHAN_AMBIENT_TEMP };
int sensor_sample_fetch(const struct device *d);
int sensor_channel_get(const struct device *d, enum sensor_channel c, struct sensor_value *v);
double sensor_value_to_double(const struct sensor_value *v);
union fuel_gauge_prop_val {
    uint8_t relative_state_of_charge_pct;
};
enum { FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE_PCT };
int fuel_gauge_get_prop(const struct device *d, int p, union fuel_gauge_prop_val *v);
enum { DRV2605_MODE_INTERNAL_TRIGGER, DRV2605_LIBRARY_LRA, DRV2605_HAPTICS_SOURCE_ROM };
struct drv2605_rom_data {
    int trigger, library;
    uint8_t seq_regs[8];
};
union drv2605_config_data {
    struct drv2605_rom_data *rom_data;
};
int drv2605_haptic_config(const struct device *d, int s, const union drv2605_config_data *c);
int haptics_start_output(const struct device *d);
struct wdt_timeout_cfg {
    struct {
        uint32_t min, max;
    } window;
    void *callback;
    uint8_t flags;
};
#define WDT_FLAG_RESET_SOC 1
int wdt_install_timeout(const struct device *d, const struct wdt_timeout_cfg *c);
int wdt_setup(const struct device *d, uint8_t o);
int wdt_feed(const struct device *d, int ch);
struct i2c_dt_spec {
    const struct device *dev;
};
#define I2C_DT_SPEC_GET(n) {&devs[n]}
int i2c_reg_read_byte_dt(const struct i2c_dt_spec *b, uint8_t reg, uint8_t *v);
int i2c_reg_write_byte_dt(const struct i2c_dt_spec *b, uint8_t reg, uint8_t v);
int i2c_reg_read_byte(const struct device *d, uint16_t a, uint8_t reg, uint8_t *v);
int i2c_recover_bus(const struct device *d);
enum pm_device_action { PM_DEVICE_ACTION_SUSPEND, PM_DEVICE_ACTION_RESUME };
int pm_device_action_run(const struct device *d, enum pm_device_action a);
#define LOG_MODULE_REGISTER(...) extern const struct device devs[DEV_COUNT]
#define LOG_LEVEL_INF 3
void say(const char *f, ...);
#define LOG_ERR(...) say(__VA_ARGS__)
#define LOG_WRN(...) say(__VA_ARGS__)
#define LOG_INF(...) say(__VA_ARGS__)
