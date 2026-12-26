/* Double tap on a made-up ICM-45686. It behaves as the datasheet DS-000577 Rev 1.0 and TDK's driver say, and TDK's
   real driver talks to it. It does NOT feel taps: the test says "the chip has seen a tap" and checks that a chip set
   up by us would report it, and that we read it right. How hard a tap must be, only a real band can tell. */
#include "../drivers/icm45686_tap.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(c, m)                                                                                                    \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, m);                                                          \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)
#include "icm_sim.h"
int main(void) {
    inv_imu_device_t d = chip();
    intptr_t apex_bit = 0;
    int1_config1_t c1;
    memset(&c1, 0, sizeof c1);
    c1.int1_status_en_apex_event = 1;
    memcpy(&apex_bit, &c1, 1);
    CHECK(apex_bit == 0x40, "bit used above is TDK's");
    power_up();
    tap(2);
    CHECK(!pins && lp0_tap_read(&d) == 0, "a chip as Zephyr leaves it reports nothing");
    CHECK(lp0_tap_start(&d) == 0 && ready(), "set up for taps");
    CHECK((r[ACCEL_CONFIG0] >> 4) == 2, "still 8 g");
    CHECK(slept_us - on_at >= ACC_STARTUP_TIME_US, "waits for the sensor to start");
    CHECK((m[EDMP_TAP_TMAX] | m[EDMP_TAP_TMAX + 1] << 8) == 198 && m[EDMP_TAP_TMIN] == 66 && m[EDMP_TAP_SMUDGE_REJECT_THR] == 34,
          "times are for 400 Hz: 0.5 s, 0.165 s, 0.085 s");
    CHECK(m[EDMP_TAP_MIN_JERK] == LP0_TAP_MIN_JERK && m[EDMP_TAP_MAX_PEAK_TOL] == 2 && m[EDMP_TAP_TAVG] == 8, "strength");
    CHECK(r[INT1_CONFIG0] == 0 && r[INT1_CONFIG1] == 0x40, "the wire carries taps only");
    tap(2);
    CHECK(pins == 1 && lp0_tap_read(&d) == 2 && lp0_tap_read(&d) == 0, "double tap, told once");
    tap(1);
    CHECK(pins == 2 && lp0_tap_read(&d) == 1, "single tap");
    event(0x20); /* a step */
    CHECK(pins == 2 && lp0_tap_read(&d) == 0, "other events do not wake");
    m[EDMP_TAP_NUM] = 2; /* left over from before */
    CHECK(lp0_tap_read(&d) == 0, "an old result is not a new tap");
    r[INT1_STATUS1] = 0x40;
    r[INT_APEX_STATUS0] = 0x20;
    CHECK(lp0_tap_read(&d) == 0, "a step, even if it came through, is not a tap");
    CHECK(lp0_tap_start(&d) == 0 && ready(), "starting twice is fine");
    /* faults: whatever breaks, it says so, and never leaves the accelerometer off if the bus came back */
    int calls = 0;
    for (int k = 0;; k++) {
        power_up();
        fail_after = k;
        int e = lp0_tap_start(&d);
        fail_after = -1;
        if (!struck) {
            CHECK(e == 0, "no fault, no error");
            break;
        }
        CHECK(e != 0, "a dead bus is reported");
        calls++;
    }
    CHECK(calls > 50, "every step was broken once");
    power_up();
    hung = true;
    CHECK(lp0_tap_start(&d) != 0, "a hung engine is reported");
    CHECK((r[PWR_MGMT0] & 3) == PWR_MGMT0_ACCEL_MODE_LP, "and motion still works without taps");
    hung = false;
    power_up();
    CHECK(lp0_tap_start(&d) == 0, "again");
    tap(2);
    fail_after = 1;
    CHECK(lp0_tap_read(&d) < 0, "a dead bus while reading is no tap");
    printf("tap: all passed, %d bus faults tried\n", calls);
}
