/* Double tap with the ICM-45686's own tap detection. Uses TDK's driver, which Zephyr brings with it. */
#pragma once
#include "icm456xx/imu/inv_imu_edmp.h"
/* How hard a tap must be, in 1/64 g, 0 to 64. 17 is TDK's default (DS-000577 page 132). Tune it on a real band */
#define LP0_TAP_MIN_JERK 17
int lp0_tap_start(inv_imu_device_t *s); /* 0 = taps come as pulses on INT1. Other = no taps, motion still works */
int lp0_tap_read(inv_imu_device_t *s);  /* after a pulse: 1 single, 2 double, 0 something else, negative = fault */
