/* Charging current of the BQ21061 (U8). Page numbers: TI datasheet ZHCSK78, September 2019.
 * The chip's own watchdog stays on: without a message for 25 to 50 s (p.9) it goes back to its power-on 10 mA (p.15). So a band that
 * hangs cannot keep charging fast, and this code has to repeat the settings. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define BQ_ADDR 0x6B       /* p.31 */
#define BQ_QUIET_MS 3500   /* 13.56 MHz pack: it looks for metal in its first 2 s and wants less than 30 mA from the band until then */
#define BQ_REPEAT_MS 10000 /* well inside the chip's 25 s */
#define BQ_WARM_C100 4100  /* skin side at 41 C: down to BQ_WARM_MA ... */
#define BQ_COOL_C100 3900  /* ... until it is down to 39 C. Our own limits, below the 43 C allowed for long skin contact */
#define BQ_HOT_C100 4300   /* 43 C, or no temperature at all: 10 mA */
#define BQ_WARM_MA 24      /* 0.2 C, the cell's recommended current. Not less: with 10 mA the pack believes the band is full */
typedef struct {
    int (*write)(void *arg, uint8_t reg, uint8_t val);
    int (*read)(void *arg, uint8_t reg, uint8_t *val);
    void *arg;
    uint16_t ma, mv; /* what the cell allows. ma = 0: leave the chip at its power-on settings, 10 mA and 4.2 V */
    bool on, parked, set, tried;
    uint8_t heat; /* 0 normal, 1 warm, 2 hot or not known */
    uint32_t since, last;
} lp0_bq_t;
bool lp0_bq_quiet(const lp0_bq_t *b, uint32_t now_ms); /* just put on the pack: no motor, no lights, no flash writing */
/* Call it every turn of the main loop. temp_c100: skin side, 0 = not known or too old. Returns 0, or negative if the chip did not take it */
int lp0_bq_tick(lp0_bq_t *b, uint32_t now_ms, bool on_pack, int16_t temp_c100);
