/* The charging code on a made-up BQ21061: registers and watchdog as in TI's datasheet ZHCSK78. No real chip has run it. */
#include "../drivers/bq21061.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int n;
#define CHECK(c, m)                                                                                                    \
    do {                                                                                                               \
        n++;                                                                                                           \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s:%d at %u ms: %s\n", __FILE__, __LINE__, now, m);                                           \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)
static uint8_t r[256];
static uint32_t now, heard;
static bool power, dead, stuck;
static int writes;
static float highest;
static void reset(void) {
    memset(r, 0, sizeof r);
    r[0x12] = 0x3C, r[0x13] = 8, r[0x14] = 2, r[0x65] = 0x27;
}
static int wr(void *a, uint8_t reg, uint8_t v) {
    (void)a;
    if (dead || !power)
        return -1;
    heard = now;
    writes++;
    if (!stuck)
        r[reg] = v;
    return 0;
}
static int rd(void *a, uint8_t reg, uint8_t *v) {
    (void)a;
    if (dead || !power)
        return -1;
    heard = now;
    *v = r[reg];
    return 0;
}
static float ma(void) { return power ? r[0x13] * (r[0x14] & 0x80 ? 2.5f : 1.25f) : 0; }
static int mv(void) { return 3600 + r[0x12] * 10; }
static lp0_bq_t b;
static int err;
static void run(uint32_t ms, bool on, int temp, bool hung) { /* 25 turns a second, like the band */
    for (uint32_t end = now + ms; now != end; now += 40) {
        if (on != power) {
            power = on; /* registers stay while the cell is there (7.3.12), and its watchdog may sleep on battery */
            heard = now;
        }
        if (power && now - heard >= 25000)
            reset(); /* the soonest the datasheet allows */
        if (!hung) {
            int e = lp0_bq_tick(&b, now, on, (int16_t)temp);
            err = e ? e : err;
        }
        if (ma() > highest)
            highest = ma();
    }
}
static void fresh(int a, int v) {
    b = (lp0_bq_t){.write = wr, .read = rd, .ma = (uint16_t)a, .mv = (uint16_t)v};
    now += 40, power = dead = stuck = false, err = writes = 0, highest = 0;
    reset();
    run(1000, false, 3300, false);
    CHECK(!writes, "nothing is said to the chip on battery: it sleeps");
}
int main(void) {
    now = 0xFFFFFFFFu - 20000 + 1 - 20000 % 40; /* the clock runs over during the first case */
    fresh(65, 4200);
    run(3400, true, 3300, false);
    CHECK(ma() == 10 && highest == 10 && lp0_bq_quiet(&b, now), "quiet while the pack looks for metal");
    run(600, true, 3300, false);
    CHECK(ma() == 65 && mv() == 4200 && !lp0_bq_quiet(&b, now), "then the full current");
    CHECK(r[0x65] == 0x39, "no charging above 45 C");
    run(3600000, true, 3300, false);
    CHECK(ma() == 65 && !err, "held for an hour against the chip's watchdog");
    run(60000, true, 3300, true);
    CHECK(ma() == 10, "a band that hangs falls back to 10 mA");
    run(20000, true, 3300, false);
    CHECK(ma() == 65, "and comes back");
    run(1000, true, 4100, false);
    CHECK(ma() == 23.75f, "warm skin: down at once, but not so low that the pack thinks the band is full");
    run(60000, true, 3950, false);
    CHECK(ma() == 23.75f, "still too warm to go up");
    run(1000, true, 4300, false);
    CHECK(ma() == 10, "hot skin: 10 mA");
    run(60000, true, 4150, false);
    CHECK(ma() == 10, "still hot");
    run(1000, true, 4050, false);
    CHECK(ma() == 23.75f, "one step back up");
    run(1000, true, 3900, false);
    CHECK(ma() == 65, "cool enough again");
    run(5000, false, 3300, false);
    highest = 0;
    run(3000, true, 3300, false);
    CHECK(ma() == 10, "put on again: quiet again, though the chip still knew the full current");
    run(2000, true, 3300, false);
    CHECK(ma() == 65, "and up again");
    run(1000, true, 0, false);
    CHECK(ma() == 10, "temperature sensor lost: 10 mA");

    fresh(0, 4200);
    run(60000, true, 3300, false);
    CHECK(!writes && ma() == 10 && !err, "no cell chosen: the chip is left alone");
    fresh(52, 4350);
    run(5000, true, 3300, false);
    CHECK(ma() <= 52 && ma() > 50 && mv() == 4350, "rounded down, never up");
    fresh(8, 4200);
    run(5000, true, 4300, false);
    CHECK(ma() <= 8, "warm never means more than a small cell allows");
    static const int wrong[][2] = {{65, 0}, {65, 3590}, {65, 4610}, {400, 4200}};
    for (int i = 0; i < 4; i++) {
        fresh(wrong[i][0], wrong[i][1]);
        run(20000, true, 3300, false);
        CHECK(err && ma() == 10 && highest == 10 && mv() == 4200, "nonsense is refused");
    }
    fresh(65, 4200);
    dead = true;
    run(20000, true, 3300, false);
    CHECK(err && ma() == 10, "no answer is reported");
    dead = false;
    run(11000, true, 3300, false);
    CHECK(ma() == 65, "and tried again");
    fresh(65, 4200);
    stuck = true;
    run(20000, true, 3300, false);
    CHECK(err && !b.set && ma() == 10, "a register that does not take the value is noticed");
    fresh(65, 4200);
    run(40, true, 3300, false);
    r[0x14] |= 0x80; /* the double step */
    run(10000, true, 3300, false);
    CHECK(ma() == 65 && highest <= 65, "never twice the current");
    printf("charging current: %d checks passed\n", n);
    return 0;
}
