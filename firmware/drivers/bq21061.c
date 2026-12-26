#include "bq21061.h"
#include <errno.h>
#define VBAT_CTRL 0x12 /* 3.6 V + 10 mV a step, p.37 */
#define ICHG_CTRL 0x13 /* 1.25 mA a step, p.37 */
#define PCHRGCTRL 0x14 /* bit 7 would double the step, p.37 */
#define TS_HOT 0x65    /* 4.688 mV a step, p.46, 47 */
/* No charging above 45 C at the thermistor, the limit in the cell's datasheet; the chip's own limit is 60 C. 80 uA (p.9) through
 * 10k beside a 10k thermistor with B 3380: 263 mV at 45 C, 267 mV at 44 C. Below 0 C it stops by itself (0.585 V, p.9) */
#define TS_45C 0x39
#define ICHG_START 8 /* 10 mA, the power-on value */
static int put(lp0_bq_t *b, uint8_t reg, uint8_t val) {
    uint8_t got = 0;
    if (b->write(b->arg, reg, val) || b->read(b->arg, reg, &got)) {
        return -EIO;
    }
    return got == val ? 0 : -EIO;
}
bool lp0_bq_quiet(const lp0_bq_t *b, uint32_t now) {
    return b->on && now - b->since < BQ_QUIET_MS && !b->tried;
}
static uint8_t heat(uint8_t was, int16_t t) {
    if (t <= 0 || t >= BQ_HOT_C100 || (was == 2 && t >= BQ_WARM_C100)) {
        return 2;
    }
    return t >= BQ_WARM_C100 || (was && t > BQ_COOL_C100);
}
int lp0_bq_tick(lp0_bq_t *b, uint32_t now, bool on, int16_t temp) {
    if (on != b->on) {
        b->on = on;
        b->since = now;
        b->heat = 0;
        b->parked = b->set = b->tried = false;
    }
    if (!on) {
        return 0;
    }
    if (lp0_bq_quiet(b, now)) {
        /* The chip keeps its registers on battery (7.3.12), so it may still be set to the full current from the last time */
        if (b->ma && !b->parked) {
            b->parked = !put(b, ICHG_CTRL, ICHG_START);
        }
        return 0;
    }
    uint8_t was = b->heat;
    b->heat = heat(was, temp);
    if (b->tried && b->heat == was && now - b->last < BQ_REPEAT_MS) {
        return 0;
    }
    b->tried = true;
    b->last = now;
    if (!b->ma || b->mv < 3600 || b->mv > 4600) {
        return b->ma ? -EINVAL : 0;
    }
    uint32_t code = b->ma * 4u / 5u, most = b->heat == 2 ? ICHG_START : b->heat ? BQ_WARM_MA * 4u / 5u : 255; /* rounded down */
    if (code > 255) {
        return -EINVAL;
    }
    code = code > most ? most : code;
    uint8_t p;
    int e = b->read(b->arg, PCHRGCTRL, &p) ? -EIO : 0;
    /* the limits first: the higher current must never run with another cell's end voltage or heat limit */
    e = e ? e : put(b, VBAT_CTRL, (uint8_t)((b->mv - 3600) / 10));
    e = e ? e : put(b, TS_HOT, TS_45C);
    e = e ? e : (p & 0x80) ? put(b, PCHRGCTRL, p & 0x7F) : 0;
    e = e ? e : put(b, ICHG_CTRL, (uint8_t)code);
    if (e) {
        b->write(b->arg, ICHG_CTRL, ICHG_START); /* if it hears us at all. If not, its watchdog does it */
    }
    b->set = !e;
    return e;
}
