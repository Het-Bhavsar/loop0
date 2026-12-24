/* BQ21061 is left at its power-on defaults on purpose: charging works without any register write.
 * Charge current and limits must be set only after the cell is chosen and the datasheet is read. */
#include "app.h"
#include <zephyr/drivers/gpio.h>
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
    e |= gpio_pin_configure_dt(&lp, GPIO_OUTPUT_ACTIVE); /* high: charger answers on I2C */
    e |= gpio_pin_configure_dt(&afe_cs, GPIO_OUTPUT_INACTIVE);
    return e;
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
