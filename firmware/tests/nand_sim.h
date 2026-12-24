/* A stand-in for the MT29F4G01 at the level of its SPI commands, for host tests and the desktop simulator.
 * Built from the same datasheet as the driver, so a shared misreading would not show. It is strict: anything the
 * datasheet forbids counts in nd.broke. */
#pragma once
#include "../drivers/mt29f4g.h"
#include <stdlib.h>
#include <string.h>
#define ND_PAGES (2048 * 64)
#define ND_SIZE 4352
typedef struct {
    uint8_t *cell[ND_PAGES]; /* up to the last byte that is not FFh; NULL = erased */
    uint16_t len[ND_PAGES];
    uint8_t times[ND_PAGES], errs[ND_PAGES]; /* programs since the erase; wrong bits in the worst sector */
    uint8_t factory[2048], bad_erase[2048], bad_prog[2048];
    uint8_t buf[ND_SIZE], st, lock, cfg;
    uint32_t top[2048]; /* next page allowed in the block */
    uint64_t us, busy_until;
    int broke, erases, programs, reads, cut; /* cut: power fails during the n-th program or erase from now */
    bool off, stuck, other;
    const char *why;
} nd_t;
static nd_t nd;
static void nd_bad(const char *w) {
    nd.broke++;
    nd.why = w;
}
static void nd_free(uint32_t p) {
    free(nd.cell[p]);
    nd.cell[p] = NULL;
    nd.len[p] = 0;
}
static void nd_put(uint32_t p, const uint8_t *b) { /* cells only go from 1 to 0 */
    int n = ND_SIZE;
    while (n && b[n - 1] == 0xFF)
        n--;
    if (n > nd.len[p]) {
        nd.cell[p] = realloc(nd.cell[p], (size_t)n);
        memset(nd.cell[p] + nd.len[p], 0xFF, (size_t)(n - nd.len[p]));
        nd.len[p] = (uint16_t)n;
    }
    for (int i = 0; i < n; i++)
        nd.cell[p][i] &= b[i];
}
static void nd_load(uint32_t p) {
    memset(nd.buf, 0xFF, ND_SIZE);
    if (nd.cell[p])
        memcpy(nd.buf, nd.cell[p], nd.len[p]);
    int e = nd.errs[p];
    nd.st = (uint8_t)((nd.st & ~0x70) | (!e ? 0 : e <= 3 ? 1 : e <= 6 ? 3 : e <= 8 ? 5 : 2) << 4);
    if (e > 8)
        for (int i = 0; i < 40; i++)
            nd.buf[i * 97 % 4096] ^= 0x10;
}
static void nd_power(void) { /* power on, or a power cycle */
    nd.off = false;
    nd.lock = 0x7C;
    nd.cfg = 0x10;
    nd.st = 0;
    nd.cut = -1;
    nd.busy_until = nd.us + 2000;
    nd_load(0);
}
static void nd_new(void) {
    for (uint32_t p = 0; p < ND_PAGES; p++)
        free(nd.cell[p]);
    memset(&nd, 0, sizeof nd);
    nd_power();
}
static void nd_factory(uint32_t b) {
    uint8_t z[ND_SIZE];
    memset(z, 0, sizeof z);
    nd.factory[b] = 1;
    nd_put(b * 64, z);
}
static bool nd_cut(void) {
    if (nd.cut < 0 || nd.cut--)
        return false;
    nd.off = true;
    return true;
}
static void nd_change(uint8_t op, uint32_t p) {
    uint32_t b = p / 64;
    nd.st &= (uint8_t)~0x0C;
    if (!(nd.st & 2)) {
        nd_bad("program or erase without write enable");
        return;
    }
    nd.st &= (uint8_t)~2;
    if (nd.lock & 0x7C) {
        nd.st |= op == 0x10 ? 8 : 4;
        return;
    }
    if (op == 0xD8) {
        nd.erases++;
        nd.busy_until = nd.us + 2000;
        if (nd.factory[b])
            nd_bad("erased a factory-bad block");
        if (nd.bad_erase[b]) {
            nd.st |= 4;
            return;
        }
        bool cut = nd_cut();
        for (uint32_t i = b * 64; i < b * 64 + 64; i++) {
            if (cut && rand() % 2) { /* half erased: neither old nor blank */
                nd.errs[i] = 30;
                continue;
            }
            nd_free(i);
            nd.times[i] = nd.errs[i] = 0;
        }
        nd.top[b] = 0;
        return;
    }
    nd.programs++;
    nd.busy_until = nd.us + 240;
    bool mark = true;
    for (int i = 0; i < 4096; i++)
        mark &= nd.buf[i] == 0xFF;
    if (++nd.times[p] > (mark ? 4 : 1))
        nd_bad("page programmed again without an erase");
    if (!mark && p % 64 != nd.top[b])
        nd_bad("pages out of order");
    if (!mark)
        nd.top[b] = p % 64 + 1;
    if (nd_cut()) { /* some of the page made it */
        int n = rand() % 5;
        if (n) {
            for (int i = n * 1000; i < ND_SIZE; i++)
                nd.buf[i] = 0xFF;
            nd_put(p, nd.buf);
            nd.errs[p] = 20;
        }
        return;
    }
    if (nd.bad_prog[b] && !mark) {
        nd.st |= 8;
        nd.errs[p] = 20;
    }
    nd_put(p, nd.buf);
}
static int nd_xfer(void *ctx, const uint8_t *c, size_t cn, const uint8_t *tx, uint8_t *rx, size_t n) {
    (void)ctx;
    nd.us += cn + n; /* 8 MHz */
    if (rx)
        memset(rx, 0xFF, n);
    if (nd.off)
        return 0; /* a dead chip leaves the line high */
    if (cn + n > 4095)
        nd_bad("transfer longer than the Apollo4 bus allows");
    bool busy = nd.stuck || nd.us < nd.busy_until;
    if (busy && c[0] != 0x0F && c[0] != 0xFF && c[0] != 0x9F)
        nd_bad("command while busy");
    size_t need[256] = {0};
    need[0x0F] = need[0x9F] = 2, need[0x1F] = 3, need[0x06] = need[0xFF] = 1, need[0x13] = need[0x10] = need[0xD8] = 4;
    need[0x03] = 4, need[0x02] = need[0x84] = 3;
    if (!need[c[0]] || cn != need[c[0]]) {
        nd_bad("unknown command or wrong length");
        return 0;
    }
    uint32_t p = cn == 4 ? (uint32_t)(c[1] << 16 | c[2] << 8 | c[3]) : 0, col = cn > 2 ? (c[1] << 8 | c[2]) & 0x1FFF : 0;
    switch (c[0]) {
    case 0x0F:
        rx[0] = c[1] == 0xC0 ? (uint8_t)(nd.st | busy) : c[1] == 0xA0 ? nd.lock : c[1] == 0xB0 ? nd.cfg : 0;
        break;
    case 0x1F:
        if (c[1] == 0xA0)
            nd.lock = c[2];
        else if (c[1] == 0xB0)
            nd.cfg = c[2];
        break;
    case 0x9F:
        rx[0] = 0x2C;
        rx[1] = nd.other ? 0x34 : 0x35;
        break;
    case 0xFF:
        nd.st = 0;
        nd.cfg &= 0x3D;
        nd.busy_until = nd.us + 600;
        nd_load(0);
        break;
    case 0x06:
        nd.st |= 2;
        break;
    case 0x13:
        nd.reads++;
        nd.busy_until = nd.us + 90;
        if (p >= ND_PAGES)
            nd_bad("address");
        else
            nd_load(p);
        break;
    case 0x03:
        for (size_t i = 0; i < n; i++)
            rx[i] = nd.buf[(col + i) % ND_SIZE];
        break;
    case 0x02:
        memset(nd.buf, 0xFF, ND_SIZE); /* fall through */
    case 0x84:
        if (!(nd.st & 2))
            nd_bad("load without write enable");
        for (size_t i = 0; i < n && col + i < ND_SIZE; i++)
            nd.buf[col + i] = tx[i];
        break;
    case 0x10:
    case 0xD8:
        if (p >= ND_PAGES)
            nd_bad("address");
        else
            nd_change(c[0], p);
    }
    return 0;
}
static void nd_wait(void *ctx, int us) {
    (void)ctx;
    nd.us += (uint64_t)us;
}
static mt29f_t chip = {.bus = {nd_xfer, nd_wait, NULL}};
#include "lp0_raw.h"
static int o_read(void *c, uint32_t p, uint16_t col, void *b, size_t n) {
    return mt29f_read(c, p, col, b, n);
}
static int o_prog(void *c, uint32_t p, const void *b, size_t n) {
    return mt29f_program(c, p, b, n);
}
static int o_erase(void *c, uint32_t b) {
    return mt29f_erase(c, b);
}
static int o_bad(void *c, uint32_t b) {
    return mt29f_bad(c, b);
}
static int o_mark(void *c, uint32_t b) {
    return mt29f_mark(c, b);
}
static const lp0_nand_t NAND = {&chip, o_read, o_prog, o_erase, o_bad, o_mark};
