/* The NAND flash and the raw signal log on it. */
#include "app.h"
#include "../../drivers/mt29f4g.h"
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(raw, LOG_LEVEL_INF);
static const struct device *const bus = DEVICE_DT_GET(DT_NODELABEL(spi2));
/* mode 0; the chip allows far more than 8 MHz. A page takes 4 ms */
static const struct spi_config cfg = {
    .frequency = 8000000,
    .operation = SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB,
    .cs = {.gpio = GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), nand_cs_gpios), .delay = 1},
};
static int xfer(void *ctx, const uint8_t *cmd, size_t cn, const uint8_t *tx, uint8_t *rx, size_t n) {
    ARG_UNUSED(ctx);
    struct spi_buf t[2] = {{(void *)cmd, cn}, {(void *)tx, n}}, r[2] = {{NULL, cn}, {rx, n}};
    struct spi_buf_set ts = {t, tx ? 2 : 1}, rs = {r, 2};
    return rx ? spi_transceive(bus, &cfg, &ts, &rs) : spi_write(bus, &cfg, &ts);
}
static void wait_us(void *ctx, int us) {
    ARG_UNUSED(ctx);
    k_usleep(us);
}
static mt29f_t chip = {.bus = {xfer, wait_us, NULL}};
static int n_read(void *c, uint32_t p, uint16_t col, void *b, size_t n) {
    return mt29f_read(c, p, col, b, n);
}
static int n_program(void *c, uint32_t p, const void *b, size_t n) {
    return mt29f_program(c, p, b, n);
}
static int n_erase(void *c, uint32_t b) {
    return mt29f_erase(c, b);
}
static int n_bad(void *c, uint32_t b) {
    return mt29f_bad(c, b);
}
static int n_mark(void *c, uint32_t b) {
    return mt29f_mark(c, b);
}
static const lp0_nand_t nand = {&chip, n_read, n_program, n_erase, n_bad, n_mark};
static lp0_raw_t raw;
lp0_raw_t *raw_init(void) {
    int e = device_is_ready(bus) ? mt29f_init(&chip) : -ENODEV;
    if (e) {
        LOG_ERR("NAND: %d, no raw log", e);
        return NULL;
    }
    lp0_raw_open(&raw, &nand);
    return &raw;
}
