#pragma once
#include "lp0_core.h"
#include "lp0_health.h"
#include "lp0_raw.h"
#include <zephyr/kernel.h>
/* optical and ECG front end */
int afe_init(void);
int afe_light(bool on); /* start or stop measuring. Needs the LED supply on first */
int afe_ppg(float *green); /* 0 = new sample, -EAGAIN = none, other = fault */
int afe_ecg(bool on);
int afe_spo2(bool on);
int afe_red_ir(float v[2]); /* call right after a new green sample: 0 = red and infrared of the same moment */
int afe_ecg_read(int16_t *uv, int max); /* returns count */
int afe_contact(void); /* skin on the metal frame: 1 yes, 0 no, negative = cannot tell */
void afe_on_charger(bool charging); /* call every tick */
bool afe_simulated(void);
/* motion: read 100 times a second in its own thread, handed over as one mean per 40 ms, so fast knocks do not fold back */
int imu_init(void);
bool imu_take(float g[3]); /* the mean of the samples since the last call, in g; false = none */
bool imu_double_tap(void); /* true once per double tap on the band */
/* firmware update over the radio */
void update_init(lp0_dev_t *dev); /* does nothing in a build without the boot loader */
void update_tick(uint32_t now_ms, bool phone); /* keeps a new firmware once it works with the phone */
/* charger and LED supply */
int power_init(void);
bool power_charging(void);
int power_charge_tick(uint32_t now_ms, bool on_pack, int16_t temp_c100); /* every turn: sets the charging current. Negative = fault */
bool power_quiet(uint32_t now_ms); /* first seconds on the pack: no motor, no lights, no writing, or it takes the band for metal */
void power_leds(bool on);
void power_kick(void); /* heartbeat to the GreenPAK */
/* raw signals on NAND */
lp0_raw_t *raw_init(void); /* NULL = chip missing or not answering */
/* radio */
int ble_init(lp0_dev_t *dev, struct k_mutex *lock); /* returns at once, the radio starts by itself */
void ble_tick(void);   /* every turn, with the lock held */
bool ble_forget(void); /* the paired phone is forgotten, a new one may pair */
bool ble_room(lp0_dev_t *d); /* may a download send another frame? */
void ble_send(lp0_dev_t *d, const uint8_t *frame, size_t n);
bool ble_pairing(void); /* connected, but not yet encrypted */
bool ble_paired(void);  /* connected and encrypted */
void ble_standard(uint16_t bpm, uint8_t battery);
