#include "gpak.h"
#include <string.h>
#define REGISTERS(code) ((uint8_t)((code) << 3))       /* DS p.129, figure 102 */
#define MEMORY(code) ((uint8_t)((code) << 3 | 2))
enum { PAGES = 14, PAGE = 16, ERASE = 0xE3, RESTART = 0xC8 }; /* page 14 holds the locks, page 15 the maker's data: never touched (PG p.12) */

/* Bits the maker says to skip when comparing (PG p.13, table 4) */
static uint8_t compare_mask(unsigned a)
{
    switch (a) {
    case 0x68: case 0x69: case 0x83: return 0xFE;
    case 0x6A: case 0x6B: return 0xFC;
    case 0x8D: return 0xBF;
    case 0x73: case 0x9D: case 0xC0: return 0x7F;
    case 0x7A: return 0xFF;
    case 0xC9: case 0xCC: case 0xCD: case 0xCE: case 0xCF: return 0;
    }
    return (a >= 0x74 && a <= 0x7F) ? 0 : 0xFF;        /* live values of the logic (DS p.42) */
}
static int page_differs(const uint8_t *want, const uint8_t *got, unsigned first)
{
    for (unsigned i = 0; i < PAGE; i++) if ((want[i] ^ got[i]) & compare_mask(first + i)) return (int)(first + i) + 1;
    return 0;
}
/* The chip does not answer while it erases or writes, 20 ms at most (DS p.131) */
static gpak_result_t wait_ready(const gpak_bus_t *b, uint8_t code)
{
    for (int i = 0; i < 40; i++) { b->wait_ms(b->ctx, 1); if (b->write(b->ctx, MEMORY(code), 0, 0) == 0) return GPAK_OK; }
    return GPAK_BUSY;
}
gpak_result_t gpak_find(const gpak_bus_t *b, uint8_t *code)
{
    /* 1 is the address of a new chip and of our file. 0 is what is left if the power failed between erasing and writing page 12 */
    static const uint8_t TRY[] = { 1, 0 };
    for (unsigned i = 0; i < sizeof TRY; i++)
        if (!b->write(b->ctx, REGISTERS(TRY[i]), 0, 0) && !b->write(b->ctx, MEMORY(TRY[i]), 0, 0)) { *code = TRY[i]; return GPAK_OK; }
    return GPAK_NOT_FOUND;
}
gpak_result_t gpak_restart(const gpak_bus_t *b, uint8_t code)
{
    const uint8_t m[2] = { RESTART, 0x02 };            /* bit 1601, DS p.122 */
    (void)b->write(b->ctx, REGISTERS(code), m, 2);     /* it may restart before it acknowledges, so the answer proves nothing */
    b->wait_ms(b->ctx, 20);
    return GPAK_OK;
}
gpak_result_t gpak_verify(const gpak_bus_t *b, const uint8_t image[256], gpak_report_t *r)
{
    uint8_t got[PAGE]; gpak_result_t e; memset(r, 0, sizeof *r);
    if ((e = gpak_find(b, &r->code))) return e;
    for (int where = 0; where < 2; where++)            /* first the memory, then the settings the chip runs on */
        for (unsigned p = 0; p < PAGES; p++) {
            int bad;
            if (b->read(b->ctx, where ? REGISTERS(r->code) : MEMORY(r->code), (uint8_t)(p * PAGE), got, PAGE)) return GPAK_BUS;
            if ((bad = page_differs(image + p * PAGE, got, p * PAGE))) { r->failed_at = (uint8_t)(bad - 1); return where ? GPAK_NOT_RUNNING : GPAK_WRITE_FAILED; }
            if (p == 0xCB / PAGE) r->version = got[0xCB % PAGE];
        }
    return GPAK_OK;
}
gpak_result_t gpak_program(const gpak_bus_t *b, const uint8_t image[256], gpak_report_t *r)
{
    uint8_t got[PAGE], m[PAGE + 1]; gpak_result_t e; memset(r, 0, sizeof *r);
    /* An image that locks the chip or moves its address could never be undone, so it is refused */
    for (unsigned i = 0xE0; i < 0xF0; i++) if (image[i]) { r->failed_at = (uint8_t)i; return GPAK_BAD_IMAGE; }
    if (image[0xCA] != 0x01) { r->failed_at = 0xCA; return GPAK_BAD_IMAGE; }
    if ((e = gpak_find(b, &r->code))) return e;
    if (b->read(b->ctx, MEMORY(r->code), 0xE0, got, PAGE)) return GPAK_BUS;
    if ((got[0] & 0x0F) || (got[1] & 0x03) || (got[4] & 0x01)) return GPAK_LOCKED;   /* RPR, NPR, PRL: DS p.123 */
    for (unsigned p = 0; p < PAGES; p++) {
        const uint8_t *want = image + p * PAGE; uint8_t first = (uint8_t)(p * PAGE); int same = 0;
        r->failed_at = first;
        if (b->read(b->ctx, MEMORY(r->code), first, got, PAGE)) return GPAK_BUS;
        same = !page_differs(want, got, first);
        if (same) continue;                                                          /* the memory lasts 1,000 writes (DS p.128) */
        m[0] = ERASE; m[1] = (uint8_t)(0x80 | p);
        (void)b->write(b->ctx, REGISTERS(r->code), m, 2);                            /* known fault: it may not acknowledge the last byte (PG p.10). The check below decides */
        if ((e = wait_ready(b, r->code))) return e;
        if (b->read(b->ctx, MEMORY(r->code), first, got, PAGE)) return GPAK_BUS;
        { static const uint8_t zero[PAGE]; int bad = page_differs(zero, got, first); if (bad) { r->failed_at = (uint8_t)(bad - 1); return GPAK_ERASE_FAILED; } }
        m[0] = first; memcpy(m + 1, want, PAGE);
        if (b->write(b->ctx, MEMORY(r->code), m, PAGE + 1)) return GPAK_BUS;
        if ((e = wait_ready(b, r->code))) return e;
        if (b->read(b->ctx, MEMORY(r->code), first, got, PAGE)) return GPAK_BUS;
        { int bad = page_differs(want, got, first); if (bad) { r->failed_at = (uint8_t)(bad - 1); return GPAK_WRITE_FAILED; } }
        r->pages_written++;
    }
    { uint8_t pages = r->pages_written; gpak_restart(b, r->code); e = gpak_verify(b, image, r); r->pages_written = pages; }
    return e;
}
const char *gpak_text(gpak_result_t r)
{
    switch (r) {
    case GPAK_OK: return "ok";
    case GPAK_NOT_FOUND: return "no chip answers";
    case GPAK_LOCKED: return "this chip is locked, nothing was written";
    case GPAK_BAD_IMAGE: return "this file would lock the chip or move its address, nothing was written";
    case GPAK_BUS: return "the I2C bus failed";
    case GPAK_BUSY: return "the chip did not finish in time";
    case GPAK_ERASE_FAILED: return "a page did not erase";
    case GPAK_WRITE_FAILED: return "the memory does not hold the file";
    case GPAK_NOT_RUNNING: return "the memory is right, but the chip does not run on it";
    }
    return "?";
}

