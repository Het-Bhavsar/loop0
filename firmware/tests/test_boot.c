/* MCUboot's own code (its simulator's C part, sim/mcuboot-sys/csupport/run.c) with the band's memory map. Built and run by test_boot.py */
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <bootutil/bootutil.h>
#include <bootutil/bootutil_public.h>
#include <bootutil/image.h>
#include <bootutil/sign_key.h>
#include <flash_map_backend/flash_map_backend.h>
#include <sysflash/sysflash.h>
#include "pub.h"
#include "map.h" /* BOOT, SLOT0, SIZE0, SLOT1, SIZE1 from loop0.dts */
#define SECTOR 2048
#define ALIGN 16
struct sim_context { int flash_counter, jumped; uint8_t c_asserts, c_catch_asserts; /* the rest as in run.c */ REST };
struct area { struct flash_area whole, *areas; uint32_t num_areas; uint8_t id; };
struct area_desc { struct area slots[16]; uint32_t num_slots; };
int invoke_boot_go(struct sim_context *, struct area_desc *, struct boot_rsp *, int);
const struct bootutil_key bootutil_keys[] = {{.key = pub, .len = &pub_len}};
const int bootutil_key_cnt = 1;
void *mbedtls_calloc(size_t a, size_t b) { return calloc(a, b); } /* the band's build never calls these */
void mbedtls_free(void *p) { free(p); }
static uint8_t mem[0x200000], *old, *new, *bad;
static size_t old_n, new_n, bad_n;
static struct area_desc *areas, map;
static struct sim_context *ctx;
struct area_desc *sim_get_flash_areas(void) { return areas; }
void sim_set_flash_areas(struct area_desc *a) { areas = a; }
void sim_reset_flash_areas(void) {}
struct sim_context *sim_get_context(void) { return ctx; }
void sim_set_context(struct sim_context *c) { ctx = c; }
void sim_reset_context(void) {}
static int n;
#define CHECK(c, ...) do { n++; if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); exit(1); } } while (0)
static bool in(uint32_t o, uint32_t k) { return (o >= SLOT0 && o + k <= SLOT0 + SIZE0) || (o >= SLOT1 && o + k <= SLOT1 + SIZE1); }
int sim_flash_erase(uint8_t d, uint32_t o, uint32_t k) { (void)d; CHECK(in(o, k) && !(o % SECTOR) && !(k % SECTOR), "erase %x %x", o, k); memset(mem + o, 0xff, k); return 0; }
int sim_flash_read(uint8_t d, uint32_t o, uint8_t *p, uint32_t k) { (void)d; CHECK(in(o, k), "read %x %x", o, k); memcpy(p, mem + o, k); return 0; }
int sim_flash_write(uint8_t d, uint32_t o, const uint8_t *p, uint32_t k) { (void)d; CHECK(in(o, k) && !(o % ALIGN) && !(k % ALIGN), "write %x %x", o, k); memcpy(mem + o, p, k); return 0; }
int sim_flash_write_torn(uint8_t d, uint32_t o, const uint8_t *p, uint32_t k) { (void)d; memcpy(mem + o, p, k); return 0; }
uint32_t sim_flash_align(uint8_t d) { (void)d; return ALIGN; }
uint8_t sim_flash_erased_val(uint8_t d) { (void)d; return 0xff; }
static void area(int i, int id, uint32_t off, uint32_t size) {
    struct area *a = &map.slots[i];
    a->whole = (struct flash_area){.fa_id = (uint8_t)id, .fa_off = off, .fa_size = size};
    a->num_areas = size / SECTOR; a->id = (uint8_t)id; a->areas = calloc(a->num_areas, sizeof *a->areas);
    for (uint32_t k = 0; k < a->num_areas; k++) a->areas[k] = (struct flash_area){.fa_id = (uint8_t)id, .fa_off = off + k * SECTOR, .fa_size = SECTOR};
    map.num_slots = (uint32_t)i + 1;
}
static uint8_t *load(const char *f, size_t *k) { FILE *h = fopen(f, "rb"); CHECK(h, "%s", f); fseek(h, 0, SEEK_END); *k = (size_t)ftell(h); rewind(h); uint8_t *p = malloc(*k); CHECK(fread(p, 1, *k, h) == *k, "read"); fclose(h); return p; }
static int steps; /* writes and erases of the last start */
static bool start(int cut, bool torn) { /* true: MCUboot hands over to a firmware. false: the power went after `cut` steps */
    static struct sim_context c; struct boot_rsp r = {0};
    memset(&c, 0, sizeof c); c.flash_counter = cut ? cut : 1 << 30; c.TORN = torn;
    int e = invoke_boot_go(&c, &map, &r, 0); steps = (1 << 30) - c.flash_counter;
    if (c.jumped) return false;
    CHECK(e == 0, "MCUboot finds nothing to start: a dead band"); CHECK(r.br_image_off == SLOT0, "starts at %x", r.br_image_off);
    return true;
}
static bool runs(const uint8_t *im, size_t k) { return !memcmp(mem + SLOT0, im, k); }
static void setup(const uint8_t *im, size_t k) { /* a band that runs the old firmware, and an upload as MCUmgr leaves it: one sector into slot 1 */
    static struct sim_context c; c.flash_counter = 1 << 30; ctx = &c; areas = &map;
    memset(mem, 0xff, sizeof mem); memcpy(mem + SLOT0, old, old_n); if (im) { memcpy(mem + SLOT1 + SECTOR, im, k); CHECK(!boot_set_pending(0), "asked for"); }
}
static void keep(void) { static struct sim_context c; c.flash_counter = 1 << 30; ctx = &c; CHECK(!boot_set_confirmed(), "kept"); }
int main(int argc, char **v) {
    (void)argc; old = load(v[1], &old_n); new = load(v[2], &new_n); bad = load(v[3], &bad_n); size_t foreign_n; uint8_t *foreign = load(v[4], &foreign_n);
    area(0, FLASH_AREA_IMAGE_PRIMARY(0), SLOT0, SIZE0); area(1, FLASH_AREA_IMAGE_SECONDARY(0), SLOT1, SIZE1);
    setup(NULL, 0); CHECK(start(0, false) && runs(old, old_n), "no upload"); CHECK(steps == 0, "a normal start writes nothing");
    setup(bad, bad_n); CHECK(start(0, false) && runs(old, old_n), "one byte changed on the way: refused");
    setup(foreign, foreign_n); CHECK(start(0, false) && runs(old, old_n), "signed by somebody else: refused");
    setup(new, new_n); CHECK(start(0, false) && runs(new, new_n), "swapped in"); int all = steps;
    CHECK(start(0, false) && runs(old, old_n), "not kept: the old one comes back"); int back = steps;
    CHECK(start(0, false) && runs(old, old_n) && !steps, "and stays");
    setup(new, new_n); start(0, false); keep(); CHECK(start(0, false) && runs(new, new_n) && start(0, false) && runs(new, new_n) && !steps, "kept for good");
    int step = v[5] ? atoi(v[5]) : 1, cuts = 0;
    for (int torn = 0; torn < 2; torn++) for (int k = 1; k <= all; k += step, cuts++) { /* power cut at every write and erase, then a second one a little later */
        setup(new, new_n); CHECK(!start(k, torn), "cut %d", k);
        if (k % 3 || !start(1 + k % 40, torn)) CHECK(start(0, false), "cut %d", k); /* true from the second one: the swap was over before its cut */
        bool there = runs(new, new_n); CHECK(there || runs(old, old_n), "after a cut at %d neither firmware is whole", k); 
        /* half of the very last write, the mark "swapped": MCUboot takes it for a firmware that had its trial. The old one is back, whole */
        CHECK(there || (torn && k == all), "cut %d: the new one is lost", k);
        if (there) { if (k & 1) { keep(); CHECK(start(0, false) && runs(new, new_n), "kept"); } else CHECK(start(0, false) && runs(old, old_n), "back"); }
    }
    for (int k = 1; k <= back; k += step, cuts++) { setup(new, new_n); start(0, false); CHECK(!start(k, k & 1), "cut %d", k); CHECK(start(0, false) && runs(old, old_n), "cut %d on the way back", k); }
    for (int k = 150; k < 2000; k += 50 * step) { /* a watchdog that strikes again and again: every start gets a little further */
        setup(new, new_n); int tries = 1; while (!start(k, false)) CHECK(tries++ < 200, "reset every %d steps: the swap never ends", k);
        CHECK(runs(new, new_n), "reset every %d steps", k);
    }
    printf("new firmware, MCUboot's own code: %d power cuts in a swap of %d steps, the band always starts. %d checks passed\n", cuts, all, n);
    return 0;
}
