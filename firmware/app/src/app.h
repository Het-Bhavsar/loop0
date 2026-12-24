#pragma once
#include "lp0_core.h"
#include "lp0_health.h"
#include "lp0_raw.h"
#include <zephyr/kernel.h>
/* optical and ECG front end */
int afe_init(void);
int afe_ppg(float *green); /* 0 = new sample, -EAGAIN = none, other = fault */
int afe_ecg(bool on);
int afe_ecg_read(int16_t *uv, int max); /* returns count */
int afe_contact(void); /* skin on the metal frame: 1 yes, 0 no, negative = cannot tell */
void afe_on_charger(bool charging); /* call every tick */
bool afe_simulated(void);
/* motion: read 100 times a second in its own thread, handed over as one mean per 40 ms, so fast knocks do not fold back */
int imu_init(void);
bool imu_take(float g[3]); /* the mean of the samples since the last call, in g; false = none */
/* charger and LED supply */
int power_init(void);
bool power_charging(void);
void power_leds(bool on);
void power_kick(void); /* heartbeat to the GreenPAK */
/* raw signals on NAND */
lp0_raw_t *raw_init(void); /* NULL = chip missing or not answering */
/* radio */
int ble_init(lp0_dev_t *dev, struct k_mutex *lock);
bool ble_room(lp0_dev_t *d); /* may a download send another frame? */
void ble_send(lp0_dev_t *d, const uint8_t *frame, size_t n);
bool ble_pairing(void); /* connected, but not yet encrypted */
void ble_standard(uint16_t bpm, uint8_t battery);
