#include "app.h"
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
LOG_MODULE_REGISTER(ble, LOG_LEVEL_INF);
#define ENC(...) BT_UUID_128_ENCODE(__VA_ARGS__) /* lets the generated id expand first */
static lp0_dev_t *dev;
static struct k_mutex *mtx;
static struct bt_conn *conn; /* the radio thread sets and clears it: others take it with held() and give it back */
static struct k_spinlock conn_lock;
static struct bt_conn *held(void) {
    k_spinlock_key_t k = k_spin_lock(&conn_lock);
    struct bt_conn *c = conn ? bt_conn_ref(conn) : NULL;
    k_spin_unlock(&conn_lock, k);
    return c;
}
static struct bt_conn *swap(struct bt_conn *c) {
    k_spinlock_key_t k = k_spin_lock(&conn_lock);
    struct bt_conn *old = conn;
    conn = c;
    k_spin_unlock(&conn_lock, k);
    return old;
}
static struct k_work_delayable adv_work;
/* The phone has gone, or listens no more. Only code that holds the main lock may end a download, so this is just a note to it */
static atomic_t gone;
static void hang_up(void) {
    if (atomic_cas(&gone, 1, 0)) {
        dev->stream = 0;
        dev->log_left = 0;
        dev->raw_left = 0;
    }
}
/* Zephyr makes the caller wait, up to 30 s, when no send buffer is free. That would stall the sensors and trip the
 * 4 s watchdog. So we count frames on their way and never ask for a buffer that may not be there. */
static atomic_t flying;
#define FLY_MAX (CONFIG_BT_ATT_TX_COUNT - 3) /* spare: heart-rate, battery and the reply to a write */
#define FLY_BULK (FLY_MAX - 3)               /* downloads leave room for live data and replies */
BUILD_ASSERT(FLY_BULK >= 2, "raise CONFIG_BT_ATT_TX_COUNT");
/* An iPhone turns down a request outside these limits (Apple QA1931, 2017). Intervals in 1.25 ms, timeout in 10 ms */
#define IV_MIN CONFIG_BT_PERIPHERAL_PREF_MIN_INT
#define IV_MAX CONFIG_BT_PERIPHERAL_PREF_MAX_INT
#define GAP_MS (IV_MAX * 5 / 4 * (CONFIG_BT_PERIPHERAL_PREF_LATENCY + 1)) /* longest silence */
#define TIMEOUT_MS (CONFIG_BT_PERIPHERAL_PREF_TIMEOUT * 10)
BUILD_ASSERT(IV_MIN >= 12 && IV_MIN % 12 == 0 && IV_MIN + 12 <= IV_MAX, "interval");
BUILD_ASSERT(CONFIG_BT_PERIPHERAL_PREF_LATENCY <= 30 && GAP_MS <= 2000, "skips too much");
BUILD_ASSERT(TIMEOUT_MS >= 2000 && TIMEOUT_MS <= 6000 && GAP_MS * 3 < TIMEOUT_MS, "timeout");
static void sent(struct bt_conn *c, void *u) {
    ARG_UNUSED(c);
    ARG_UNUSED(u);
    if (atomic_dec(&flying) <= 0) {
        atomic_set(&flying, 0);
    }
}
static const struct bt_uuid_128 u_svc = BT_UUID_INIT_128(ENC(LP0_UUID_SERVICE)),
                                u_cmd = BT_UUID_INIT_128(ENC(LP0_UUID_COMMAND)),
                                u_evt = BT_UUID_INIT_128(ENC(LP0_UUID_EVENT));
static ssize_t on_cmd(struct bt_conn *c, const struct bt_gatt_attr *a, const void *b, uint16_t n,
                      uint16_t off, uint8_t fl) {
    ARG_UNUSED(c);
    ARG_UNUSED(a);
    ARG_UNUSED(fl);
    if (off) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    k_mutex_lock(mtx, K_FOREVER);
    hang_up(); /* what an earlier phone left behind, before this one's command */
    dev->now_ms = k_uptime_get_32();
    lp0_receive(dev, b, n);
    k_mutex_unlock(mtx);
    return n;
}
static void ccc(const struct bt_gatt_attr *a, uint16_t v) {
    ARG_UNUSED(a);
    if (!v) {
        atomic_set(&gone, 1);
    }
}
/* health data: only a paired, encrypted phone may write or subscribe */
BT_GATT_SERVICE_DEFINE(svc, BT_GATT_PRIMARY_SERVICE(&u_svc),
                       BT_GATT_CHARACTERISTIC(&u_cmd.uuid, BT_GATT_CHRC_WRITE, BT_GATT_PERM_WRITE_ENCRYPT,
                                              NULL, on_cmd, NULL),
                       BT_GATT_CHARACTERISTIC(&u_evt.uuid, BT_GATT_CHRC_NOTIFY, BT_GATT_PERM_NONE, NULL, NULL,
                                              NULL),
                       BT_GATT_CCC(ccc, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE_ENCRYPT));
