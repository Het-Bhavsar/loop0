/* The whole band on a computer: every file of app/src, the drivers, the core, Ambiq's and TDK's code, unchanged and together, on made-up
 * chips, a made-up radio and a made-up wearer. journey.py and the app's tests drive it over stdin and stdout.
 *   whole_band FOLDER SPEED      FOLDER keeps what outlives a restart: memories, pairing, firmware. SPEED: how many times real time
 * Both ways: length u16, kind u8, bytes. From the phone: c phone id: connect. p: pair. n 0|1: listen. w: write a command. u: write to the
 * update service. d: disconnect. t text: change the world, see world().  From the band: C ok, P ok, W error, N frame, H heart rate,
 * B battery, U update service, D gone, T answer, R restarted.
 * What this cannot show: a real radio, real skin, real chips, and that threads never get in each other's way: here they take turns. */
#define _XOPEN_SOURCE 600
#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#include "whole/whole.h"
#undef main
#include "app.h"
#include "../drivers/bq21061.h"
#include "night_sim.h"
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
int band_main(void);
int fw_minor = 12;
int64_t ns;
static char **args;
static bool loud;
static void die(const char *f, ...) {
    va_list a;
    va_start(a, f);
    fprintf(stderr, "whole band, %.2f s after its start: ", ns * 1e-9);
    vfprintf(stderr, f, a);
    fputc('\n', stderr);
    exit(5);
}
#define MUST(c, ...) do { if (!(c)) die(__VA_ARGS__); } while (0)
void say(const char *f, ...) {
    if (!loud)
        return;
    va_list a;
    va_start(a, f);
    fprintf(stderr, "%10.2f  ", ns * 1e-9);
    vfprintf(stderr, f, a);
    fputc('\n', stderr);
}
/* ---------- the wearer */
struct body body = {.hr = 62, .jitter = 30, .shake = .003, .z = .2, .temp = 24, .blood = 1};
static struct { double beat, rr, last, last_rr; } heartbeat;
static void beats(double t) {
    if (heartbeat.rr <= 0)
        heartbeat.rr = 60 / body.hr, heartbeat.beat = t;
    while (t - heartbeat.beat >= heartbeat.rr) {
        heartbeat.last = heartbeat.beat, heartbeat.last_rr = heartbeat.rr;
        heartbeat.beat += heartbeat.rr;
        heartbeat.rr = 60 / body.hr + body.jitter * .001 * gauss();
    }
}
double pulse_at(double t) {
    beats(t);
    return body.worn ? .8 * body.blood * ppg_wave((float)((t - heartbeat.beat) * body.hr / 60)) + (body.shake > .05 ? 3 * body.shake * rnd() : 0) : 0;
}
double heart_at(double t) {
    beats(t);
    return body.worn && body.finger ? 900 * ecg_wave((float)(t - heartbeat.beat), (float)heartbeat.rr) + 8 * gauss() : 40 * gauss();
}
static bool pack;          /* on the charger pack */
static double battery = 80; /* per cent */
static int64_t night_from = -1; /* a night runs since then */
static void sleeper(void) { /* 25 times a second */
    int i = (int)((ns - night_from) / 40000000);
    if (i >= NIGHT_MIN * 1500) {
        night_from = -1;
        body.shake = .003, body.blood = 1;
        return;
    }
    float o[4];
    night_sample(i, o);
    int m = i / 1500 - 10;
    body.shake = m < 12 || (m >= 200 && m < 209) || (m >= 330 && m < 334) ? .25 : fabs(o[0]) > .05 ? .3 : .004;
    body.z = o[2] > .98f ? .98 : o[2] < -.98f ? -.98 : o[2];
    body.blood = o[3] > 0;
    if (o[3] > 0)
        body.hr = o[3];
}
/* ---------- time: threads take turns, the earliest waker first */
struct thread { ucontext_t c; int64_t wake; void (*f)(void *, void *, void *); bool used; };
static struct thread th[3];
static ucontext_t home;
static int running = -1, held;
static void entry(int k) { th[k].f(NULL, NULL, NULL); die("a thread ended"); }
static void spawn(void (*f)(void *, void *, void *)) {
    for (int k = 0; k < 3; k++)
        if (!th[k].used) {
            th[k] = (struct thread){.f = f, .used = true, .wake = ns};
            getcontext(&th[k].c);
            th[k].c.uc_stack.ss_size = 1 << 20;
            th[k].c.uc_stack.ss_sp = malloc(1 << 20);
            th[k].c.uc_link = &home;
            makecontext(&th[k].c, (void (*)(void))entry, 1, k);
            return;
        }
    die("too many threads");
}
static void sleep_until(int64_t t) {
    MUST(running >= 0, "only a thread may sleep");
    int me = running;
    th[me].wake = t > ns ? t : ns;
    swapcontext(&th[me].c, &home);
    running = me;
}
int32_t k_sleep(k_timeout_t t) { return sleep_until(t.at ? t.ms * 1000000 : ns + t.ms * 1000000), 0; }
int32_t k_msleep(int32_t ms) { return sleep_until(ns + ms * 1000000LL), 0; }
int32_t k_usleep(int32_t us) { return sleep_until(ns + us * 1000LL), 0; }
void k_busy_wait(uint32_t us) { ns += us * 1000LL; }
int64_t k_uptime_get(void) { return ns / 1000000; }
uint32_t k_uptime_get_32(void) { return (uint32_t)(ns / 1000000); }
int64_t k_uptime_ticks(void) { return ns += 2000, (int64_t)(ns * 32768.0 / 1e9); }
uint64_t k_ticks_to_us_near64(uint64_t t) { return (t * 1000000 + 16384) / 32768; }
int k_mutex_lock(struct k_mutex *m, k_timeout_t t) { /* waits its turn, as on the band */
    (void)t;
    while (m->held)
        sleep_until(ns + 100000);
    held++;
    return m->held = 1, 0;
}
int k_mutex_unlock(struct k_mutex *m) { MUST(m->held, "unlocked twice"); held--; return m->held = 0; }
int k_spin_lock(struct k_spinlock *l) { MUST(!l->held, "spin lock taken twice"); return l->held = 1; }
void k_spin_unlock(struct k_spinlock *l, int k) { (void)k; l->held = 0; }
unsigned irq_lock(void) { return 0; }
void irq_unlock(unsigned k) { (void)k; }
void k_thread_create(struct k_thread *t, char *s, size_t n, void (*f)(void *, void *, void *), void *a, void *b, void *c, int prio, int opt, k_timeout_t d) {
    (void)t, (void)s, (void)n, (void)a, (void)b, (void)c, (void)prio, (void)opt, (void)d;
    spawn(f);
}
static struct k_work_delayable *work;
static int64_t work_at = -1;
void k_work_init_delayable(struct k_work_delayable *w, void (*fn)(struct k_work *)) { w->fn = fn; work = w; }
int k_work_schedule(struct k_work_delayable *w, k_timeout_t t) { (void)w; return work_at = ns + t.ms * 1000000, 1; }
/* ---------- what outlives a restart */
#define SLOT 984000
static struct keep {
    double world_s; /* made-up seconds before this start */
    struct body body;
    bool pack, trial, pending, kept;
    double battery;
    int bond, minor[2]; /* the paired phone, -1 = none; firmware in both places */
    size_t len[2];
    int restarts, dog, pak; /* and why */
    uint8_t slot[2][SLOT];
    uint8_t nor[8 << 20];
} *keep;
static char path[512];
static const char *in(const char *f) { static char p[600]; return snprintf(p, sizeof p, "%s/%s", path, f), p; }
static void out(char kind, const void *b, size_t n);
static void restart(const char *why) {
    say("RESTART: %s", why);
    out('R', why, strlen(why));
    keep->world_s += ns * 1e-9;
    keep->body = body, keep->pack = pack, keep->battery = battery;
    keep->restarts++;
    /* MCUboot, in short: a new one that was asked for comes in on trial, one that was not kept goes out. The real one is in test_boot.py */
    if (keep->pending || (keep->trial && !keep->kept)) {
        static uint8_t t[SLOT];
        memcpy(t, keep->slot[0], SLOT), memcpy(keep->slot[0], keep->slot[1], SLOT), memcpy(keep->slot[1], t, SLOT);
        size_t l = keep->len[0];
        int m = keep->minor[0];
        keep->len[0] = keep->len[1], keep->len[1] = l, keep->minor[0] = keep->minor[1], keep->minor[1] = m;
        keep->trial = keep->pending, keep->kept = false;
    } else
        keep->trial = false;
    keep->pending = false;
    nand_save(in("nand"));
    FILE *f = fopen(in("keep"), "wb");
    MUST(f && fwrite(keep, sizeof *keep, 1, f) == 1, "saving");
    fclose(f);
    fcntl(0, F_SETFL, fcntl(0, F_GETFL) & ~O_NONBLOCK);
    execv(args[0], args);
    die("start again: %s", strerror(errno));
}
/* ---------- the phone's side of the wire */
static void put(const void *b, size_t n) {
    for (const uint8_t *p = b; n;) {
        ssize_t k = write(1, p, n);
        if (k < 0 && (errno == EAGAIN || errno == EINTR)) {
            poll(&(struct pollfd){1, POLLOUT, 0}, 1, 100);
            continue;
        }
        if (k <= 0)
            exit(0);
        p += k, n -= (size_t)k;
    }
}
static void out(char kind, const void *b, size_t n) {
    uint8_t h[3] = {(uint8_t)(n + 1), (uint8_t)((n + 1) >> 8), (uint8_t)kind};
    put(h, 3);
    put(b, n);
}
static void answer(const char *f, ...) {
    char s[1200];
    va_list a;
    va_start(a, f);
    int n = vsnprintf(s, sizeof s, f, a);
    va_end(a);
    out('T', s, (size_t)n);
}
/* ---------- the radio. 50 ms between two meetings; the band sleeps through nine of ten when nobody has anything to say */
#define EVENT 50000000LL
#define PER_EVENT 6 /* packets one meeting carries, ASSUMED: phones differ */
const struct gatt_service *gatt;
struct bt_conn_cb *conn_cb;
const struct bt_uuid uuid_hr = {2};
static struct bt_gatt_attr hr_attr = {.uuid = &uuid_hr};
static void (*on_ready)(int);
static bool have_address, advertising, listening;
static struct bt_conn link_;
static double loss; /* share of the meetings that fail */
static int lost_in_a_row, dropped;
static int64_t next_event, talk_until, recycled_at = -1;
static struct packet { char kind; uint16_t n; void (*f)(struct bt_conn *, void *); uint8_t b[520]; } up[32], down[64];
static int up_n, down_n;
int bt_enable(void (*cb)(int)) { return on_ready = cb, 0; }
int settings_load(void) { return have_address = true, 0; }
int bt_le_adv_start(const struct bt_le_adv_param *p, const struct bt_data *a, size_t n, const struct bt_data *s, size_t m) {
    MUST(p->opt == BT_LE_ADV_OPT_CONN && n == 2 && m == 1, "advertising");
    size_t len = 0;
    for (size_t i = 0; i < n; i++)
        len += a[i].len + 2u;
    MUST(len <= 31 && s[0].len + 2 <= 31, "advertising data does not fit: %zu", len);
    if (!have_address)
        return -EAGAIN;
    return advertising = true, 0;
}
struct bt_conn *bt_conn_ref(struct bt_conn *c) { MUST(c->refs > 0, "connection used after it was freed"); return c->refs++, c; }
void bt_conn_unref(struct bt_conn *c) { MUST(c->refs-- > 0, "connection given back twice"); }
int bt_conn_get_security(const struct bt_conn *c) { return c->security; }
uint16_t bt_gatt_get_mtu(struct bt_conn *c) { (void)c; return 247; }
struct bt_gatt_attr *bt_gatt_find_by_uuid(const struct bt_gatt_attr *a, uint16_t n, const struct bt_uuid *u) { (void)a, (void)n; return u == &uuid_hr ? &hr_attr : NULL; }
static int queue(struct packet *q, int *n, int max, char kind, const void *b, size_t len, void (*f)(struct bt_conn *, void *)) {
    if (*n == max)
        return -ENOMEM;
    MUST(len <= sizeof q->b, "packet of %zu bytes", len);
    q[*n].kind = kind, q[*n].n = (uint16_t)len, q[*n].f = f;
    memcpy(q[(*n)++].b, b, len);
    talk_until = ns + 1000000000;
    return 0;
}
int bt_gatt_notify_cb(struct bt_conn *c, struct bt_gatt_notify_params *p) {
    MUST(p->len <= 244, "frame longer than a packet");
    if (!c->up)
        return -ENOTCONN;
    bool hr = p->attr == &hr_attr;
    if (!hr && (!listening || c->security < BT_SECURITY_L2))
        return -EINVAL;
    MUST(down_n < CONFIG_BT_ATT_TX_COUNT, "Zephyr would block here for up to 30 s, longer than the watchdog waits");
    return queue(down, &down_n, 64, hr ? 'H' : 'N', p->data, p->len, p->func);
}
int bt_bas_set_battery_level(uint8_t p) { return link_.up ? queue(down, &down_n, 64, 'B', &p, 1, NULL) : 0; }
int bt_unpair(uint8_t id, const void *a) { (void)id; MUST(!a, "all phones"); keep->bond = -1; if (link_.up) link_.up = false, recycled_at = ns + 100000000; return 0; }
static void hang_up_link(uint8_t why) {
    if (!link_.refs)
        return;
    link_.up = false;
    for (int i = 0; i < down_n; i++)
        if (down[i].f)
            down[i].f(&link_, NULL);
    up_n = down_n = 0;
    conn_cb->disconnected(&link_, why);
    link_.refs--;
    MUST(!link_.refs, "somebody still holds the old connection");
    recycled_at = ns + 10000000;
    listening = false;
    out('D', &why, 1);
}
static void smp_take(const uint8_t *b, size_t n);
/* Commands run in the radio's own thread, as in Zephyr: they may wait for the lock, or for a chip */
static struct packet rx;
static bool rx_busy;
static int rx_thread;
static void radio_thread(void *a, void *b, void *c) {
    (void)a, (void)b, (void)c;
    for (;;) {
        if (!rx_busy) {
            rx_thread = running;
            sleep_until(INT64_MAX);
            continue;
        }
        const struct bt_gatt_attr *at = NULL;
        for (size_t i = 0; i < gatt->n; i++)
            if (gatt->attrs[i].fn && gatt->attrs[i].perm == BT_GATT_PERM_WRITE_ENCRYPT)
                at = &gatt->attrs[i];
        MUST(at, "no command characteristic behind encryption");
        ssize_t (*wr)(struct bt_conn *, const struct bt_gatt_attr *, const void *, uint16_t, uint16_t, uint8_t) = (ssize_t(*)(struct bt_conn *, const struct bt_gatt_attr *, const void *, uint16_t, uint16_t, uint8_t))at->fn;
        ssize_t r = wr(&link_, at, rx.b, rx.n, 0, 0);
        out('W', &(uint8_t){r < 0 ? (uint8_t)-r : 0}, 1);
        rx_busy = false;
    }
}
static void meeting(void) {
    if (loss > 0 && (rnd() + 1) / 2 < loss) {
        if (++lost_in_a_row * 50 >= CONFIG_BT_PERIPHERAL_PREF_TIMEOUT * 10)
            hang_up_link(8);
        return;
    }
    lost_in_a_row = 0;
    for (int k = 0; k < PER_EVENT && up_n && !rx_busy; k++) {
        struct packet p = up[0];
        memmove(up, up + 1, (size_t)--up_n * sizeof *up);
        if (p.kind == 'w') { /* a write with an answer */
            if (link_.security < BT_SECURITY_L2)
                out('W', &(uint8_t){5}, 1); /* insufficient authentication: the phone has to pair first */
            else
                rx = p, rx_busy = true, th[rx_thread].wake = ns;
        } else if (link_.security >= BT_SECURITY_L2)
            smp_take(p.b, p.n);
        if (!link_.up)
            return;
    }
    for (int k = 0; k < PER_EVENT && down_n; k++) {
        struct packet p = down[0];
        memmove(down, down + 1, (size_t)--down_n * sizeof *down);
        out(p.kind, p.b, p.n);
        if (p.f)
            p.f(&link_, NULL);
    }
}
/* ---------- the update service: Zephyr's MCUmgr in short, after its img_mgmt.c. The band's own rules are asked, app/src/update.c */
static struct mgmt_callback *rules[4];
static int rule_n;
static size_t got, want;
static uint8_t sha[32];
static int64_t reboot_at = -1;
void mgmt_callback_register(struct mgmt_callback *c) { rules[rule_n++] = c; }
bool boot_is_img_confirmed(void) { return !keep->trial || keep->kept; }
int boot_write_img_confirmed(void) { return keep->kept = true, 0; }
static bool allowed(uint32_t ev, size_t off) {
    struct img_mgmt_upload_req r = {off};
    struct img_mgmt_upload_check c = {&r};
    int32_t rc = 0;
    uint16_t g = 0;
    bool stop = false;
    for (int i = 0; i < rule_n; i++)
        if (rules[i]->event_id == ev && rules[i]->callback(ev, MGMT_CB_OK, &rc, &g, &stop, ev == MGMT_EVT_OP_IMG_MGMT_DFU_CHUNK ? (void *)&c : NULL, 0) != MGMT_CB_OK)
            return false;
    return true;
}
static uint8_t smp_in[2048], smp_out[1024];
static size_t smp_n, o_n;
static void head(int major, uint64_t v) {
    int k = v < 24 ? 0 : v < 256 ? 1 : v < 65536 ? 2 : 4;
    smp_out[o_n++] = (uint8_t)(major << 5 | (k ? 23 + (k == 4 ? 3 : k) : (int)v));
    for (int i = k - 1; i >= 0; i--)
        smp_out[o_n++] = (uint8_t)(v >> (8 * i));
}
static void text(const char *s) { size_t n = strlen(s); head(3, n); memcpy(smp_out + o_n, s, n); o_n += n; }
static void flag(const char *k, bool v) { text(k); smp_out[o_n++] = v ? 0xf5 : 0xf4; }
static bool image(const uint8_t *b, size_t n, uint8_t hash[32]) { /* finds the SHA-256 in its list */
    if (n < 32 || memcmp(b, "\x3d\xb8\xf3\x96", 4))
        return false;
    size_t at = (size_t)(b[8] | b[9] << 8) + (size_t)(b[12] | b[13] << 8 | b[14] << 16) + (size_t)(b[10] | b[11] << 8);
    for (at += 4; at + 4 <= n; at += 4u + (size_t)(b[at + 2] | b[at + 3] << 8))
        if (b[at] == 0x10 && at + 36 <= n)
            return memcpy(hash, b + at + 4, 32), true;
    return false;
}
struct value { uint64_t u; const uint8_t *b; size_t n; bool there; };
static size_t item(const uint8_t *p, const uint8_t *e, int *major, struct value *v) {
    MUST(p < e, "request cut off");
    int a = p[0] & 31, k = a < 24 ? 0 : a <= 27 ? 1 << (a - 24) : -1;
    *major = p[0] >> 5;
    MUST(k >= 0 && p + 1 + k <= e, "request not understood");
    v->u = k ? 0 : (uint64_t)a;
    for (int i = 0; i < k; i++)
        v->u = v->u << 8 | p[1 + i];
    v->b = p + 1 + k, v->n = *major == 2 || *major == 3 ? (size_t)v->u : 0, v->there = true;
    MUST(v->b + v->n <= e, "request cut off");
    return (size_t)(1 + k) + v->n;
}
static void images(void) {
    text("images");
    smp_out[o_n++] = 0x9f;
    for (int i = 0; i < 2; i++) {
        uint8_t h[32];
        char s[20];
        if (!image(keep->slot[i], keep->len[i], h))
            continue;
        snprintf(s, sizeof s, "%d.%d.%d", keep->slot[i][20], keep->slot[i][21], keep->slot[i][22]);
        smp_out[o_n++] = 0xbf;
        text("slot"), head(0, (uint64_t)i), text("version"), text(s), text("hash"), head(2, 32);
        memcpy(smp_out + o_n, h, 32);
        o_n += 32;
        flag("bootable", true), flag("pending", i && keep->pending), flag("confirmed", i ? keep->trial && !keep->kept : boot_is_img_confirmed()), flag("active", !i), flag("permanent", false);
        smp_out[o_n++] = 0xff;
    }
    smp_out[o_n++] = 0xff;
}
static void smp_take(const uint8_t *b, size_t n) {
    MUST(smp_n + n <= sizeof smp_in, "request too long");
    memcpy(smp_in + smp_n, b, n);
    smp_n += n;
    if (smp_n < 8 || smp_n < 8u + (size_t)(smp_in[2] << 8 | smp_in[3]))
        return;
    int op = smp_in[0] & 7, group = smp_in[4] << 8 | smp_in[5], id = smp_in[7], m;
    struct value off = {0}, len = {0}, data = {0}, hash = {0}, sum = {0};
    const uint8_t *p = smp_in + 8, *e = smp_in + smp_n;
    if (p < e) {
        struct value map, k, v;
        p += item(p, e, &m, &map);
        MUST(m == 5, "a request is a map");
        for (uint64_t i = 0; i < map.u; i++) {
            p += item(p, e, &m, &k);
            p += item(p, e, &m, &v);
#define IS(s) (k.n == sizeof(s) - 1 && !memcmp(k.b, s, k.n))
            if (IS("off")) off = v; else if (IS("len")) len = v; else if (IS("data")) data = v; else if (IS("hash")) hash = v; else if (IS("sha")) sum = v;
        }
    }
    o_n = 8;
    smp_out[o_n++] = 0xbf;
    int rc = -1, err = -1;
    if (op == 0 && group == 1 && id == 0)
        images();
    else if (op == 2 && group == 1 && id == 0) {
        uint8_t h[32];
        if (hash.n == 32 && image(keep->slot[1], keep->len[1], h) && !memcmp(h, hash.b, 32))
            keep->pending = true, images();
        else
            err = 8;
    } else if (op == 2 && group == 1 && id == 1) {
        if (!off.u && data.n < 32)
            err = 23;
        else if (!off.u && memcmp(data.b, "\x3d\xb8\xf3\x96", 4))
            err = 24;
        else if (!off.u && keep->pending)
            err = 9;
        else if (!off.u && !(want && got && sum.n == 32 && !memcmp(sum.b, sha, 32)) && !allowed(MGMT_EVT_OP_IMG_MGMT_DFU_CHUNK, 0))
            rc = MGMT_ERR_EBUSY;
        else {
            if (!off.u && !(want && got && sum.n == 32 && !memcmp(sum.b, sha, 32)))
                want = (size_t)len.u, got = 0, keep->len[1] = 0, memcpy(sha, sum.n == 32 ? sum.b : (const uint8_t[32]){0}, 32);
            if (off.u == got && want && got + data.n <= want && want <= SLOT) {
                memcpy(keep->slot[1] + got, data.b, data.n);
                got += data.n;
            }
            text("off"), head(0, got);
            if (want && got == want) {
                uint8_t h[32];
                keep->len[1] = image(keep->slot[1], want, h) ? want : 0;
                keep->minor[1] = keep->slot[1][21];
                got = want = 0;
            }
        }
    } else if (op == 2 && group == 0 && id == 5) {
        if (allowed(MGMT_EVT_OP_OS_MGMT_RESET, 0))
            reboot_at = ns + 250000000;
        else
            rc = MGMT_ERR_EBUSY;
    } else
        rc = 8;
    if (rc >= 0)
        text("rc"), head(0, (uint64_t)rc);
    if (err >= 0)
        text("err"), smp_out[o_n++] = 0xbf, text("group"), head(0, (uint64_t)group), text("rc"), head(0, (uint64_t)err), smp_out[o_n++] = 0xff;
    smp_out[o_n++] = 0xff;
    memcpy(smp_out, (uint8_t[8]){(uint8_t)(smp_in[0] + 1), 0, (uint8_t)((o_n - 8) >> 8), (uint8_t)(o_n - 8), smp_in[4], smp_in[5], smp_in[6], smp_in[7]}, 8);
    smp_n = 0;
    for (size_t i = 0; i < o_n; i += 244)
        MUST(!queue(down, &down_n, 64, 'U', smp_out + i, o_n - i < 244 ? o_n - i : 244, NULL), "answer does not fit");
}
/* ---------- pins, buses, small parts */
extern struct icm45686_data imu_data;
const struct device devs[DEV_COUNT] = {{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 0}, {6, &imu_data}, {7, 0}, {8, 0}, {9, 0}};
bool device_is_ready(const struct device *d) { return d != NULL; }
static bool pin[P_COUNT], gpak_on;
static int64_t kicked = -1, fed = -1;
static double lit; /* seconds with light */
static void gpak(void) { /* the watchdog chip: light only while kicks come, the band allows it and no charger is there */
    bool now = pin[P_led_en_gpios] && !pack && kicked >= 0 && ns - kicked < 1000000000LL;
    if (now != gpak_on)
        afe_power(gpak_on = now);
}
bool gpio_is_ready_dt(const struct gpio_dt_spec *p) { return p != NULL; }
int gpio_pin_configure_dt(const struct gpio_dt_spec *p, int f) { (void)f; return pin[p->pin] = false, 0; }
int gpio_pin_set_dt(const struct gpio_dt_spec *p, int v) {
    if (p->pin == P_afe_trig_gpios && v && !pin[p->pin])
        afe_trigger();
    pin[p->pin] = v;
    if (p->pin == P_led_en_gpios)
        gpak();
    return 0;
}
int gpio_pin_get_dt(const struct gpio_dt_spec *p) { return p->pin == P_chg_pg_gpios ? pack : pin[p->pin]; }
int gpio_pin_toggle_dt(const struct gpio_dt_spec *p) { return kicked = ns, pin[p->pin] = !pin[p->pin], gpak(), 0; }
int spi_write(const struct device *d, const struct spi_config *c, const struct spi_buf_set *t) { return spi_transceive(d, c, t, NULL); }
int spi_transceive(const struct device *d, const struct spi_config *c, const struct spi_buf_set *t, const struct spi_buf_set *r) {
    bool afe = c->cs.gpio.pin == P_afe_cs_gpios;
    MUST(d->id == (afe ? NODE_spi6 : NODE_spi2), "wrong bus");
    int e = afe ? afe_spi(t, r) : nand_spi(t, r);
    const struct spi_buf_set *l = r ? r : t;
    for (size_t i = 0; i < l->count; i++)
        ns += (int64_t)l->buffers[i].len * 8000000000LL / c->frequency; /* the wires take their time */
    return e;
}
static uint8_t bq[256];
static int64_t bq_heard;
static int64_t play_until = -1;
static int played, taps_seen;
static double charge_ma(void) { return !pack ? 0 : bq[0x13] * (bq[0x14] & 0x80 ? 2.5 : 1.25); }
int i2c_reg_read_byte_dt(const struct i2c_dt_spec *b, uint8_t reg, uint8_t *v) { MUST(b->dev->id == DEV_haptic && reg == 0x0C, "wrong register"); return *v = ns < play_until, 0; }
static bool bq_awake(uint16_t a) { MUST(a == BQ_ADDR, "nobody at %x", a); return pack || pin[P_chg_lp_gpios]; }
int i2c_reg_read_byte(const struct device *d, uint16_t a, uint8_t reg, uint8_t *v) { MUST(d->id == NODE_i2c5, "wrong bus"); return bq_awake(a) ? bq_heard = ns, *v = bq[reg], 0 : -EIO; }
int i2c_reg_write_byte(const struct device *d, uint16_t a, uint8_t reg, uint8_t v) { MUST(d->id == NODE_i2c5, "wrong bus"); return bq_awake(a) ? bq_heard = ns, bq[reg] = v, 0 : -EIO; }
static void bq_defaults(void) { memset(bq, 0, sizeof bq), bq[0x12] = 0x3C, bq[0x13] = 8, bq[0x14] = 2, bq[0x65] = 0x27; }
uint32_t am_hal_pwrctrl_sram_config(am_hal_pwrctrl_sram_memcfg_t *c) { (void)c; return 0; }
int flash_read(const struct device *d, long a, void *b, size_t n) { (void)d; MUST(a >= 0 && a + n <= sizeof keep->nor, "log address"); memcpy(b, keep->nor + a, n); return 0; }
int flash_write(const struct device *d, long a, const void *b, size_t n) {
    (void)d;
    MUST(a >= 0 && a + n <= sizeof keep->nor, "log address");
    for (size_t i = 0; i < n; i++)
        keep->nor[a + (long)i] &= ((const uint8_t *)b)[i];
    return 0;
}
int flash_erase(const struct device *d, long a, size_t n) { (void)d; MUST(a % 4096 == 0 && n % 4096 == 0, "erase"); memset(keep->nor + a, 0xFF, n); return 0; }
static bool motor = true, lamps = true; /* Zephyr starts both drivers awake */
static uint8_t lamp[4], seen_lamp[4];
int led_set_brightness(const struct device *d, uint32_t ch, uint8_t pct) {
    (void)d;
    MUST(lamps, "a light was set while its driver sleeps");
    static const uint8_t place[4] = {2, 1, 0, 3};
    lamp[place[ch]] = pct;
    seen_lamp[place[ch]] = pct > seen_lamp[place[ch]] ? pct : seen_lamp[place[ch]];
    return 0;
}
int pm_device_action_run(const struct device *d, enum pm_device_action a) {
    bool on = a == PM_DEVICE_ACTION_RESUME, *w = d->id == DEV_haptic ? &motor : &lamps;
    MUST(d->id == DEV_haptic || d->id == DEV_light, "wrong part put to sleep");
    if (*w == on)
        return -EALREADY;
    MUST(on || d->id != DEV_haptic || ns >= play_until, "the buzz was cut off");
    MUST(on || d->id != DEV_light || !(lamp[0] | lamp[1] | lamp[2] | lamp[3]), "the lights went out by themselves");
    return *w = on, 0;
}
int drv2605_haptic_config(const struct device *d, int s, const union drv2605_config_data *c) { (void)d, (void)s, (void)c; return 0; }
int haptics_start_output(const struct device *d) { (void)d; MUST(motor, "buzz on a sleeping motor driver"); return play_until = ns + 900000000, played++, 0; }
static float g_now[3];
int sensor_sample_fetch(const struct device *d) {
    if (d->id == DEV_imu) {
        double y = sqrt(1 - body.z * body.z);
        g_now[0] = (float)(body.shake * gauss()), g_now[1] = (float)(y + body.shake * gauss()), g_now[2] = (float)(body.z + body.shake * gauss());
    }
    return 0;
}
static struct sensor_value value(double x) { return (struct sensor_value){(int32_t)x, (int32_t)((x - (int32_t)x) * 1e6)}; }
int sensor_channel_get(const struct device *d, enum sensor_channel c, struct sensor_value *v) {
    if (d->id == DEV_imu)
        for (int i = 0; i < 3; i++)
            v[i] = value(g_now[i] * 9.80665);
    else {
        MUST(c == SENSOR_CHAN_AMBIENT_TEMP, "channel");
        *v = value(body.temp);
    }
    return 0;
}
double sensor_value_to_double(const struct sensor_value *v) { return v->val1 + v->val2 * 1e-6; }
static sensor_trigger_handler_t on_tap;
int sensor_trigger_set(const struct device *d, const struct sensor_trigger *t, sensor_trigger_handler_t h) { MUST(d->id == DEV_imu && t->type == SENSOR_TRIG_MOTION, "trigger"); return on_tap = h, 0; }
int fuel_gauge_get_prop(const struct device *d, int p, union fuel_gauge_prop_val *v) { (void)d, (void)p; return v->relative_state_of_charge_pct = (uint8_t)battery, 0; }
int wdt_install_timeout(const struct device *d, const struct wdt_timeout_cfg *c) { (void)d; MUST(c->window.max == 4000, "watchdog"); return 0; }
int wdt_setup(const struct device *d, uint8_t o) { (void)d, (void)o; return fed = ns, 0; }
int wdt_feed(const struct device *d, int ch) { (void)d, (void)ch; return fed = ns, 0; }
/* ---------- the world */
static int64_t ns_limit, skip_to = -1;
static bool ended;
static void world(char *s) {
    double a = 0, b = 0;
    char w[20] = "";
    sscanf(s, "%19s %lf %lf", w, &a, &b);
#define DO(x) (!strcmp(w, x))
    if (DO("skip")) { /* seconds, as fast as this computer can. Answers when they are over */
        skip_to = ns + (int64_t)(a * 1e9);
        return;
    }
    if (DO("wear")) body.worn = a, body.temp = a ? 33.2 : 24, body.blood = 1;
    else if (DO("heart")) body.hr = a, body.jitter = b;
    else if (DO("move")) body.shake = a;
    else if (DO("finger")) body.finger = a;
    else if (DO("pack")) pack = a, bq_defaults(), gpak();
    else if (DO("battery")) battery = a;
    else if (DO("night")) night_from = ns;
    else if (DO("weak")) loss = a;
    else if (DO("tap")) {
        if (imu_tapped((int)a) && on_tap)
            on_tap(NULL, NULL), taps_seen++;
    } else if (DO("hang")) { /* the main loop stops for so long */
        th[0].wake = ns + (int64_t)(a * 1e9);
    } else if (DO("lamps")) {
        answer("%d %d %d %d", seen_lamp[0], seen_lamp[1], seen_lamp[2], seen_lamp[3]);
        memcpy(seen_lamp, lamp, 4);
        return;
    } else if (DO("status")) {
        char p[200], q[200];
        afe_status(p, sizeof p), nand_status(q, sizeof q);
        answer("uptime=%.2f world=%.2f lit=%.2f buzz=%d motor=%d lamps=%d charge_ma=%.2f bond=%d advertising=%d minor=%d trial=%d kept=%d restarts=%d dog=%d pak=%d dropped=%d battery=%.1f %s %s", ns * 1e-9,
               keep->world_s + ns * 1e-9, lit, played, motor, lamps, charge_ma(), keep->bond, advertising, keep->minor[0], keep->trial, keep->kept, keep->restarts, keep->dog, keep->pak, dropped, battery, p, q);
        return;
    } else {
        answer("unknown: %s", s);
        return;
    }
    answer("ok");
}
static void phone(uint8_t kind, uint8_t *b, size_t n) {
    uint8_t ok = 0;
    switch (kind) {
    case 'c':
        ok = advertising && !link_.refs && loss < 1; /* 1 = out of reach */
        if (ok) {
            advertising = false, lost_in_a_row = 0, up_n = down_n = 0, smp_n = 0;
            link_ = (struct bt_conn){.refs = 1, .security = BT_SECURITY_L1, .up = true};
            next_event = ns + EVENT, talk_until = ns + 5000000000LL;
            conn_cb->connected(&link_, 0);
        }
        out('C', &ok, 1);
        break;
    case 'p': /* a known phone gets in again, a new one only while the slot is free */
        ok = link_.up && (keep->bond < 0 || keep->bond == b[0]);
        if (ok)
            keep->bond = b[0], link_.security = BT_SECURITY_L2;
        out('P', &ok, 1);
        break;
    case 'n': listening = b[0]; if (!b[0]) for (size_t i = 0; i < gatt->n; i++) if (gatt->attrs[i].fn && !gatt->attrs[i].uuid) ((void (*)(const struct bt_gatt_attr *, uint16_t))gatt->attrs[i].fn)(&gatt->attrs[i], 0); break;
    case 'w': case 'u':
        if (!link_.up || queue(up, &up_n, 32, (char)kind, b, n, NULL)) {
            dropped++;
            if (kind == 'w') out('W', (uint8_t[]){255}, 1);
        }
        break;
    case 'd': hang_up_link(0x13); break;
    case 't': b[n] = 0; world((char *)b); break;
    default: die("unknown message %d", kind);
    }
}
static void listen_in(int wait_ms) {
    static uint8_t q[1 << 16];
    static size_t n;
    struct pollfd p = {0, POLLIN, 0};
    if (poll(&p, 1, wait_ms) > 0) {
        ssize_t k = read(0, q + n, sizeof q - n);
        if (k <= 0)
            ended = true;
        else
            n += (size_t)k;
    }
    size_t at = 0;
    while (skip_to < 0 && !held && n - at >= 3 && n - at >= 2u + (size_t)(q[at] | q[at + 1] << 8)) {
        size_t len = (size_t)(q[at] | q[at + 1] << 8);
        static uint8_t m[2048];
        MUST(len && len < sizeof m, "message of %zu bytes", len);
        memcpy(m, q + at + 2, len);
        at += 2 + len;
        phone(m[0], m + 1, len - 1);
    }
    memmove(q, q + at, n - at);
    n -= at;
}
static double wall(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }
static void band_thread(void *a, void *b, void *c) { (void)a, (void)b, (void)c; band_main(); }
int main(int n, char **v) {
    args = v;
    loud = getenv("LOOP0_LOUD");
    MUST(n > 2, "whole_band FOLDER SPEED");
    snprintf(path, sizeof path, "%s", v[1]);
    double speed = atof(v[2]);
    keep = malloc(sizeof *keep);
    FILE *f = fopen(in("keep"), "rb");
    if (f) {
        MUST(fread(keep, sizeof *keep, 1, f) == 1, "reading what was kept");
        fclose(f);
        body = keep->body, pack = keep->pack, battery = keep->battery;
        rng_ += (uint32_t)keep->restarts * 7919;
    } else {
        memset(keep, 0, sizeof *keep);
        memset(keep->nor, 0xFF, sizeof keep->nor);
        keep->bond = -1, keep->minor[0] = 12;
        FILE *w = fopen(in("firmware"), "rb"); /* the one it is born with, if the test brings one */
        if (w)
            keep->len[0] = fread(keep->slot[0], 1, SLOT, w), keep->minor[0] = keep->slot[0][21], fclose(w);
    }
    fw_minor = keep->minor[0];
    nand_load(in("nand"));
    bq_defaults();
    imu_power();
    afe_power(false);
    spawn(band_thread);
    spawn(radio_thread);
    double t0 = wall();
    int64_t second = 0, turn = 0;
    while (!ended) {
        /* how far may time go? */
        ns_limit = skip_to >= 0 ? skip_to : (int64_t)((wall() - t0) * speed * 1e9);
        int next = -1;
        int64_t at = ns + 1000000000;
#define SOON(x) do { if ((x) >= 0 && (x) < at) at = (x), next = -1; } while (0)
        for (int k = 0; k < 3; k++)
            if (th[k].used && (next < 0 ? th[k].wake <= at : th[k].wake < at))
                at = th[k].wake, next = k;
        if (gpak_on && kicked + 1000000001LL < at) at = kicked + 1000000001LL, next = -1; /* the watchdog chip counts by itself */
        if (!held) {
            if (work_at >= 0 && work_at < at) SOON(work_at);
            SOON(recycled_at);
            SOON(reboot_at);
            if (link_.refs && next_event < at) SOON(next_event);
        }
        if (at > ns_limit) {
            if (skip_to >= 0) {
                ns = skip_to > ns ? skip_to : ns;
                skip_to = -1;
                t0 = wall() - ns * 1e-9 / speed;
                answer("ok");
                listen_in(0);
                continue;
            }
            listen_in((int)fmax(1, fmin(50, (at - ns_limit) * 1e-6 / speed)));
            continue;
        }
        if (at > ns) {
            if (gpak_on) lit += (at - ns) * 1e-9;
            ns = at;
        }
        if (gpak_on && ns - kicked > 1000000000LL) gpak();
        if (ns >= second) { /* once a second */
            second = ns + 1000000000;
            battery += pack ? charge_ma() / 120. * 100 / 3600 : -100. / (12 * 86400);
            battery = battery > 100 ? 100 : battery < 0 ? 0 : battery;
            if (pack && ns - bq_heard > 25000000000LL) bq_defaults(); /* its own watchdog */
            gpak();
            if (fed >= 0 && ns - fed > 4000000000LL) keep->dog++, restart("processor watchdog");
            if (kicked >= 0 && ns - kicked > 8000000000LL) keep->pak++, restart("GreenPAK");
        }
        if (night_from >= 0 && ns >= turn) turn = ns + 40000000, sleeper();
        if (next >= 0) {
            running = next;
            swapcontext(&home, &th[next].c);
            running = -1;
            if (on_ready && !held) { void (*r)(int) = on_ready; on_ready = NULL; r(0); }
        } else if (reboot_at >= 0 && reboot_at <= ns) {
            restart("asked for by the phone");
        } else if (work_at >= 0 && work_at <= ns) {
            work_at = -1;
            work->fn(NULL);
        } else if (recycled_at >= 0 && recycled_at <= ns) {
            recycled_at = -1;
            if (link_.refs) hang_up_link(0x16);
            else conn_cb->recycled();
        } else if (link_.refs && next_event <= ns) {
            meeting();
            bool busy = up_n || down_n || ns < talk_until;
            next_event = ns + (busy ? EVENT : EVENT * (CONFIG_BT_PERIPHERAL_PREF_LATENCY + 1));
        }
        static int polls;
        if (!(++polls & 63)) listen_in(0);
    }
    return 0;
}
