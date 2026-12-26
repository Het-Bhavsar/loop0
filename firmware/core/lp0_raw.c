#include "lp0_raw.h"
#define HEAD LP0_RAW_PAGE_SIZE
#define BIT(m, i) ((m)[(i) >> 3] >> ((i) & 7) & 1)
#define SET(m, i) ((m)[(i) >> 3] |= (uint8_t)(1 << ((i) & 7)))
static const uint8_t WIDE[4] = {4, 6, 2, 8}, FULL[4] = {25, 20, 64, 16}; /* bytes per sample; samples per run */
static const uint16_t STEP[4] = {40, 40, 4, 40};                 /* ms between samples */
uint32_t lp0_crc32(uint32_t c, const void *d, size_t n) {
    const uint8_t *p = d;
    c = ~c;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; i++)
            c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
    }
    return ~c;
}
static uint32_t le32(const uint8_t *b) {
    return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
}
/* 1 = a sound page header, 0 = never written, -1 = damaged */
static int head(lp0_raw_t *r, uint32_t page, uint32_t *seq, uint16_t *used, uint32_t *crc) {
    uint8_t h[HEAD];
    if (r->f->read(r->f->ctx, page, 0, h, HEAD) < 0)
        return -1;
    bool blank = true;
    for (int i = 0; i < HEAD; i++)
        blank &= h[i] == 0xFF;
    if (blank)
        return 0;
    if (le32(h) != LP0_RAW_MAGIC || lp0_crc16(h, HEAD - 2) != (h[HEAD - 2] | h[HEAD - 1] << 8))
        return -1;
    *seq = le32(h + 4);
    *crc = le32(h + 16);
    *used = (uint16_t)(h[20] | h[21] << 8);
    return *used <= LP0_RAW_BYTES - HEAD ? 1 : -1;
}
void lp0_raw_open(lp0_raw_t *r, const lp0_nand_t *f) {
    memset(r, 0, sizeof *r);
    memset(r->base, 0xFF, sizeof r->base);
    r->f = f;
    r->state = LP0_RAW_SCANNING;
}
static void retire(lp0_raw_t *r, uint32_t b) {
    r->base[b] = LP0_RAW_NONE;
    if (!BIT(r->mark, b)) {
        SET(r->mark, b);
        r->bad++;
    }
}
static void scan(lp0_raw_t *r) {
    uint32_t seq, crc;
    uint16_t used;
    for (int k = 0; k < LP0_RAW_SCAN && r->todo < LP0_RAW_BLOCKS; k++, r->todo++) {
        uint32_t b = r->todo;
        int bad = r->f->bad(r->f->ctx, b);
        if (bad) {
            retire(r, b);
            continue;
        }
        /* the first page numbers the block. If it is damaged the next ones can do it; a block with a torn first
         * page and nothing after it stays without a number and is reused like an old one */
        for (uint32_t p = 0; p < 4; p++) {
            int h = head(r, b * LP0_RAW_PAGES + p, &seq, &used, &crc);
            if (h == 1)
                r->base[b] = seq - p;
            if (h >= 0)
                break;
        }
    }
    if (r->todo < LP0_RAW_BLOCKS)
        return;
    r->block = LP0_RAW_BLOCKS - 1;
    r->next = 0;
    bool any = false;
    for (uint32_t b = 0; b < LP0_RAW_BLOCKS; b++)
        if (r->base[b] != LP0_RAW_NONE && (!any || r->base[b] >= r->next)) {
            any = true;
            r->next = r->base[b];
            r->block = (uint16_t)b;
        }
    if (any) { /* count every page that holds anything, torn ones too */
        int p = LP0_RAW_PAGES - 1;
        while (p && head(r, r->block * LP0_RAW_PAGES + (uint32_t)p, &seq, &used, &crc) == 0)
            p--;
        r->next += (uint32_t)p + 1;
    }
    /* never write on into a block that may hold a half-written page: start a new one, but only when there is
     * a full page to store, so a band that keeps restarting does not eat its own log */
    r->page = LP0_RAW_PAGES;
    r->state = r->bad >= LP0_RAW_BLOCKS / 2 ? LP0_RAW_DEAD : LP0_RAW_READY;
}
void lp0_raw_tick(lp0_raw_t *r) {
    if (r->state == LP0_RAW_SCANNING)
        scan(r);
    else if (r->state == LP0_RAW_ERASING) {
        for (int k = 0; k < 2 && r->todo < LP0_RAW_BLOCKS; r->todo++) {
            uint32_t b = r->todo;
            if (BIT(r->mark, b) || r->base[b] != LP0_RAW_NONE) /* bad, or already in use again */
                continue;
            k++;
            if (r->f->erase(r->f->ctx, b)) {
                r->f->mark(r->f->ctx, b);
                retire(r, b);
            }
        }
        if (r->todo >= LP0_RAW_BLOCKS)
            r->state = LP0_RAW_READY;
    }
}
static bool open_block(lp0_raw_t *r) {
    for (uint32_t k = 0; k < LP0_RAW_BLOCKS; k++) {
        uint32_t b = r->block = (uint16_t)((r->block + 1u) % LP0_RAW_BLOCKS);
        if (BIT(r->mark, b))
            continue;
        if (BIT(r->worn, b) || r->f->erase(r->f->ctx, b)) {
            r->f->mark(r->f->ctx, b);
            retire(r, b);
            if (r->bad >= LP0_RAW_BLOCKS / 2) /* not wear: the chip or its wiring has failed */
                break;
            continue;
        }
        r->base[b] = r->next;
        r->page = 0;
        return true;
    }
    r->state = LP0_RAW_DEAD;
    return false;
}
static void store(lp0_raw_t *r) {
    if (!r->used)
        return;
    lp0_raw_page_t h = {.magic = LP0_RAW_MAGIC,
                        .seq = r->next,
                        .time = r->epoch + r->t0 / 1000 - (r->t0 > r->now ? 4294967u : 0), /* started before the clock began again */
                        .uptime_ms = r->t0,
                        .crc32 = lp0_crc32(0, r->buf + HEAD, r->used),
                        .used = r->used,
                        .flags = r->flags};
    lp0_raw_page_pack(&h, r->buf);
    uint16_t c = lp0_crc16(r->buf, HEAD - 2);
    r->buf[HEAD - 2] = (uint8_t)c;
    r->buf[HEAD - 1] = (uint8_t)(c >> 8);
    int k = 0;
    for (; k < 4; k++) {
        if (r->page >= LP0_RAW_PAGES && !open_block(r))
            break;
        uint32_t p = r->block * (uint32_t)LP0_RAW_PAGES + r->page;
        if (r->f->program(r->f->ctx, p, r->buf, HEAD + r->used) >= 0) {
            r->page++;
            r->next++;
            break;
        }
        /* the same page goes to the next block. This one keeps its good pages until its turn comes again */
        if (r->page)
            SET(r->worn, r->block);
        else { /* nothing in it to keep */
            r->f->mark(r->f->ctx, r->block);
            retire(r, r->block);
        }
        r->page = LP0_RAW_PAGES;
    }
    if (k == 4 || r->state == LP0_RAW_DEAD)
        r->lost++;
    r->used = 0;
}
static void put(lp0_raw_t *r, int k) { /* one run of samples into the page */
    lp0_raw_run_t *q = &r->run[k];
    uint16_t n = (uint16_t)(q->n * WIDE[k]);
    if (!q->n)
        return;
    int32_t dt = (int32_t)(q->t0 - r->t0);
    if (r->used && (HEAD + r->used + 4 + n > LP0_RAW_BYTES || dt > 30000 || dt < -30000))
        store(r);
    if (!r->used) {
        r->t0 = q->t0;
        dt = 0;
    }
    uint8_t *o = r->buf + HEAD + r->used;
    o[0] = (uint8_t)(k + 1);
    o[1] = q->n;
    o[2] = (uint8_t)dt;
    o[3] = (uint8_t)((uint32_t)dt >> 8);
    memcpy(o + 4, q->d, n);
    r->used += 4 + n;
    q->n = 0;
}
static void add(lp0_raw_t *r, int k, uint32_t now, const uint8_t *v) {
    lp0_raw_run_t *q = &r->run[k];
    if (r->state != LP0_RAW_READY && r->state != LP0_RAW_ERASING)
        return;
    /* a run holds evenly spaced samples: a gap starts a new one */
    if (q->n && ((int32_t)(now - q->last) > STEP[k] * 5 / 2 + 40 || (int32_t)(now - q->t0) > FULL[k] * STEP[k] * 2))
        put(r, k);
    if (!q->n)
        q->t0 = now;
    memcpy(q->d + q->n * WIDE[k], v, WIDE[k]);
    q->last = r->now = now;
    if (++q->n == FULL[k])
        put(r, k);
}
void lp0_raw_clock(lp0_raw_t *r, uint32_t unix_s, uint32_t now) {
    r->epoch = unix_s - now / 1000;
    r->now = now;
}
static void le(uint8_t *o, uint32_t v, int n) {
    for (int i = 0; i < n; i++)
        o[i] = (uint8_t)(v >> 8 * i);
}
void lp0_raw_ppg(lp0_raw_t *r, uint32_t now, uint32_t v) {
    uint8_t b[4];
    le(b, v, 4);
    add(r, 0, now, b);
}
void lp0_raw_red_ir(lp0_raw_t *r, uint32_t now, uint32_t red, uint32_t ir) {
    uint8_t b[8];
    le(b, red, 4);
    le(b + 4, ir, 4);
    add(r, 3, now, b);
}
void lp0_raw_acc(lp0_raw_t *r, uint32_t now, float x, float y, float z) {
    float g[3] = {x, y, z};
    uint8_t b[6];
    for (int i = 0; i < 3; i++) {
        float v = g[i] * 4096;
        le(b + 2 * i, (uint32_t)(int32_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v), 2);
    }
    add(r, 1, now, b);
}
void lp0_raw_ecg(lp0_raw_t *r, uint32_t now, const int16_t *uv, int n) {
    for (int i = 0; i < n; i++) {
        uint8_t b[2];
        le(b, (uint16_t)uv[i], 2);
        add(r, 2, now - (uint32_t)(n - 1 - i) * STEP[2], b);
    }
}
void lp0_raw_flush(lp0_raw_t *r) {
    if (r->state != LP0_RAW_READY && r->state != LP0_RAW_ERASING)
        return;
    for (int k = 0; k < 4; k++)
        put(r, k);
    store(r);
}
void lp0_raw_clear(lp0_raw_t *r) {
    if (r->state != LP0_RAW_READY && r->state != LP0_RAW_ERASING)
        return;
    memset(r->base, 0xFF, sizeof r->base);
    for (int k = 0; k < 4; k++)
        r->run[k].n = 0;
    r->used = 0;
    r->page = LP0_RAW_PAGES;
    r->todo = 0;
    r->state = LP0_RAW_ERASING;
}
uint32_t lp0_raw_first(const lp0_raw_t *r) {
    uint32_t f = r->next;
    for (uint32_t b = 0; b < LP0_RAW_BLOCKS; b++)
        if (r->base[b] < f)
            f = r->base[b];
    return f;
}
static int32_t find(const lp0_raw_t *r, uint32_t seq) {
    int32_t at = -1;
    if (seq >= r->next)
        return -1;
    for (uint32_t b = 0; b < LP0_RAW_BLOCKS; b++)
        if (r->base[b] <= seq && (at < 0 || r->base[b] > r->base[at]))
            at = (int32_t)b;
    if (at < 0 || seq - r->base[at] >= LP0_RAW_PAGES)
        return -1;
    return at * LP0_RAW_PAGES + (int32_t)(seq - r->base[at]);
}
int lp0_raw_length(lp0_raw_t *r, uint32_t seq) {
    uint32_t s, crc;
    uint16_t used;
    int32_t p = find(r, seq);
    return p < 0 || head(r, (uint32_t)p, &s, &used, &crc) != 1 || s != seq ? -1 : HEAD + used;
}
int lp0_raw_get(lp0_raw_t *r, uint32_t seq, uint16_t off, void *b, size_t n) {
    int32_t p = find(r, seq);
    return p < 0 || r->f->read(r->f->ctx, (uint32_t)p, off, b, n) < 0 ? -1 : 0;
}
