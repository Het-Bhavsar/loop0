/* Raw signals on NAND flash: light, motion and ECG as measured, for research.
 * Pages of 4 KB, each complete in itself, in a ring over all good blocks. Plain C, no OS calls. */
#pragma once
#include "lp0_core.h"
#define LP0_RAW_BLOCKS 2048
#define LP0_RAW_PAGES 64
#define LP0_RAW_BYTES 4096
#define LP0_RAW_MAGIC 0x31575253u /* "SRW1" */
#define LP0_RAW_NONE 0xFFFFFFFFu
#define LP0_RAW_SCAN 32 /* blocks looked at per tick after a start: ready in under 3 s */
typedef struct {
    void *ctx;
    int (*read)(void *ctx, uint32_t page, uint16_t col, void *b, size_t n); /* negative = unreadable */
    int (*program)(void *ctx, uint32_t page, const void *b, size_t n);
    int (*erase)(void *ctx, uint32_t block);
    int (*bad)(void *ctx, uint32_t block); /* 1 bad, 0 good */
    int (*mark)(void *ctx, uint32_t block);
} lp0_nand_t;
enum { LP0_RAW_OFF, LP0_RAW_SCANNING, LP0_RAW_READY, LP0_RAW_ERASING, LP0_RAW_DEAD };
typedef struct {
    uint8_t n;
    uint32_t t0, last;
    uint8_t d[128];
} lp0_raw_run_t;
struct lp0_raw {
    const lp0_nand_t *f;
    uint8_t state;
    uint32_t base[LP0_RAW_BLOCKS]; /* number of the first page in each block */
    uint8_t mark[LP0_RAW_BLOCKS / 8], worn[LP0_RAW_BLOCKS / 8];
    uint32_t next, lost;
    uint16_t block, page, todo, bad;
    uint32_t epoch; /* unix time when the clock read 0. Set it with lp0_raw_clock */
    uint32_t now;   /* the clock at that moment, or at the last sample */
    uint16_t flags;
    uint32_t t0;
    uint16_t used;
    lp0_raw_run_t run[4];
    uint8_t buf[LP0_RAW_BYTES];
};
typedef struct lp0_raw lp0_raw_t;
void lp0_raw_open(lp0_raw_t *r, const lp0_nand_t *f); /* returns at once; lp0_raw_tick does the work */
void lp0_raw_tick(lp0_raw_t *r);                      /* every tick: looks through the chip, or erases, a little at a time */
void lp0_raw_clock(lp0_raw_t *r, uint32_t unix_s, uint32_t now_ms); /* every tick: the clock starts again at 0 every 49.7 days */
/* light: 1 uint32; motion: 3 int16, 1/4096 g; ECG: 1 int16, microvolts. Kept in RAM until a page is full */
void lp0_raw_ppg(lp0_raw_t *r, uint32_t now_ms, uint32_t v);
void lp0_raw_acc(lp0_raw_t *r, uint32_t now_ms, float x_g, float y_g, float z_g);
void lp0_raw_red_ir(lp0_raw_t *r, uint32_t now_ms, uint32_t red, uint32_t ir); /* 2 uint32, only during an SpO2 reading */
void lp0_raw_ecg(lp0_raw_t *r, uint32_t now_ms, const int16_t *uv, int n);
void lp0_raw_flush(lp0_raw_t *r); /* writes what is in RAM: after an ECG, and on the charger */
void lp0_raw_clear(lp0_raw_t *r); /* old pages are gone at once; the chip is erased over the next ticks */
uint32_t lp0_raw_first(const lp0_raw_t *r);
/* bytes of page `seq`; returns its length, or -1 if it is missing or damaged */
int lp0_raw_length(lp0_raw_t *r, uint32_t seq);
int lp0_raw_get(lp0_raw_t *r, uint32_t seq, uint16_t off, void *b, size_t n);
uint32_t lp0_crc32(uint32_t c, const void *d, size_t n); /* as in zip files; start with 0 */
