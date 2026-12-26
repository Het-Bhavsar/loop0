/* The NAND driver and the raw signal log against a strict model of the chip. */
#include "sim.h"
#include "nand_sim.h"
#include <stdio.h>
static int all, bad;
#define CHECK(c, ...)                                                                                        \
    do {                                                                                                     \
        all++;                                                                                               \
        if (!(c)) {                                                                                          \
            if (++bad < 20) {                                                                                \
                printf("FAILED line %d: ", __LINE__);                                                        \
                printf(__VA_ARGS__);                                                                         \
                printf("\n");                                                                                \
            }                                                                                                \
        }                                                                                                    \
    } while (0)
static lp0_raw_t R;
static int boot(void) { /* power cycle and start-up; returns ticks until ready */
    nd_power();
    CHECK(!mt29f_init(&chip), "init");
    lp0_raw_open(&R, &NAND);
    int t = 0;
    for (; R.state == LP0_RAW_SCANNING && t < 1000; t++)
        lp0_raw_tick(&R);
    return t;
}
/* reads one page the way the phone does and checks everything in it */
typedef struct {
    int ppg, acc, ecg;
    uint32_t t0, time;
    uint32_t v[2000], at[2000];
    int16_t uv[2100];
    uint32_t uv_at[2100];
} page_t;
static bool page(uint32_t seq, page_t *o) {
    static uint8_t b[4096];
    int n = lp0_raw_length(&R, seq);
    if (n < 0 || lp0_raw_get(&R, seq, 0, b, (size_t)n))
        return false;
    uint32_t crc, s;
    uint16_t used;
    memcpy(&s, b + 4, 4), memcpy(&o->time, b + 8, 4), memcpy(&o->t0, b + 12, 4), memcpy(&crc, b + 16, 4), memcpy(&used, b + 20, 2);
    if (s != seq || used != n - 28 || lp0_crc32(0, b + 28, used) != crc)
        return false;
    o->ppg = o->acc = o->ecg = 0;
    for (int i = 28; i < n;) {
        int k = b[i], c = b[i + 1], w = k == 1 ? 4 : k == 2 ? 6 : 2, st = k == 3 ? 4 : 40;
        int16_t dt;
        memcpy(&dt, b + i + 2, 2);
        i += 4;
        for (int j = 0; j < c; j++, i += w) {
            uint32_t t = o->t0 + (uint32_t)(dt + j * st);
            if (k == 1)
                memcpy(&o->v[o->ppg], b + i, 4), o->at[o->ppg++] = t;
            else if (k == 2)
                o->acc++;
            else
                memcpy(&o->uv[o->ecg], b + i, 2), o->uv_at[o->ecg++] = t;
        }
        if (k < 1 || k > 3 || i > n)
            return false;
    }
    return true;
}
#define BAD(b) (R.mark[(b) >> 3] >> ((b) & 7) & 1)
static page_t P;
static uint32_t clk;
static void run(int ticks, bool ecg) { /* 40 ms each */
    for (int i = 0; i < ticks; i++, clk += 40) {
        lp0_raw_tick(&R);
        lp0_raw_ppg(&R, clk, clk * 7 + 1);
        lp0_raw_acc(&R, clk, 0.5f, -1, 2);
        if (ecg) {
            int16_t e[10];
            for (int k = 0; k < 10; k++)
                e[k] = (int16_t)((clk - (uint32_t)(9 - k) * 4) % 30011);
            lp0_raw_ecg(&R, clk, e, 10);
        }
    }
}
static uint8_t rx[300], last_status;
static size_t rn, longest;
static int frames;
static uint8_t whole[4096];
static uint32_t got_pages, got_end;
static bool full; /* the radio has no room */
static bool has_room(lp0_dev_t *d) {
    (void)d;
    return !full;
}
static void send(lp0_dev_t *d, const uint8_t *f, size_t n) {
    (void)d;
    memcpy(rx, f, n);
    rn = n;
    longest = n > longest ? n : longest;
    frames++;
    CHECK(lp0_crc16(f, n - 2) == (f[n - 2] | f[n - 1] << 8), "frame check");
    if (f[0] & 128)
        last_status = f[3];
    if (f[0] == LP0_EVT_RAW_PART) {
        int off = f[7] | f[8] << 8;
        memcpy(whole + off, f + 9, n - 11);
        got_pages += off == 0;
    }
    if (f[0] == LP0_EVT_RAW_END)
        memcpy(&got_end, f + 3, 4);
}
static int cmd(lp0_dev_t *d, uint8_t c, const uint8_t *p, uint8_t n) {
    uint8_t b[64];
    lp0_receive(d, b, lp0_frame(b, c, 9, p, n));
    return last_status;
}
int main(void) {
    static uint8_t a[4096], b[4096];
    srand(3);
    /* ---- driver */
    nd_new();
    nd_factory(5);
    nd_wait(NULL, 3000);
    CHECK(mt29f_program(&chip, 0, a, 10) != 0, "locked after power-up: a program must fail");
    nd_power();
    CHECK(!mt29f_init(&chip) && nd.lock == 0 && nd.cfg == 0x10, "start-up unlocks, error correction on");
    nd.other = true;
    CHECK(mt29f_init(&chip) == MT29F_WRONG_CHIP, "3.3 V chip refused");
    nd.other = false;
    nd.stuck = true;
    CHECK(mt29f_init(&chip) == MT29F_BUSY, "stuck chip gives up");
    nd.stuck = false;
    nd.off = true;
    CHECK(mt29f_init(&chip) < 0, "no chip");
    nd_power();
    CHECK(!mt29f_init(&chip), "back again");
    for (int i = 0; i < 4096; i++)
        a[i] = (uint8_t)rand();
    for (int n = 0; n < 30; n++) {
        uint32_t p = 64u * (uint32_t)(100 + n);
        size_t len = n ? (size_t)(1 + rand() % 4096) : 4096;
        CHECK(!mt29f_erase(&chip, p / 64) && !mt29f_program(&chip, p, a, len), "write %zu", len);
        CHECK(!mt29f_read(&chip, p, 0, b, 4096) && !memcmp(a, b, len), "read back");
        for (size_t i = len; i < 4096; i++)
            CHECK(b[i] == 0xFF, "rest stays blank");
        uint16_t c = (uint16_t)(rand() % 4000);
        CHECK(!mt29f_read(&chip, p, c, b, 96) && (c + 96u > len || !memcmp(a + c, b, 96)), "from the middle");
    }
    CHECK(mt29f_read(&chip, 0, 4000, b, 97) == MT29F_ARG && mt29f_read(&chip, ND_PAGES, 0, b, 1) == MT29F_ARG, "limits");
    CHECK(mt29f_bad(&chip, 5) == 1 && mt29f_bad(&chip, 6) == 0, "factory mark");
    CHECK(mt29f_erase(&chip, 5) == MT29F_FAILED && nd.broke == 0, "a factory-bad block is never erased");
    int want[] = {0, 1, 1, 1, 1, 1, 1, 1, 1, MT29F_DAMAGED, MT29F_DAMAGED};
    for (int e = 0; e <= 10; e++) {
        nd.errs[64 * 100] = (uint8_t)e;
        chip.held = -1;
        CHECK(mt29f_read(&chip, 64 * 100, 0, b, 4096) == want[e], "%d wrong bits", e);
    }
    nd.bad_erase[7] = 1;
    CHECK(mt29f_erase(&chip, 7) == MT29F_FAILED && !mt29f_mark(&chip, 7) && mt29f_bad(&chip, 7) == 1, "worn block marked");
    CHECK(!nd.broke, "rules of the chip: %s", nd.why);
    printf("driver: %d checks, chip rules broken %d times\n", all, nd.broke);

    /* ---- raw log: an hour of signals, every sample checked */
    nd_new();
    for (int i = 0; i < 40; i++)
        nd_factory((uint32_t)rand() % 2048);
    nd_factory(0);
    int ticks = boot();
    CHECK(R.state == LP0_RAW_READY && !R.next && ticks <= 65, "new chip ready after %d ticks", ticks);
    uint64_t us0 = nd.us;
    clk = 5000;
    R.epoch = 1800000000;
    run(25 * 3600, false);
    run(25 * 30, true);
    lp0_raw_flush(&R);
    uint32_t t = 5000, n_ppg = 0, n_ecg = 0, uv_t = 0;
    for (uint32_t s = lp0_raw_first(&R); s < R.next; s++) {
        CHECK(page(s, &P), "page %u", s);
        CHECK(P.time == 1800000000 + P.t0 / 1000, "page time");
        for (int i = 0; i < P.ppg; i++, t += 40, n_ppg++)
            CHECK(P.at[i] == t && P.v[i] == t * 7 + 1, "light sample %u", n_ppg);
        for (int i = 0; i < P.ecg; i++, n_ecg++) {
            CHECK(P.uv[i] == (int16_t)(P.uv_at[i] % 30011) && (!uv_t || P.uv_at[i] == uv_t + 4), "ECG sample %u", n_ecg);
            uv_t = P.uv_at[i];
        }
    }
    CHECK(n_ppg == 25 * 3630 && n_ecg == 7500 && !R.lost, "%u light, %u ECG samples", n_ppg, n_ecg);
    double pages_h = R.next - 25.0 * 30 * 10 * 2 / 4000;
    printf("raw log: %u light and %u ECG samples back exactly; %.0f pages an hour, room for %.1f days\n", n_ppg, n_ecg,
           pages_h, 2008 * 64 / pages_h / 24);
    printf("raw log: chip busy or talking %.2f s in that hour\n", (double)(nd.us - us0) / 1e6);
    CHECK(2008 * 64 / pages_h / 24 > 14, "14 days must fit");

    /* a gap in the samples must not shift what follows */
    uint32_t from = R.next;
    run(10, false);
    clk += 3000;
    uint32_t gap = clk;
    run(10, false);
    lp0_raw_flush(&R);
    CHECK(page(from, &P) && P.ppg == 20 && P.at[9] == gap - 3040 && P.at[10] == gap, "gap keeps its place");
    /* motion alone for a long time: a page must not outgrow its time field */
    from = R.next;
    for (int i = 0; i < 3000; i++, clk += 40)
        lp0_raw_ppg(&R, clk, clk * 7 + 1);
    lp0_raw_flush(&R);
    for (uint32_t s = from, k = clk - 120000; s < R.next; s++) {
        CHECK(page(s, &P), "light only");
        for (int i = 0; i < P.ppg; i++, k += 40)
            CHECK(P.at[i] == k, "time field");
    }

    /* ---- restarts do not eat the log */
    uint32_t keep = R.next, first = lp0_raw_first(&R);
    int e0 = nd.erases;
    for (int i = 0; i < 100; i++) {
        boot();
        run(100, false); /* 4 s, then the power goes */
        CHECK(R.next == keep && lp0_raw_first(&R) == first, "restart %d", i);
    }
    CHECK(nd.erases == e0, "100 short starts erased %d blocks", nd.erases - e0);

    /* ---- power cuts at random moments */
    for (int i = 0; i < 400; i++) {
        uint32_t was = R.next, sure;
        nd.cut = rand() % 6;
        do {
            sure = R.next;
            run(rand() % 60 + 1, false);
            lp0_raw_flush(&R);
        } while (!nd.off && R.next < was + 8);
        if (!nd.off)
            sure = R.next;
        boot();
        CHECK(R.next >= sure, "numbers never go back: %u after %u", R.next, sure);
        for (uint32_t s = was; s < sure; s++)
            CHECK(page(s, &P), "page %u written before the cut", s);
        uint32_t p = R.next;
        run(30, false);
        lp0_raw_flush(&R);
        CHECK(page(p, &P) && P.ppg == 30, "page after the cut");
    }
    CHECK(page(0, &P), "the oldest page is still there");
    CHECK(!nd.broke, "rules of the chip: %s", nd.why);
    printf("raw log: 400 power cuts, nothing lost that was stored\n");

    /* ---- blocks that wear out */
    uint16_t b0 = R.bad;
    from = R.next;
    for (int i = 1; i < 60; i++) {
        uint32_t k = (R.block + (uint32_t)i) % 2048;
        nd.bad_erase[k] = i % 5 == 1;
        nd.bad_prog[k] = i % 7 == 2;
    }
    for (int i = 0; i < 64 * 40; i++) {
        lp0_raw_ppg(&R, clk, clk * 7 + 1);
        clk += 40;
        lp0_raw_flush(&R);
        if (i == 700)
            boot();
    }
    for (uint32_t s = from; s < R.next; s++)
        CHECK(page(s, &P) && P.ppg == 1, "page %u around worn blocks", s);
    CHECK(R.next - from == 64 * 40 && !R.lost && R.bad > b0 + 5, "%u pages, lost %u, %u more bad", R.next - from, R.lost, R.bad - b0);
    /* one wears out half way: its good pages stay, and it is retired when its turn comes again */
    memset(nd.bad_prog, 0, sizeof nd.bad_prog);
    boot();
    from = R.next;
    for (int i = 0; i < 100; i++) {
        if (i == 30)
            nd.bad_prog[R.block] = 1;
        lp0_raw_ppg(&R, clk += 40, 1);
        lp0_raw_flush(&R);
    }
    boot();
    for (uint32_t s = from; s < from + 100; s++)
        CHECK(page(s, &P), "page %u of a block that failed half way", s);

    /* ---- once round the ring */
    memset(nd.bad_prog, 0, sizeof nd.bad_prog);
    memset(nd.bad_erase, 0, sizeof nd.bad_erase);
    from = R.next;
    for (uint32_t i = 0; i < 140000; i++) {
        lp0_raw_ppg(&R, clk += 40, i);
        lp0_raw_flush(&R);
    }
    first = lp0_raw_first(&R);
    uint32_t held = R.next - first, good = (2048u - R.bad) * 64;
    CHECK(R.next == from + 140000 && held > good - 64 && held <= good, "held %u of %u", held, good);
    CHECK(!page(first - 1, &P) && page(first, &P) && page(R.next - 1, &P), "ends of the ring");
    uint32_t nx = R.next;
    boot();
    CHECK(R.next == nx && lp0_raw_first(&R) == first, "same after a restart");
    for (int i = 0; i < 2000; i++)
        CHECK(page(first + (uint32_t)rand() % held, &P) && P.ppg == 1, "random page");
    CHECK(!nd.broke, "rules of the chip: %s", nd.why);
    printf("raw log: ring wrapped, %u pages held, %u bad blocks avoided\n", held, R.bad);

    /* ---- over the protocol */
    lp0_safety_t sf = {0};
    lp0_dev_t d = {.send = send, .room = has_room, .raw = &R, .safety = &sf};
    uint8_t rd[8], er[4] = {0x53, 0x41, 0x52, 0x45}, no[4] = {1, 2, 3, 4};
    run(25 * 60, true);
    lp0_raw_flush(&R);
    CHECK(!cmd(&d, LP0_CMD_RAW_INFO, NULL, 0) && rn == 5 + 1 + LP0_RAW_INFO_SIZE, "info");
    uint32_t lo;
    memcpy(&lo, rx + 4, 4);
    CHECK(lo == lp0_raw_first(&R) && rx[4 + 14] == LP0_RAW_READY, "info values");
    uint32_t want1 = R.next - 5, cnt = 1;
    memcpy(rd, &want1, 4), memcpy(rd + 4, &cnt, 4);
    got_pages = 0;
    CHECK(!cmd(&d, LP0_CMD_RAW_READ, rd, 8) && cmd(&d, LP0_CMD_RAW_READ, rd, 8) == LP0_ST_BUSY, "one download at a time");
    full = true;
    frames = 0;
    for (int i = 0; i < 100; i++)
        lp0_raw_pump(&d, 4);
    CHECK(!frames, "waits while the radio is full");
    full = false;
    while (lp0_raw_pump(&d, 4)) {
    }
    int len = lp0_raw_length(&R, want1);
    CHECK(got_pages == 1 && got_end == want1 + 1 && !lp0_raw_get(&R, want1, 0, b, (size_t)len) && !memcmp(b, whole, (size_t)len), "page over the air");
    d.frame_max = 182;
    longest = 0, got_pages = 0;
    memcpy(rd, &want1, 4), memcpy(rd + 4, &cnt, 4);
    cmd(&d, LP0_CMD_RAW_READ, rd, 8);
    while (lp0_raw_pump(&d, 4)) {
    }
    CHECK(got_pages == 1 && longest == 182 && !memcmp(b, whole, (size_t)len), "page over a link with short packets, longest frame %d", (int)longest);
    d.frame_max = 0;
    nd.errs[(R.block * 64u + R.page - 3u)] = 20; /* a page that has gone bad is skipped, not sent wrong */
    chip.held = -1;
    want1 = R.next - 4, cnt = 0xFFFFFFFF;
    memcpy(rd, &want1, 4), memcpy(rd + 4, &cnt, 4);
    got_pages = 0;
    cmd(&d, LP0_CMD_RAW_READ, rd, 8);
    while (lp0_raw_pump(&d, 4)) {
    }
    CHECK(got_pages == 3 && got_end == R.next, "damaged page skipped: %u", got_pages);
    CHECK(cmd(&d, LP0_CMD_RAW_ERASE, no, 4) == LP0_ST_BAD_ARGUMENT && page(R.next - 1, &P), "erase needs its key");

    /* ---- erase, a little at a time, while recording goes on */
    nx = R.next;
    e0 = nd.erases;
    CHECK(!cmd(&d, LP0_CMD_RAW_ERASE, er, 4) && nd.erases == e0, "erase returns at once");
    CHECK(lp0_raw_first(&R) == R.next && !page(nx - 1, &P), "old pages are gone at once");
    int most = 0, tk = 0;
    for (; R.state == LP0_RAW_ERASING && tk < 5000; tk++) {
        int e1 = nd.erases;
        run(1, false);
        most = nd.erases - e1 > most ? nd.erases - e1 : most;
    }
    CHECK(R.state == LP0_RAW_READY && most <= 3, "%d ticks, at most %d erases in one", tk, most);
    lp0_raw_flush(&R);
    uint32_t pages = 0;
    for (uint32_t p = 0; p < ND_PAGES; p++)
        pages += nd.cell[p] && nd.cell[p][0] != 0xFF && !BAD(p / 64); /* a block that refuses to erase keeps its old data */
    CHECK(pages == R.next - nx, "%u pages left on the chip, %u recorded since", pages, R.next - nx);
    for (uint32_t s = nx; s < R.next; s++)
        CHECK(page(s, &P), "recorded during the erase");
    printf("raw log: erased in %.0f s without stopping the recording\n", tk * 0.04);

    /* ---- a chip that dies */
    for (int i = 0; i < 2048; i++)
        nd.bad_erase[i] = nd.bad_prog[i] = 1;
    run(25 * 60 * 30, false);
    CHECK(R.state == LP0_RAW_DEAD || R.lost, "a dead chip is reported");
    run(2000, false);
    CHECK(cmd(&d, LP0_CMD_RAW_INFO, NULL, 0) == 0, "still answers");
    nd_new();
    CHECK(!cmd(&d, LP0_CMD_GET_INFO, NULL, 0), "the rest goes on");

    /* ---- random commands */
    boot();
    run(3000, true);
    lp0_raw_flush(&R);
    d.raw_left = 0;
    for (int i = 0; i < 100000; i++) {
        uint8_t q[8];
        for (int k = 0; k < 8; k++)
            q[k] = (uint8_t)rand();
        if (i % 4 == 0)
            q[1] = q[2] = q[3] = 0;
        cmd(&d, (uint8_t)(LP0_CMD_RAW_INFO + rand() % 2), q, rand() % 2 ? 8 : (uint8_t)(rand() % 9));
        lp0_raw_pump(&d, 3);
        if (i % 1000 == 0)
            d.raw_left = 0;
    }
    CHECK(!nd.broke, "rules of the chip: %s", nd.why);
    printf("%d checks, %d failed\n", all, bad);
    return bad != 0;
}
