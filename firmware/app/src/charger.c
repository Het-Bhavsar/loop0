/* The BQ21061 charges with 10 mA until it is told more. How much more is set in CONFIG_LOOP0_CHARGE_MA, once the cell is chosen and its
 * datasheet is read: 0, as it is now, leaves the chip at its power-on defaults. Steps and limits: drivers/bq21061.c.
 * On battery it sleeps (LP low): 0.5 instead of 18 uA (p.5). It wakes by itself on the charger (p.27, 28) and answers on I2C then.
 * While it sleeps its own 1.2 A cut-off is off as well (p.26); the cell's protection chip U15 cuts at 0.9 A (AP6683 p.3). */
#include "app.h"
#include "bq21061.h"
#include <am_mcu_apollo.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
/* What would silently keep the chip out of deep sleep, or hang it there */
BUILD_ASSERT(IS_ENABLED(CONFIG_PM) && IS_ENABLED(CONFIG_PM_DEVICE_RUNTIME), "no deep sleep: 5 days of battery less");
BUILD_ASSERT(!IS_ENABLED(CONFIG_SERIAL) || IS_ENABLED(CONFIG_UART_INTERRUPT_DRIVEN),
             "the serial driver holds off deep sleep from its first letter and lets go only in its interrupt");
BUILD_ASSERT(DT_REG_ADDR(DT_CHOSEN(zephyr_sram)) + DT_REG_SIZE(DT_CHOSEN(zephyr_sram)) <= SRAM_BASEADDR + TCM_MAX_SIZE,
             "memory beyond the 384 KB is switched off, and am_hal_sysctrl_sleep() hangs with its stack there");
#define U DT_PATH(zephyr_user)
static const struct gpio_dt_spec led_en = GPIO_DT_SPEC_GET(U, led_en_gpios),
                                 kick = GPIO_DT_SPEC_GET(U, wdt_kick_gpios),
                                 pg = GPIO_DT_SPEC_GET(U, chg_pg_gpios),
                                 lp = GPIO_DT_SPEC_GET(U, chg_lp_gpios),
                                 afe_cs = GPIO_DT_SPEC_GET(U, afe_cs_gpios);
int power_init(void) {
    int e = gpio_pin_configure_dt(&led_en, GPIO_OUTPUT_INACTIVE); /* LEDs off before anything else */
    e |= gpio_pin_configure_dt(&kick, GPIO_OUTPUT_INACTIVE);
    e |= gpio_pin_configure_dt(&pg, GPIO_INPUT);
    e |= gpio_pin_configure_dt(&lp, GPIO_OUTPUT_INACTIVE); /* low: charger chip sleeps on battery */
    e |= gpio_pin_configure_dt(&afe_cs, GPIO_OUTPUT_INACTIVE);
    /* the 2 MB of shared memory: nothing is in it, and kept alive it costs 36 uA of 62 in deep sleep (p.210, at 1.9 V) */
    am_hal_pwrctrl_sram_memcfg_t none = {.eSRAMCfg = AM_HAL_PWRCTRL_SRAM_NONE,
                                         .eActiveWithMCU = AM_HAL_PWRCTRL_SRAM_NONE,
                                         .eActiveWithGFX = AM_HAL_PWRCTRL_SRAM_NONE,
                                         .eActiveWithDISP = AM_HAL_PWRCTRL_SRAM_NONE,
                                         .eActiveWithDSP = AM_HAL_PWRCTRL_SRAM_NONE,
                                         .eSRAMRetain = AM_HAL_PWRCTRL_SRAM_NONE};
    if (am_hal_pwrctrl_sram_config(&none)) {
        e |= -EIO; /* it still works, with less battery */
    }
    return e;
}
static const struct device *const bus = DEVICE_DT_GET(DT_NODELABEL(i2c5));
static int bq_write(void *arg, uint8_t reg, uint8_t val) {
    ARG_UNUSED(arg);
    return i2c_reg_write_byte(bus, BQ_ADDR, reg, val);
}
static int bq_read(void *arg, uint8_t reg, uint8_t *val) {
    ARG_UNUSED(arg);
    return i2c_reg_read_byte(bus, BQ_ADDR, reg, val);
}
static lp0_bq_t bq = {
    .write = bq_write, .read = bq_read, .ma = CONFIG_LOOP0_CHARGE_MA, .mv = CONFIG_LOOP0_CHARGE_MV};
int power_charge_tick(uint32_t now_ms, bool on_pack, int16_t temp_c100) {
    if (on_pack != bq.on) { /* its power good comes a moment before it listens by itself */
        gpio_pin_set_dt(&lp, on_pack);
    }
    return lp0_bq_tick(&bq, now_ms, on_pack, temp_c100);
}
bool power_quiet(uint32_t now_ms) {
    return lp0_bq_quiet(&bq, now_ms);
}
bool power_charging(void) {
    return gpio_pin_get_dt(&pg) == 1;
}
void power_leds(bool on) {
    gpio_pin_set_dt(&led_en, on);
}
void power_kick(void) {
    gpio_pin_toggle_dt(&kick);
}
