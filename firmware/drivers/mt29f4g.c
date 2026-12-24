#include "mt29f4g.h"
#define PIECE 2048 /* longest single transfer: the Apollo4 bus stops at 4,095 bytes */
static int cmd(mt29f_t *d, const uint8_t *c, size_t cn, const uint8_t *tx, uint8_t *rx, size_t n) {
    return d->bus.xfer(d->bus.ctx, c, cn, tx, rx, n) ? MT29F_BUS : MT29F_OK;
}
static int set(mt29f_t *d, uint8_t reg, uint8_t v) {
    uint8_t c[3] = {0x1F, reg, v};
    return cmd(d, c, 3, NULL, NULL, 0);
}
static int get(mt29f_t *d, uint8_t reg, uint8_t *v) {
    uint8_t c[2] = {0x0F, reg};
    return cmd(d, c, 2, NULL, v, 1);
}
/* status register C0h, p.45. Longest waits, p.56: erase 10 ms, program 600 us, read 170 us, power-up 2 ms */
static int ready(mt29f_t *d, uint8_t *s, int step, int limit) {
    for (int t = 0; t <= limit; t += step) {
        d->bus.wait_us(d->bus.ctx, step);
        int e = get(d, 0xC0, s);
        if (e)
            return e;
        if (!(*s & 1))
            return MT29F_OK;
    }
    return MT29F_BUSY;
}
static int row(mt29f_t *d, uint8_t op, uint32_t page) { /* 7 dummy bits, then block and page */
    uint8_t c[4] = {op, (uint8_t)(page >> 16), (uint8_t)(page >> 8), (uint8_t)page};
    return cmd(d, c, 4, NULL, NULL, 0);
}
static int change(mt29f_t *d, uint8_t op, uint32_t page, uint8_t fail, int step, int limit) {
    uint8_t wren = 0x06, s = 0;
    int e = cmd(d, &wren, 1, NULL, NULL, 0);
    e = e ? e : row(d, op, page);
    e = e ? e : ready(d, &s, step, limit);
    return e ? e : s & fail ? MT29F_FAILED : MT29F_OK;
}
int mt29f_init(mt29f_t *d) {
    uint8_t s, id[2], c[2] = {0x9F, 0}, rst = 0xFF, v;
    d->held = -1;
    int e = ready(d, &s, 100, 5000);
    e = e ? e : cmd(d, &rst, 1, NULL, NULL, 0); /* the processor may have restarted in the middle of a job */
    e = e ? e : ready(d, &s, 100, 15000);
    e = e ? e : cmd(d, c, 2, NULL, id, 2); /* one dummy byte, then 2Ch 35h: p.27 */
    if (e)
        return e;
    if (id[0] != 0x2C || id[1] != 0x35)
        return MT29F_WRONG_CHIP;
    e = set(d, 0xB0, 0x10); /* error correction on, normal reads: p.46. A reset leaves this register alone */
    e = e ? e : set(d, 0xA0, 0x00); /* every block is locked after power-up */
    e = e ? e : get(d, 0xB0, &v);
    if (e || v != 0x10)
        return e ? e : MT29F_WRONG_CHIP;
    e = get(d, 0xA0, &v);
    return e ? e : v ? MT29F_WRONG_CHIP : MT29F_OK;
}
static int load(mt29f_t *d, uint32_t page) {
    uint8_t s;
    if (d->held == (int32_t)page)
        return MT29F_OK;
    d->held = -1;
    int e = row(d, 0x13, page);
    e = e ? e : ready(d, &s, 50, 1000);
    if (e)
        return e;
    switch (s >> 4 & 7) { /* p.46 */
    case 0:
        d->held = (int32_t)page;
        return MT29F_OK;
    case 1:
    case 3:
    case 5:
        d->held = (int32_t)page;
        d->fixed++;
        return MT29F_FIXED;
    }
    return MT29F_DAMAGED;
}
static int fetch(mt29f_t *d, uint16_t col, uint8_t *b, size_t n) {
    int e = MT29F_OK;
    for (size_t k; n && !e; n -= k, b += k, col += (uint16_t)k) {
        k = n < PIECE ? n : PIECE;
        uint8_t c[4] = {0x03, (uint8_t)(col >> 8), (uint8_t)col, 0};
        e = cmd(d, c, 4, NULL, b, k);
    }
    return e;
}
int mt29f_read(mt29f_t *d, uint32_t page, uint16_t col, void *b, size_t n) {
    if (page >= MT29F_BLOCKS * MT29F_PAGES || col + n > MT29F_PAGE)
        return MT29F_ARG;
    int r = load(d, page);
    if (r < 0)
        return r;
    int e = fetch(d, col, b, n);
    return e ? e : r;
}
int mt29f_program(mt29f_t *d, uint32_t page, const void *b, size_t n) {
    if (page >= MT29F_BLOCKS * MT29F_PAGES || !n || n > MT29F_PAGE)
        return MT29F_ARG;
    const uint8_t *p = b;
    uint8_t wren = 0x06;
    d->held = -1; /* loading overwrites the chip's buffer */
    int e = cmd(d, &wren, 1, NULL, NULL, 0); /* p.30: write enable comes before the load */
    for (size_t at = 0, k; at < n && !e; at += k) {
        k = n - at < PIECE ? n - at : PIECE;
        /* 02h fills the rest of the buffer with FFh, 84h adds to it */
        uint8_t c[3] = {at ? 0x84 : 0x02, (uint8_t)(at >> 8), (uint8_t)at};
        e = cmd(d, c, 3, p + at, NULL, k);
    }
    return e ? e : change(d, 0x10, page, 8, 100, 2000);
}
/* A factory-bad block has 00h in the first spare byte of its first page (p.49). It must be read before any
 * erase, because erasing can lose it. That byte has no error correction, so one flipped bit is forgiven. */
int mt29f_bad(mt29f_t *d, uint32_t block) {
    uint8_t m;
    if (block >= MT29F_BLOCKS)
        return MT29F_ARG;
    int e = load(d, block * MT29F_PAGES);
    if (e == MT29F_DAMAGED) { /* the spare byte is still there to read */
        e = MT29F_OK;
    }
    e = e < 0 ? e : fetch(d, MT29F_PAGE, &m, 1);
    if (e)
        return e;
    int ones = 0;
    for (; m; m &= (uint8_t)(m - 1))
        ones++;
    return ones < 7;
}
int mt29f_erase(mt29f_t *d, uint32_t block) {
    int e = mt29f_bad(d, block);
    if (e)
        return e < 0 ? e : MT29F_FAILED;
    d->held = -1;
    return change(d, 0xD8, block * MT29F_PAGES, 4, 500, 20000);
}
int mt29f_mark(mt29f_t *d, uint32_t block) {
    uint8_t wren = 0x06, z = 0, c[3] = {0x02, MT29F_PAGE >> 8, 0};
    if (block >= MT29F_BLOCKS)
        return MT29F_ARG;
    d->held = -1;
    change(d, 0xD8, block * MT29F_PAGES, 4, 500, 20000); /* may fail: that is why it is being marked */
    int e = cmd(d, &wren, 1, NULL, NULL, 0);
    e = e ? e : cmd(d, c, 3, &z, NULL, 1);
    e = e ? e : change(d, 0x10, block * MT29F_PAGES, 8, 100, 2000);
    int b = mt29f_bad(d, block);
    return b == 1 ? MT29F_OK : e ? e : MT29F_FAILED;
}
