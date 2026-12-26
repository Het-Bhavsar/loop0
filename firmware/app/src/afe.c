/* Front-end interface: the ADPD4100 on its own SPI bus, or made-up signals with LOOP0_SIM_AFE. */
#include "app.h"
#include <errno.h>
#include <math.h>
#include <zephyr/random/random.h>
#ifdef CONFIG_LOOP0_SIM_AFE
static bool ecg_on;
static uint32_t ecg_t0;
static uint32_t n_ppg, n_ecg;
static float hump(float x, float c, float w) {
    x = (x - c) / w;
    return expf(-0.5f * x * x);
}
int afe_init(void) {
    return 0;
}
bool afe_simulated(void) {
    return true;
}
int afe_ppg(float *g) {
    float t = (float)(n_ppg++ % 3000) / LP0_PPG_HZ, ph = fmodf(t, 1.0f); /* 60 beats a minute */
    *g = 200000.0f - 1500.0f * (hump(ph, .18f, .09f) + .35f * hump(ph, .48f, .12f)) +
         (float)(sys_rand32_get() % 60);
    return 0;
}
int afe_light(bool on) {
    ARG_UNUSED(on);
    return 0;
}
int afe_spo2(bool on) {
    ARG_UNUSED(on);
    return 0;
}
int afe_red_ir(float v[2]) { /* ratio 0.52, which the textbook line calls 97 % */
    float ph = fmodf((float)((n_ppg - 1) % 3000) / LP0_PPG_HZ, 1.0f), w = hump(ph, .18f, .09f) + .35f * hump(ph, .48f, .12f);
    v[0] = 150000.0f * (1 - .0052f * w) + (float)(sys_rand32_get() % 40);
    v[1] = 180000.0f * (1 - .0100f * w) + (float)(sys_rand32_get() % 40);
    return 0;
}
int afe_ecg(bool on) {
    ecg_on = on;
    n_ecg = 0;
    ecg_t0 = k_uptime_get_32();
    return 0;
}
int afe_contact(void) { /* a pretend finger lands one second after the start */
    return ecg_on && k_uptime_get_32() - ecg_t0 > 1000;
}
void afe_on_charger(bool charging) {
    ARG_UNUSED(charging);
}
int afe_ecg_read(int16_t *uv, int max) {
    static uint32_t frac;
    if (!ecg_on) {
        return 0;
    }
    frac += LP0_ECG_HZ;
    int n = frac / LP0_PPG_HZ;
    frac -= n * LP0_PPG_HZ;
    n = n < max ? n : max;
    for (int i = 0; i < n; i++) {
        float s = (float)(n_ecg++ % LP0_ECG_HZ) / LP0_ECG_HZ;
        uv[i] = (int16_t)(1000.0f * (.12f * hump(s, .10f, .02f) + hump(s, .20f, .01f) -
                                     .2f * hump(s, .225f, .009f) + .28f * hump(s, .42f, .045f)));
    }
    return n;
}
#else
#include "../../drivers/adpd4100.h"
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/irq.h>
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(afe, LOG_LEVEL_INF);
static const struct device *const bus = DEVICE_DT_GET(DT_NODELABEL(spi6));
static const struct gpio_dt_spec trig = GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), afe_trig_gpios);
/* Datasheet p.7-8: mode 0, up to 24 MHz. 4 MHz is plenty and kinder to the flex */
static const struct spi_config cfg = {
    .frequency = 4000000,
    .operation = SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB,
    .cs = {.gpio = GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), afe_cs_gpios), .delay = 1},
};
static int xfer(void *ctx, const uint8_t *tx, uint8_t *rx, size_t n) {
    ARG_UNUSED(ctx);
    if (tx[1] & 1) { /* write */
        struct spi_buf b = {(void *)tx, n};
        struct spi_buf_set t = {&b, 1};
        return spi_write(bus, &cfg, &t);
    }
    struct spi_buf tb = {(void *)tx, 2}, rb[2] = {{NULL, 2}, {rx + 2, n - 2}};
    struct spi_buf_set t = {&tb, 1}, r = {rb, 2};
    return spi_transceive(bus, &cfg, &t, &r);
}
static void nap(void *ctx, int ms) {
    ARG_UNUSED(ctx);
    k_msleep(ms);
}
static uint32_t pulse(void *ctx) { /* times the front end's clock against our crystal */
    ARG_UNUSED(ctx);
    unsigned int key = irq_lock();
    int64_t now, was = k_uptime_ticks();
    do { /* start right on a tick of the 32 kHz clock */
        now = k_uptime_ticks();
    } while (now == was);
    gpio_pin_set_dt(&trig, 1);
    k_busy_wait(3);
    gpio_pin_set_dt(&trig, 0);
    irq_unlock(key);
    return (uint32_t)k_ticks_to_us_near64(now);
}
static adpd4100_t chip = {.bus = {xfer, nap, pulse, NULL}};
static bool ready, learned;
static uint32_t charge_t0;
int afe_init(void) {
    if (!device_is_ready(bus) || !gpio_is_ready_dt(&trig)) {
        return -ENODEV;
    }
    int e = gpio_pin_configure_dt(&trig, GPIO_OUTPUT_INACTIVE);
    e = e ? e : adpd4100_init(&chip);
    e = e ? e : adpd4100_run(&chip, ADPD4100_PPG);
    ready = e == 0;
    if (e) {
        LOG_ERR("ADPD4100 start-up failed: %d", e);
    } else {
        LOG_INF("ADPD4100 clock measured at %d Hz", (int)chip.osc_hz);
    }
    return e;
}
bool afe_simulated(void) {
    return false;
}
int afe_ppg(float *g) {
    if (!ready) {
        return -EIO;
    }
    int e = adpd4100_poll(&chip);
    if (e) {
        LOG_WRN("ADPD4100 read: %d", e);
        return -EIO;
    }
    if (adpd4100_ppg(&chip, g)) {
        return -EAGAIN;
    }
    if (power_charging()) { /* the GreenPAK has cut the LED supply: do not chase the missing light */
        chip.agc_wait = ADPD4100_PPG_HZ;
    } else if (adpd4100_agc(&chip)) {
        return -EIO;
    }
    return 0;
}
int afe_light(bool on) {
    return ready ? adpd4100_run(&chip, on ? ADPD4100_PPG : ADPD4100_STOP) : -EIO;
}
int afe_spo2(bool on) {
    return ready ? adpd4100_run(&chip, on ? ADPD4100_PPG_SPO2 : ADPD4100_PPG) : -EIO;
}
int afe_red_ir(float v[2]) {
    return ready && adpd4100_red_ir(&chip, v) == 0 ? 0 : -EAGAIN;
}
int afe_ecg(bool on) {
    return ready ? adpd4100_run(&chip, on ? ADPD4100_PPG_ECG : ADPD4100_PPG) : -EIO;
}
int afe_contact(void) {
    return ready ? adpd4100_contact(&chip) : -EIO;
}
int afe_ecg_read(int16_t *uv, int max) {
    return ready ? adpd4100_ecg_uv(&chip, uv, max) : 0;
}
void afe_on_charger(bool charging) {
    /* Off the wrist, nothing touches the electrodes: learn that level once per charge. Until then an ECG is refused. */
    if (!charging || !ready) {
        charge_t0 = k_uptime_get_32();
        learned = false;
    } else if (!learned && k_uptime_get_32() - charge_t0 > 10000) {
        learned = adpd4100_learn_open(&chip) == 0;
    }
}
#endif
