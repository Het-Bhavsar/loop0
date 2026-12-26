#include "icm45686_tap.h"
/* The order is that of TDK's example edmp_apex.c. Taps need 400 Hz, four times what the pulse needs. One reading per
   sample instead of four, on the slow clock, is the chip's cheapest mode */
int lp0_tap_start(inv_imu_device_t *s) {
    inv_imu_edmp_apex_parameters_t p;
    inv_imu_edmp_int_state_t only_tap;
    /* INT1_CONFIG0 and 1: only the engine's event. TDK's icm456xx_set_config_int() leaves the reserved bit 7 to chance */
    static const uint8_t wire[2] = {0x00, 0x40};
    memset(&p, 0, sizeof p);
    memset(&only_tap, INV_IMU_DISABLE, sizeof only_tap);
    only_tap.INV_TAP = INV_IMU_ENABLE;
    int e = icm456xx_edmp_disable(s);
    e |= icm456xx_edmp_disable_tap(s); /* the settings are locked while it is on */
    e |= icm456xx_set_accel_mode(s, PWR_MGMT0_ACCEL_MODE_OFF); /* the filters may only change while it is off */
    e |= icm456xx_write_reg(s, INT1_CONFIG0, sizeof wire, wire);
    e |= icm456xx_edmp_set_frequency(s, DMP_EXT_SEN_ODR_CFG_APEX_ODR_400_HZ);
    e |= icm456xx_set_accel_frequency(s, ACCEL_CONFIG0_ACCEL_ODR_400_HZ);
    e |= icm456xx_set_accel_ln_bw(s, IPREG_SYS2_REG_131_ACCEL_UI_LPFBW_DIV_4);
    e |= icm456xx_select_accel_lp_clk(s, SMC_CONTROL_0_ACCEL_LP_CLK_WUOSC);
    e |= icm456xx_set_accel_lp_avg(s, IPREG_SYS2_REG_129_ACCEL_LP_AVG_1);
    e |= icm456xx_edmp_recompute_apex_decimation(s); /* Zephyr has run the long init, this one tells the engine about 400 Hz */
    if (!e) { /* never write back settings that were not read properly */
        e |= icm456xx_edmp_get_apex_parameters(s, &p);
    }
    if (!e) {
        p.tap_tmax = TAP_TMAX_400HZ;
        p.tap_tmin = TAP_TMIN_400HZ;
        p.tap_smudge_reject_th = TAP_SMUDGE_REJECT_THR_400HZ;
        p.tap_min_jerk = LP0_TAP_MIN_JERK;
        p.power_save_en = INV_IMU_DISABLE;
        e |= icm456xx_edmp_set_apex_parameters(s, &p);
        e |= icm456xx_edmp_set_config_int_apex(s, &only_tap);
    }
    e |= icm456xx_set_accel_mode(s, PWR_MGMT0_ACCEL_MODE_LP); /* also after a fault: motion matters more than taps */
    icm456xx_sleep_us(s, ACC_STARTUP_TIME_US);
    if (!e) {
        e |= icm456xx_edmp_enable_tap(s);
        e |= icm456xx_edmp_enable(s);
    }
    return e;
}
int lp0_tap_read(inv_imu_device_t *s) {
    inv_imu_int_state_t why;
    inv_imu_edmp_int_state_t event;
    inv_imu_edmp_tap_data_t t;
    memset(&t, 0, sizeof t); /* TDK's code fills one byte of each field, a compiler may make them four */
    if (icm456xx_get_int_status(s, INV_IMU_INT1, &why)) {
        return -1;
    }
    if (!why.INV_EDMP_EVENT) {
        return 0;
    }
    if (icm456xx_edmp_get_int_apex_status(s, &event)) {
        return -1;
    }
    if (!event.INV_TAP) {
        return 0;
    }
    if (icm456xx_edmp_get_tap_data(s, &t)) {
        return -1;
    }
    return t.num == INV_IMU_EDMP_TAP_DOUBLE ? 2 : t.num == INV_IMU_EDMP_TAP_SINGLE ? 1 : 0;
}
