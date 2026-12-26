/* Pulse, beat-to-beat variability and sleep, built on Ambiq's nsx-physiokit (BSD-3-Clause, third_party/).
 * Plain C, no OS calls. For wellness and research. It does not judge heart rhythm and is not a medical device. */
#pragma once
#include "lp0_core.h"

/* ---- motion: 100 Hz in, 25 Hz out ---- */
#define LP0_IMU_HZ 100
#define LP0_IMU_PER (LP0_IMU_HZ / LP0_PPG_HZ)

/* ---- takes the part of the light signal that follows the wrist's movement out of it ----
 * Normalised LMS filter on three axes. The light and the motion go through the same filters first, so they stay in step.
 * Limit of every such filter: when the arm swings at exactly the pulse rate, the two cannot be told apart. */
#define LP0_CLEAN_TAPS 4
typedef struct {
    float dc[4], lp1[4], lp2[4];                /* light, x, y, z */
    float x[3][LP0_CLEAN_TAPS], w[3][LP0_CLEAN_TAPS];
    float base, level;                                /* how much the wrist moves, g */
    bool primed, on;
} lp0_clean_t;
#define LP0_CLEAN_G 0.03f /* below this there is nothing to remove, and the light passes unchanged */
/* One light sample and the motion of the same 40 ms, in g. Returns the light, in the same units, for lp0_ppg_push. */
float lp0_clean_push(lp0_clean_t *c, float light, const float g[3]);

/* ---- variability, once a minute ---- */
#define LP0_HRV_N (60 * LP0_PPG_HZ)
#define LP0_HRV_BEATS 256
typedef struct {
    float light[LP0_HRV_N];
    uint8_t bad[LP0_HRV_N];
    int n, rate_n;
    float rate_sum;
    float buf[LP0_HRV_N], work[4 * LP0_HRV_N];
    uint32_t peak[LP0_HRV_BEATS * 2], ms[LP0_HRV_BEATS * 2], rr[LP0_HRV_BEATS * 2];
    uint8_t mask[LP0_HRV_BEATS * 2];
    /* the last full minute; all 0 when it was not good enough */
    float hr, rmssd, sdnn, pnn50;
    uint8_t beats, good_pct;
} lp0_hrv_t;
#define LP0_HRV_MAX_BPM 150 /* above this the variability is only a few ms and the beat finder begins to miss */
#define LP0_HRV_GOOD_PCT 75 /* share of the beat intervals that must survive the filters */
#define LP0_HRV_ODD 5.2f    /* a change this many times the usual one can be a mistimed beat. 3.5 standard deviations */
void lp0_hrv_restart(lp0_hrv_t *h); /* after lost samples: a gap would count as a long beat */
/* One light sample at 25 Hz; still = false while the wrist moves; rate = the pulse from lp0_ppg, 0 if not clear. True once a minute, when the results are new. */
bool lp0_hrv_push(lp0_hrv_t *h, float light, bool still, float rate);

/* ---- sleep ----
 * The published rule of van Hees and others (2015): the arm's angle has not changed by more than 5 degrees for 5 minutes.
 * It finds a still arm. Lying awake without moving counts as sleep. There are no sleep stages. */
#define LP0_SLEEP_EPOCH (5 * LP0_PPG_HZ)
#define LP0_SLEEP_DEG 5.0f
#define LP0_SLEEP_EPOCHS 60 /* 5 minutes of 5 s */
#define LP0_SLEEP_PULSE_S 300 /* no pulse for this long: the band is not on an arm */
typedef struct {
    float sum[3], enmo_sum;
    int n;
    float angle, enmo; /* of the last 5 s: degrees, and movement above gravity in g */
    bool have;
    int still;         /* 5 s steps without a turn */
    uint32_t pulse_ago; /* samples since the last clear pulse */
    bool asleep;       /* true from the 5th still minute on. The 5 minutes before belong to it as well */
} lp0_sleep_t;
void lp0_sleep_reset(lp0_sleep_t *s);
/* 25 Hz, in g. worn_pulse = a clear pulse was read just now. True every 5 s, when angle and enmo are new. */
bool lp0_sleep_push(lp0_sleep_t *s, const float g[3], bool worn_pulse);

/* ---- blood oxygen, on request, 35 s ----
 * An ESTIMATE, NOT CALIBRATED. The ratio of ratios is measured; turning it into per cent uses the textbook line 110 - 25 R,
 * which was made for a clip on the finger. On a wrist, with our LEDs, it can be wrong by many per cent. Only a study against
 * a reference oximeter can replace it. Never use it to decide about health.
 * Red and infrared are both compared with the pulse in the green light, which is far stronger: noise in either then averages out. */
#define LP0_SPO2_SETTLE (5 * LP0_PPG_HZ) /* the LED currents and the filters settle */
#define LP0_SPO2_PART (5 * LP0_PPG_HZ)
#define LP0_SPO2_PARTS 6
#define LP0_SPO2_NEED 4            /* parts of the six that must be good */
#define LP0_SPO2_SPREAD 0.16f      /* the good parts may differ by this much in R, 4 % of oxygen */
#define LP0_SPO2_MATCH 0.80f       /* red and infrared must follow the green pulse at least this well (correlation) */
/* Shaking that the motion sensor misses changes all colours alike and reads as 85 %. A beat that is not regular enough gives it
 * away: on made-up signals this clarity (lp0_ppg conf, mean of each part) kept every such reading out. */
#define LP0_SPO2_CLEAR 0.80f
typedef struct {
    float dc[3], lp1[3], lp2[3]; /* green, red, infrared */
    float conf;
    double gg, rr, ii, gr, gi, mean[3];
    int n, part;
    bool moved, primed, run;
    uint32_t t0, sec;
    int good, moves;
    float r[LP0_SPO2_PARTS], pi[LP0_SPO2_PARTS];
    /* result */
    float ratio, perfusion, spo2; /* perfusion of the infrared, per cent; spo2 0 = no number */
} lp0_spo2_t;
void lp0_spo2_begin(lp0_spo2_t *s);
/* One round of light at 25 Hz. still = the wrist did not move; conf = how clear the pulse is, from lp0_ppg.
 * Returns 0 while it measures, then a LP0_SPO2_ state: DONE, MOVED or WEAK. */
int lp0_spo2_push(lp0_spo2_t *s, float green, float red, float ir, bool still, float conf);
/* Runs a reading the phone asked for. Call every tick; v = green, red, infrared, or NULL if none came. Sends an event each second and the result. */
void lp0_spo2_tick(lp0_dev_t *d, lp0_spo2_t *s, const float v[3], bool still, float conf);
