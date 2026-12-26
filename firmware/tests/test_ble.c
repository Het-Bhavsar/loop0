/* The band's real radio code, app/src/ble.c, with a made-up radio and phone. No real radio has run it. */
#include "../app/src/ble.c"
#include <stdio.h>
#include <stdlib.h>
static int n;
#define CHECK(c, m) do { n++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, m); exit(1); } } while (0)
/* the radio */
const struct bt_uuid uuid_hr = {2};
static struct bt_gatt_attr hr_attr = {.uuid = &uuid_hr};
static void (*on_ready)(int);
static bool have_address, advertising, listening = true;
static int adv_fail, slots, sent_n, sent_hr, battery_n;
static int64_t work_at = -1, now;
static struct k_work_delayable *work;
static struct { void (*f)(struct bt_conn *, void *); struct bt_conn *c; } air[64]; /* frames on their way */
static int on_air;
int bt_enable(void (*cb)(int)) { on_ready = cb; return 0; }
int settings_load(void) { have_address = true; return 0; }
int bt_le_adv_start(const struct bt_le_adv_param *p, const struct bt_data *a, size_t x, const struct bt_data *s, size_t y) {
    (void)a, (void)x, (void)s, (void)y;
    CHECK(p->opt == BT_LE_ADV_OPT_CONN, "a phone can connect");
    if (!have_address) return -EAGAIN;
    if (adv_fail) return adv_fail--, -ENOMEM;
    return advertising = true, 0;
}
int bt_unpair(uint8_t id, const void *a) { (void)id; CHECK(!a, "all phones"); return slots = 0; }
int bt_bas_set_battery_level(uint8_t p) { (void)p; return battery_n++, 0; }
void k_work_init_delayable(struct k_work_delayable *w, void (*fn)(struct k_work *)) { w->fn = fn; work = w; }
int k_work_schedule(struct k_work_delayable *w, k_timeout_t t) { (void)w; return work_at = now + t.ms, 1; }
static void later(int64_t ms) { for (int64_t e = now + ms; now <= e; now++) if (work_at == now) { work_at = -1; work->fn(NULL); } }
uint32_t k_uptime_get_32(void) { return (uint32_t)now; }
int k_mutex_lock(struct k_mutex *m, k_timeout_t t) { (void)t; CHECK(!m->held, "no thread locks twice here"); return m->held = 1, 0; }
int k_mutex_unlock(struct k_mutex *m) { return m->held = 0; }
int k_spin_lock(struct k_spinlock *l) { CHECK(!l->held, "spin lock taken twice"); return l->held = 1; }
void k_spin_unlock(struct k_spinlock *l, int k) { (void)k; l->held = 0; }
struct bt_conn *bt_conn_ref(struct bt_conn *c) { CHECK(c->refs > 0, "used after it was freed"); c->refs++; return c; }
void bt_conn_unref(struct bt_conn *c) { CHECK(c->refs-- > 0, "given back twice"); }
int bt_conn_get_security(const struct bt_conn *c) { CHECK(c->refs > 0, "used after it was freed"); return c->security; }
uint16_t bt_gatt_get_mtu(struct bt_conn *c) { CHECK(c->refs > 0, "used after it was freed"); return 247; }
struct bt_gatt_attr *bt_gatt_find_by_uuid(const struct bt_gatt_attr *a, uint16_t k, const struct bt_uuid *u) { (void)a, (void)k; return u == &uuid_hr ? &hr_attr : NULL; }
int bt_gatt_notify_cb(struct bt_conn *c, struct bt_gatt_notify_params *p) {
    CHECK(c->refs > 1, "the radio's own reference and ours");
    if (!c->up) return -ENOTCONN;
    if (!listening) return -EINVAL;
    CHECK(on_air < CONFIG_BT_ATT_TX_COUNT, "Zephyr would block here for up to 30 s, longer than the watchdog waits");
    air[on_air].f = p->func, air[on_air++].c = c;
    sent_n++, sent_hr += p->attr == &hr_attr;
    return 0;
}
static void deliver(void) { while (on_air) on_air--, air[on_air].f(air[on_air].c, NULL); }
/* the band */
static uint8_t got; static uint32_t mid_left; static struct k_mutex lock;
void lp0_receive(lp0_dev_t *d, const uint8_t *b, size_t k) { (void)k; CHECK(lock.held, "commands run under the lock"); mid_left = d->log_left; got = b[0]; if (b[0] == 9) d->log_left = 100; }
int main(void) {
    lp0_dev_t d = {0};
    CHECK(ble_init(&d, &lock) == 0, "starts");
    CHECK(!advertising, "and does not wait for the radio");
    on_ready(0); later(1);
    CHECK(advertising, "a phone can find the band"); /* before 26 Dec 2026 it never could: settings_load was missing */
    advertising = false; adv_fail = 2; cb.recycled(); later(1); CHECK(!advertising, "refused"); later(5000); CHECK(advertising, "tried again until it works");

    static struct bt_conn a = {.refs = 1, .security = 1, .up = true};
    CHECK(!ble_pairing() && !ble_paired() && !ble_room(&d), "no phone");
    cb.connected(&a, 0); CHECK(a.refs == 2 && ble_pairing() && !ble_paired(), "connected, not encrypted");
    a.security = 2; CHECK(ble_paired() && !ble_pairing(), "paired"); CHECK(ble_room(&d) && d.frame_max == 244, "room");
    CHECK(svc_a[2].perm == BT_GATT_PERM_WRITE_ENCRYPT, "commands only from a paired phone");

    /* a download runs, the phone walks away in the middle of the main loop's turn: the numbers must not change under it */
    uint8_t read = 9; on_cmd(&a, NULL, &read, 1, 0, 0); CHECK(got == 9 && d.log_left == 100, "download asked for"); d.stream = 3;
    a.up = false; cb.disconnected(&a, 8); CHECK(d.log_left == 100 && d.stream == 3, "nothing is touched outside the lock");
    CHECK(a.refs == 1 && !ble_paired(), "given back");
    ble_send(&d, &read, 1); CHECK(!sent_n, "nothing is sent to nobody");
    ble_tick(); CHECK(d.log_left == 0 && d.stream == 0 && d.raw_left == 0, "ended by the main loop");
    /* back before the main loop had its turn: the new download must live */
    cb.disconnected(&a, 8); d.log_left = 77; a.up = true; cb.connected(&a, 0); on_cmd(&a, NULL, &read, 1, 0, 0);
    CHECK(mid_left == 0, "the old one ended first"); ble_tick(); CHECK(d.log_left == 100, "the new one lives");

    /* a link that takes nothing: heart rate counts too, so the buffers never run out */
    uint8_t f[20] = {0}; for (int i = 0; i < 100; i++) { ble_send(&d, f, sizeof f); ble_standard(60, (uint8_t)(50 + (i > 3))); } /* the battery figure changes once on the way */
    CHECK(on_air + battery_n <= CONFIG_BT_ATT_TX_COUNT - 1, "room is left for the reply to a write"); CHECK(!ble_room(&d), "downloads wait");
    deliver(); CHECK(ble_room(&d), "and go on"); int h = sent_hr; ble_standard(61, 51); CHECK(sent_hr == h + 1, "heart rate");
    ble_standard(0, 51); CHECK(sent_hr == h + 1, "none without a pulse"); deliver();
    listening = false; for (int i = 0; i < 50; i++) ble_send(&d, f, sizeof f); listening = true; CHECK(ble_room(&d) && a.refs == 2, "a phone that does not listen uses nothing up");
    d.stream = 1; ccc(NULL, 0); ble_tick(); CHECK(!d.stream, "unsubscribed");
    slots = 1; CHECK(ble_forget() && !slots, "the pairing slot is free again");
    printf("radio: %d checks passed\n", n);
    return 0;
}
