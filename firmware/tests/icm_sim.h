/* A stand-in for the ICM-45686 as the datasheet DS-000577 Rev 1.0 and TDK's driver say. It does NOT feel taps: tap() says "the chip has
 * seen one", and it is reported only if the chip was set up for it. The file that includes it brings its own CHECK. */
#pragma once
#include "../drivers/icm45686_tap.h"
#include <stdbool.h>
#include <string.h>
#define ON_DEMAND 0x20 /* in REG_HOST_MSG */
#define INIT_EN 0x02
#define EDMP_EN 0x40
static uint8_t r[256], m[0x10000];
static uint16_t at;
static int busy, pins, inits, fail_after = -1, slept_us, on_at = -1;
static bool hung, struck;
static void power_up(void) { /* reset values, and the state Zephyr's driver leaves behind: accelerometer on, 100 Hz */
    memset(r, 0, sizeof r);
    memset(m, 0, sizeof m);
    memset(m, 0xA5, 0x500); /* the tap settings are random until the first init (page 131) */
    r[PWR_MGMT0] = PWR_MGMT0_ACCEL_MODE_LP;
    r[ACCEL_CONFIG0] = 0x29; /* 8 g, 100 Hz */
    r[DMP_EXT_SEN_ODR_CFG] = 0x01;
    m[IPREG_SYS2_REG_129] = 0x02;
    m[SMC_CONTROL_0] = 0x60;
    m[IPREG_MISC] = 0x02;
    pins = inits = slept_us = 0;
    fail_after = on_at = -1;
    hung = struck = false;
}
static bool bus_dead(void) {
    if (fail_after == 0) {
        struck = true;
        return true;
    }
    if (fail_after > 0)
        fail_after--;
    return false;
}
static void mreg_put(uint8_t v) {
    if (at == IPREG_SYS2_REG_129 || at == IPREG_SYS2_REG_131) /* not marked "on-the-fly" (pages 67, 196, 197) */
        CHECK(r[PWR_MGMT0] == 0, "filter changed with the sensor on");
    m[at++] = v;
}
static void engine_init(void) { /* the chip's own engine writes the defaults of pages 131 to 133 */
    static const uint8_t decim[8] = {0, 0, 1, 3, 7, 15, 0, 0};
    CHECK(!(m[STATUS_MASK_PIN_0_7] & EDMP_INT_SRC_ON_DEMAND_MASK), "engine started but masked");
    m[EDMP_TAP_TMAX] = 99;
    m[EDMP_TAP_TMAX + 1] = 0;
    m[EDMP_TAP_TMIN] = 33;
    m[EDMP_TAP_MIN_JERK] = 17;
    m[EDMP_TAP_SMUDGE_REJECT_THR] = 17;
    m[EDMP_TAP_MAX_PEAK_TOL] = 2;
    m[EDMP_TAP_TAVG] = 8;
    m[0x460] = decim[r[DMP_EXT_SEN_ODR_CFG] & 7];
    inits++;
    busy = 3;
}
static int w(void *c, uint8_t reg, const uint8_t *b, uint32_t n) {
    (void)c;
    if (bus_dead())
        return -5;
    if (reg == IREG_ADDR_15_8) {
        CHECK(n >= 2, "half an address");
        at = (uint16_t)(b[0] << 8 | b[1]);
        for (uint32_t i = 2; i < n; i++)
            mreg_put(b[i]);
        return 0;
    }
    if (reg == IREG_DATA) {
        for (uint32_t i = 0; i < n; i++)
            mreg_put(b[i]);
        return 0;
    }
    for (uint32_t i = 0; i < n; i++)
        r[(uint8_t)(reg + i)] = b[i];
    if (reg == PWR_MGMT0)
        on_at = (b[0] & 3) == PWR_MGMT0_ACCEL_MODE_LP ? slept_us : -1;
    if (reg == REG_HOST_MSG && (b[0] & ON_DEMAND) && (r[EDMP_APEX_EN1] & INIT_EN) && (r[EDMP_APEX_EN1] & EDMP_EN)) {
        r[REG_HOST_MSG] &= (uint8_t)~ON_DEMAND;
        engine_init();
    }
    return 0;
}
static int rd(void *c, uint8_t reg, uint8_t *b, uint32_t n) {
    (void)c;
    if (bus_dead())
        return -5;
    if (reg == IREG_DATA) {
        if (at == IPREG_MISC)
            m[at] = hung || busy-- > 0 ? 0 : 0x02;
        for (uint32_t i = 0; i < n; i++)
            b[i] = m[at++];
        return 0;
    }
    memcpy(b, r + reg, n);
    for (uint32_t i = 0; i < n; i++) { /* these clear when read */
        uint8_t a = (uint8_t)(reg + i);
        if (a == INT1_STATUS0 || a == INT1_STATUS1 || a == INT_APEX_STATUS0 || a == INT_APEX_STATUS1)
            r[a] = 0;
    }
    return 0;
}
static void zz(uint32_t us) { slept_us += (int)us; }
static inv_imu_device_t chip(void) {
    inv_imu_device_t d;
    memset(&d, 0, sizeof d);
    d.transport.read_reg = rd;
    d.transport.write_reg = w;
    d.transport.sleep_us = zz;
    d.transport.serif_type = UI_SPI4;
    return d;
}
static bool ready(void) { /* would the engine look for taps? */
    return (r[PWR_MGMT0] & 3) == PWR_MGMT0_ACCEL_MODE_LP && (r[ACCEL_CONFIG0] & 15) == ACCEL_CONFIG0_ACCEL_ODR_400_HZ &&
           (r[DMP_EXT_SEN_ODR_CFG] & 7) == DMP_EXT_SEN_ODR_CFG_APEX_ODR_400_HZ && r[EDMP_APEX_EN0] == 0x01 &&
           (r[EDMP_APEX_EN1] & (EDMP_EN | INIT_EN)) == EDMP_EN && inits > 0 && m[0x460] == 7 &&
           !(m[STATUS_MASK_PIN_0_7] & EDMP_INT_SRC_ACCEL_DRDY_MASK);
}
static void event(uint8_t bit) { /* sets the status, and the wire if nothing masks it */
    r[INT_APEX_STATUS0] |= bit;
    if (!(r[INT_APEX_CONFIG0] & bit)) {
        r[INT1_STATUS1] |= 0x40;
        pins += r[INT1_CONFIG1] == 0x40;
    }
}
static void tap(int n) {
    if (!ready())
        return;
    m[EDMP_TAP_NUM] = (uint8_t)n;
    m[EDMP_DOUBLE_TAP_TIMING] = n == 2 ? 80 : 0;
    event(0x01);
}
