/* MT29F4G01ABBFD SPI NAND, 512 MB (Micron). Plain C, no OS calls.
 * Written from the public datasheet "4Gb 1.8V x1, x2, x4: SPI NAND", Rev. F 8/19; page numbers point to it. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define MT29F_BLOCKS 2048 /* p.49; at least 2008 of them good */
#define MT29F_PAGES 64
#define MT29F_PAGE 4096
enum {
    MT29F_OK = 0,
    MT29F_FIXED = 1, /* data is right, some bits were corrected */
    MT29F_ARG = -1,
    MT29F_BUS = -2,
    MT29F_WRONG_CHIP = -3,
    MT29F_BUSY = -4,  /* did not finish in time */
    MT29F_DAMAGED = -5, /* more than 8 wrong bits in a sector */
    MT29F_FAILED = -6 /* program or erase failed: treat the block as bad */
};
typedef struct {
    /* one chip-select, SPI mode 0: send cmd, then either send tx or read rx (n bytes; both may be NULL) */
    int (*xfer)(void *ctx, const uint8_t *cmd, size_t cn, const uint8_t *tx, uint8_t *rx, size_t n);
    void (*wait_us)(void *ctx, int us);
    void *ctx;
} mt29f_bus_t;
typedef struct {
    mt29f_bus_t bus;
    int32_t held; /* page now in the chip's own buffer, -1 = none */
    uint32_t fixed;
} mt29f_t;
int mt29f_init(mt29f_t *d);
int mt29f_read(mt29f_t *d, uint32_t page, uint16_t col, void *b, size_t n);
int mt29f_program(mt29f_t *d, uint32_t page, const void *b, size_t n); /* from byte 0, once per page */
int mt29f_erase(mt29f_t *d, uint32_t block); /* refuses a block with the bad mark */
int mt29f_bad(mt29f_t *d, uint32_t block);   /* 1 bad, 0 good, negative = cannot tell */
int mt29f_mark(mt29f_t *d, uint32_t block);  /* for good */
