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
#define LP0_HRV_GOOD_PCT 80 /* share of the beat intervals that must survive the filters */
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