static const struct bt_data ad[] = {BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
                                    BT_DATA_BYTES(BT_DATA_UUID128_ALL, ENC(LP0_UUID_SERVICE))};
static const struct bt_data sd[] = {
    BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1)};
static void adv(struct k_work *w) {
    ARG_UNUSED(w);
    int e = bt_le_adv_start(BT_LE_ADV_PARAM(BT_LE_ADV_OPT_CONN, 1600, 1920, NULL), ad, ARRAY_SIZE(ad), sd,
                            ARRAY_SIZE(sd));
    if (e && e != -EALREADY) { /* a band that cannot be found is useless: keep trying */
        LOG_ERR("advertising %d", e);
        k_work_schedule(&adv_work, K_SECONDS(2));
    }
} /* about once a second */
static void up(struct bt_conn *c, uint8_t e) {
    if (!e) {
        atomic_set(&flying, 0);
        struct bt_conn *old = swap(bt_conn_ref(c));
        if (old) {
            bt_conn_unref(old);
        }
    }
}
static void down(struct bt_conn *c, uint8_t r) {
    ARG_UNUSED(c);
    ARG_UNUSED(r);
    struct bt_conn *old = swap(NULL);
    if (old) {
        bt_conn_unref(old);
    }
    atomic_set(&gone, 1);
}
static void recycled(void) {
    k_work_schedule(&adv_work, K_NO_WAIT);
}
BT_CONN_CB_DEFINE(cb) = {.connected = up, .disconnected = down, .recycled = recycled};
static void notify(const struct bt_gatt_attr *a, const void *b, size_t n) { /* a full link drops it: the phone sees the gap in seq */
    struct bt_conn *c = held();
    if (!c) {
        return;
    }
    if (a && atomic_get(&flying) < FLY_MAX) {
        struct bt_gatt_notify_params p = {.attr = a, .data = b, .len = (uint16_t)n, .func = sent};
        atomic_inc(&flying);
        if (bt_gatt_notify_cb(c, &p)) { /* not listening, or no longer there */
            sent(c, NULL);
        }
    }
    bt_conn_unref(c);
}
void ble_send(lp0_dev_t *d, const uint8_t *f, size_t n) {
    ARG_UNUSED(d);
    notify(&svc.attrs[4], f, n);
}
bool ble_room(lp0_dev_t *d) {
    struct bt_conn *c = held();
    if (!c) {
        return false;
    }
    d->frame_max = bt_gatt_get_mtu(c) - 3; /* the phone picks it, some time after connecting */
    bt_conn_unref(c);
    return atomic_get(&flying) < FLY_BULK;
}
static int level(void) { /* 0 = no phone, 1 = not encrypted yet, 2 = paired */
    struct bt_conn *c = held();
    int l = !c ? 0 : bt_conn_get_security(c) < BT_SECURITY_L2 ? 1 : 2;
    if (c) {
        bt_conn_unref(c);
    }
    return l;
}
bool ble_pairing(void) {
    return level() == 1;
}
bool ble_paired(void) {
    return level() == 2;
}
/* There is room for one phone only. Without this a lost phone, or a stranger's that was first, would own the band for ever */
bool ble_forget(void) {
    return bt_unpair(BT_ID_DEFAULT, NULL) == 0;
}
void ble_tick(void) {
    hang_up();
}
/* The standard heart rate service, for other apps and sports watches: paired phones only, CONFIG_BT_HRS_DEFAULT_PERM_RW_ENCRYPT */
void ble_standard(uint16_t bpm, uint8_t bat) {
    static uint8_t last = 255;
    if (bpm) { /* sent from here, not with bt_hrs_notify, so that it is counted and cannot block */
        const uint8_t b[2] = {0x06, bpm > 255 ? 255 : (uint8_t)bpm}; /* one byte, on the skin */
        notify(bt_gatt_find_by_uuid(NULL, 0, BT_UUID_HRS_MEASUREMENT), b, sizeof b);
    }
    if (bat != last && atomic_get(&flying) < FLY_BULK) {
        bt_bas_set_battery_level(bat);
        last = bat;
    }
}
static void ready(int e) {
    if (e) {
        LOG_ERR("radio %d", e);
        return;
    }
    /* Zephyr keeps the radio's address and the paired phone here, and does not advertise before they are loaded */
    e = settings_load();
    if (e) {
        LOG_ERR("saved pairing %d", e);
    }
    k_work_schedule(&adv_work, K_NO_WAIT);
}
int ble_init(lp0_dev_t *d, struct k_mutex *l) {
    dev = d;
    mtx = l;
    k_work_init_delayable(&adv_work, adv);
    return bt_enable(ready); /* does not wait: a radio that is slow to answer must not trip the 4 s watchdog */
}
