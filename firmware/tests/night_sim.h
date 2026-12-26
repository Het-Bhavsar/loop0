/* What a made-up sleeper does, for band_sim.c and whole_band.c */
#pragma once
#include "sim.h"
/* made-up night of 490 minutes, 10 of them before bed. What sdk/python/test_stages.py expects is written there. */
#define NIGHT_MIN 490
static void night_sample(int i, float o[4]) {
    static float z = 0.2f, bpm, off, way;
    int m = i / 1500 - 10, s = i % 1500, c = m % 90;
    bool up = m < 12 || (m >= 200 && m < 209) || (m >= 330 && m < 334), deep = !up && c > 20 && c < 60 && m < 200, rem = !up && c > 66 && m > 90;
    if (!s)
        off = (deep ? 0.4f : rem ? 2.6f : 1.2f) * gauss();
    if (!(i % 25))
        bpm = m % 41 == 7 ? 0 : (up ? 66 : deep ? 50 : rem ? 60 : 55) + off + 0.8f * gauss();
    bool turn = !up && !deep && m % 37 == 5 && s < 75; /* turns over: 3 s */
    if (!s)
        way = z > 0 ? -0.01f : 0.01f; /* to the other side, z stays between -0.75 and 0.75 */
    if (turn)
        z += way;
    if (up && !(i % 50))
        z = 0.5f * rnd();
    float shake = up ? 0.25f : turn ? 0.3f : 0.004f, y = sqrtf(1 - z * z);
    o[0] = shake * gauss();
    o[1] = y + shake * gauss();
    o[2] = z + shake * gauss();
    o[3] = bpm;
}
