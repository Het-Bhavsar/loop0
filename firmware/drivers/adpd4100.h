/* ADPD4100 optical and ECG front end (Analog Devices). Plain C, no OS calls.
 * Written from the public datasheet ADPD4100/ADPD4101 Rev 0; page numbers in the code point to it.
 * The SPI format was checked against Analog Devices' own open-source no-OS driver. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define ADPD4100_PPG_HZ 25
#define ADPD4100_ECG_HZ 250
#define ADPD4100_LED_MAX_MA 60 /* per LED, 2 us pulses */
#define ADPD4100_PULSES 16     /* light pulses in one sample. Must be even */
/* Which sensor board: E6 has three green LEDs on LED1A, LED3A and LED4B, red on LED4A, infrared on LED2A.
 * E5 has two, on LED1A and LED2A; build with LP0_SENSOR_E5 for it. The wrong choice would light red or infrared instead of green. */
#ifdef LP0_SENSOR_E5
#define ADPD4100_GREENS 2
#else
#define ADPD4100_GREENS 3
#endif
enum {
    ADPD4100_OK = 0,
    ADPD4100_NONE = -1,
    ADPD4100_BUS = -2,
    ADPD4100_WRONG_CHIP = -3,
    ADPD4100_NOT_SET = -4,
    ADPD4100_LOST = -5,
    ADPD4100_CLOCK = -6
};
typedef struct {
    int (*xfer)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t n); /* one chip-select, SPI mode 0. Bytes 0-1 are the address */
    void (*sleep_ms)(void *ctx, int ms);
    uint32_t (*pulse)(void *ctx); /* one short high pulse on GPIO2; returns the time of its rising edge, us */
    void *ctx;
} adpd4100_bus_t;
/* PPG_SPO2: green, red and infrared one after the other, 25 times a second. E6 and later sensor boards only */
typedef enum { ADPD4100_STOP, ADPD4100_PPG, ADPD4100_PPG_ECG, ADPD4100_PPG_SPO2 } adpd4100_mode_t;
#define ADPD4100_SPO2_SETTLE 110 /* light samples in which the three currents are set. After that they stand still */
typedef struct {
    adpd4100_bus_t bus;
    adpd4100_mode_t mode;
    uint16_t integ;  /* integrator start, 0 = the chip's default. Set it once from adpd4100_tune() */
    float osc_hz;    /* measured speed of the chip's 1 MHz clock */
    uint8_t osc32;   /* trim found for its 32 MHz clock */
    uint8_t led;     /* LED current code: mA = code * 200 / 127 */
    /* results */
    float ppg, ppg_peak; /* both light channels added; the larger one as a share of full scale */
    bool ppg_new;
    uint8_t tone_led[2]; /* red, infrared: current codes */
    float tone[2], tone_peak[2];
    bool tone_new;
    int settle;
    float ecg[128]; /* microvolts, slow drift removed */
    int ecg_n, ecg_skip, ecg_clip;
    bool ecg_high; /* electrodes sit more than about 30 mV apart: coarser setting in use */
    float ecg_dc;
    float touch[2], open[2]; /* wrist, finger. open = nothing touching */
    int touch_n;
    bool open_known;
    int agc_wait;
} adpd4100_t;
int adpd4100_init(adpd4100_t *d);
int adpd4100_run(adpd4100_t *d, adpd4100_mode_t m);
int adpd4100_poll(adpd4100_t *d);                         /* 25 times a second */
int adpd4100_ppg(adpd4100_t *d, float *light);            /* ADPD4100_OK = new sample, corrected for LED current */
int adpd4100_red_ir(adpd4100_t *d, float v[2]);           /* red and infrared of the same round as the last green. ADPD4100_BUS = out of range */
int adpd4100_ecg_uv(adpd4100_t *d, int16_t *uv, int max); /* returns count */
int adpd4100_contact(adpd4100_t *d);                      /* 1 touched, 0 open, negative = cannot tell */
int adpd4100_learn_open(adpd4100_t *d);                   /* call with nothing on the electrodes */
int adpd4100_agc(adpd4100_t *d);                          /* once per light sample: keeps the signal in range */
int adpd4100_tune(adpd4100_t *d);                         /* bench only, over a still white target. Returns the best integrator start */
int adpd4100_read(adpd4100_t *d, uint16_t reg, uint16_t *v);
int adpd4100_write(adpd4100_t *d, uint16_t reg, uint16_t v);
