/* The raw memory on its SPI wires. It keeps its content over a restart of the band */
#include "whole.h"
#include <stdio.h>
#include "../nand_sim.h"
int nand_spi(const struct spi_buf_set *t, const struct spi_buf_set *r) {
    nd.us = (uint64_t)ns / 1000;
    if (r)
        return nd_xfer(NULL, t->buffers[0].buf, t->buffers[0].len, NULL, r->buffers[1].buf, r->buffers[1].len);
    return nd_xfer(NULL, t->buffers[0].buf, t->buffers[0].len, t->count > 1 ? t->buffers[1].buf : NULL, NULL, t->count > 1 ? t->buffers[1].len : 0);
}
void nand_save(const char *file) {
    FILE *f = fopen(file, "wb");
    if (!f)
        exit(3);
    fwrite(nd.top, sizeof nd.top, 1, f), fwrite(nd.times, sizeof nd.times, 1, f), fwrite(&nd.broke, sizeof nd.broke, 1, f);
    for (uint32_t p = 0; p < ND_PAGES; p++)
        if (nd.len[p])
            fwrite(&p, sizeof p, 1, f), fwrite(&nd.len[p], sizeof nd.len[p], 1, f), fwrite(nd.cell[p], nd.len[p], 1, f);
    fclose(f);
}
void nand_load(const char *file) {
    nd_new();
    FILE *f = fopen(file, "rb");
    if (!f)
        return;
    uint32_t p;
    if (fread(nd.top, sizeof nd.top, 1, f) + fread(nd.times, sizeof nd.times, 1, f) + fread(&nd.broke, sizeof nd.broke, 1, f) != 3)
        exit(3);
    while (fread(&p, sizeof p, 1, f) == 1) {
        if (fread(&nd.len[p], sizeof nd.len[p], 1, f) != 1 || !(nd.cell[p] = malloc(nd.len[p])) || fread(nd.cell[p], nd.len[p], 1, f) != 1)
            exit(3);
    }
    fclose(f);
    nd_power();
}
void nand_status(char *s, size_t n) { snprintf(s, n, "nand_broke=%d nand_programs=%d", nd.broke, nd.programs); if (nd.broke) fprintf(stderr, "raw memory model: %s\n", nd.why); }
