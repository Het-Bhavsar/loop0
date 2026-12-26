/* Writes an SLG46826 (GreenPAK) over I2C, and tests the LOOP0 file on the bench.
   Plain C with no hardware in it: the caller supplies the bus, the pins and the clock.
   Sources: Renesas SLG46826 datasheet rev. 3.25 (DS) and in-system programming guide rev. 1.5 (PG). */
#ifndef GPAK_H
#define GPAK_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    void *ctx;
    int (*write)(void *ctx, uint8_t address, const uint8_t *data, unsigned length);                 /* 0 = every byte was acknowledged. Length 0 only asks for the address */
    int (*read)(void *ctx, uint8_t address, uint8_t first, uint8_t *data, unsigned length);         /* 0 = done. Repeated start between the two halves */
    void (*wait_ms)(void *ctx, unsigned ms);
} gpak_bus_t;
typedef enum { GPAK_OK = 0, GPAK_NOT_FOUND, GPAK_LOCKED, GPAK_BAD_IMAGE, GPAK_BUS, GPAK_BUSY, GPAK_ERASE_FAILED, GPAK_WRITE_FAILED, GPAK_NOT_RUNNING } gpak_result_t;
typedef struct { uint8_t code; uint8_t pages_written; uint8_t failed_at; uint8_t version; } gpak_report_t;

gpak_result_t gpak_find(const gpak_bus_t *bus, uint8_t *code);
gpak_result_t gpak_program(const gpak_bus_t *bus, const uint8_t image[256], gpak_report_t *report);
gpak_result_t gpak_verify(const gpak_bus_t *bus, const uint8_t image[256], gpak_report_t *report); /* changes nothing */
gpak_result_t gpak_restart(const gpak_bus_t *bus, uint8_t code);                                    /* the same as a power-up */
const char *gpak_text(gpak_result_t r);

/* Bench test of the LOOP0 file. Pin numbers are the chip's own. */
typedef struct {
    void *ctx;
    void (*set)(void *ctx, int pin, int level);   /* 13 kick, 16 charger, 17 LEDs allowed */
    int (*get)(void *ctx, int pin);               /* 2 LED supply, 12 tripped (low), 18 reset (low). 12 and 18 need a pull-up */
    uint32_t (*ms)(void *ctx);
    void (*say)(void *ctx, const char *step, int ok, uint32_t measured_ms);
} gpak_bench_t;
int gpak_bench_test(const gpak_bench_t *b);       /* call straight after gpak_restart(). Returns the number of failed steps */
#ifdef __cplusplus
}
#endif
#endif