/* ---- bench test ---- */
enum { LED = 2, TRIPPED = 12, KICK = 13, CHARGER = 16, ALLOWED = 17, RESET = 18 };
typedef struct { const gpak_bench_t *b; int kick, bad; uint32_t next; } bench_t;
/* Kicks every `period` ms (0 = not at all) until `pin` is `level` or `limit` ms have passed. Returns the time, or limit if it never came */
static uint32_t until(bench_t *t, unsigned period, int pin, int level, uint32_t limit)
{
    const gpak_bench_t *b = t->b; uint32_t start = b->ms(b->ctx), now;
    t->next = start;
    while ((now = b->ms(b->ctx)) - start < limit) {
        if (period && (int32_t)(now - t->next) >= 0) { t->kick ^= 1; b->set(b->ctx, KICK, t->kick); t->next = now + period; }
        if (b->get(b->ctx, pin) == level) return now - start;
    }
    return limit;
}
static void step(bench_t *t, const char *what, uint32_t v, uint32_t low, uint32_t high)
{
    int ok = v >= low && v <= high; t->bad += !ok; t->b->say(t->b->ctx, what, ok, v);
}
int gpak_bench_test(const gpak_bench_t *b)
{
    bench_t t = { b, 0, 0, 0 }; uint32_t v, last;
    b->set(b->ctx, KICK, 0); b->set(b->ctx, CHARGER, 1); b->set(b->ctx, ALLOWED, 1);
    step(&t, "no kick after power-up: light stays off for 10 s", until(&t, 0, LED, 1, 10000), 10000, 10000);
    step(&t, "no kick after power-up: no reset either", until(&t, 0, RESET, 0, 2000), 2000, 2000);
    step(&t, "kicking: light comes on", until(&t, 40, LED, 1, 1000), 0, 150);
    step(&t, "kicking: light stays on, 3 s", until(&t, 40, LED, 0, 3000), 3000, 3000);
    step(&t, "kicking: not reported as tripped", until(&t, 40, TRIPPED, 0, 1000), 1000, 1000);
    step(&t, "kicking: no reset, 3 s", until(&t, 40, RESET, 0, 3000), 3000, 3000);
    b->set(b->ctx, CHARGER, 0); step(&t, "charger in: light off at once", until(&t, 40, LED, 0, 1000), 0, 5);
    b->set(b->ctx, CHARGER, 1); step(&t, "charger out: light back", until(&t, 40, LED, 1, 1000), 0, 5);
    b->set(b->ctx, ALLOWED, 0); step(&t, "not allowed: light off at once", until(&t, 40, LED, 0, 1000), 0, 5);
    b->set(b->ctx, ALLOWED, 1); step(&t, "allowed: light back", until(&t, 40, LED, 1, 1000), 0, 5);
    t.kick ^= 1; b->set(b->ctx, KICK, t.kick); last = b->ms(b->ctx); /* the last kick: everything below is timed from here */
    v = until(&t, 0, LED, 0, 3000); step(&t, "hang: light off 0.95 to 1.2 s after the last kick", v, 950, 1200);
    step(&t, "hang: reported as tripped", until(&t, 0, TRIPPED, 0, 100), 0, 5);
    (void)until(&t, 0, RESET, 0, 12000); v = b->ms(b->ctx) - last; step(&t, "hang: reset 7.7 to 9 s after the last kick", v, 7700, 9000);
    step(&t, "reset pulse 17 to 25 ms long", until(&t, 0, RESET, 1, 1000), 17, 25);
    step(&t, "only one reset, 10 s", until(&t, 0, RESET, 0, 10000), 10000, 10000);
    step(&t, "a kick every 3 s: light stays off, 10 s", until(&t, 3000, LED, 1, 10000), 10000, 10000);
    b->set(b->ctx, ALLOWED, 0); b->set(b->ctx, KICK, 0);
    return t.bad;
}
