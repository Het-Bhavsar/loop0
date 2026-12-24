#include "app.h"
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/bluetooth/services/hrs.h>
#define ENC(...) BT_UUID_128_ENCODE(__VA_ARGS__) /* lets the generated id expand first */
static lp0_dev_t *dev;
static struct k_mutex *mtx;
static struct bt_conn *conn;
static struct k_work adv_work;
/* Zephyr makes the caller wait, up to 30 s, when no send buffer is free. That would stall the sensors and trip the
 * 4 s watchdog. So we count frames on their way and never ask for a buffer that may not be there. */
static atomic_t flying;
#define FLY_MAX (CONFIG_BT_ATT_TX_COUNT - 3) /* spare: heart-rate, battery and the reply to a write */
#define FLY_BULK (FLY_MAX - 3)               /* downloads leave room for live data and replies */
BUILD_ASSERT(FLY_BULK >= 2, "raise CONFIG_BT_ATT_TX_COUNT");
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
    dev->now_ms = k_uptime_get_32();
    lp0_receive(dev, b, n);
    k_mutex_unlock(mtx);
    return n;
}
static void ccc(const struct bt_gatt_attr *a, uint16_t v) {
    ARG_UNUSED(a);
    if (!v) {
        dev->stream = 0;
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
    bt_le_adv_start(BT_LE_ADV_PARAM(BT_LE_ADV_OPT_CONN, 1600, 1920, NULL), ad, ARRAY_SIZE(ad), sd,
                    ARRAY_SIZE(sd));
} /* about once a second */
static void up(struct bt_conn *c, uint8_t e) {
    if (!e) {
        atomic_set(&flying, 0);
        conn = bt_conn_ref(c);
    }
}
static void down(struct bt_conn *c, uint8_t r) {
    ARG_UNUSED(c);
    ARG_UNUSED(r);
    if (conn) {
        bt_conn_unref(conn);
        conn = NULL;
    }
    dev->stream = 0;
    dev->log_left = 0;
    dev->raw_left = 0;
}
static void recycled(void) {
    k_work_submit(&adv_work);
}
BT_CONN_CB_DEFINE(cb) = {.connected = up, .disconnected = down, .recycled = recycled};
void ble_send(lp0_dev_t *d, const uint8_t *f, size_t n) {
    ARG_UNUSED(d);
    if (!conn || atomic_get(&flying) >= FLY_MAX) {
        return; /* the link is stuck: drop it, the phone asks again */
    }
    struct bt_gatt_notify_params p = {.attr = &svc.attrs[4], .data = f, .len = n, .func = sent};
    atomic_inc(&flying);
    if (bt_gatt_notify_cb(conn, &p)) {
        sent(conn, NULL);
    }
}
bool ble_room(lp0_dev_t *d) {
    ARG_UNUSED(d);
    return conn && atomic_get(&flying) < FLY_BULK;
}
bool ble_pairing(void) {
    return conn && bt_conn_get_security(conn) < BT_SECURITY_L2;
}
void ble_standard(uint16_t bpm, uint8_t bat) {
    static uint8_t last = 255;
    if (atomic_get(&flying) >= FLY_MAX) {
        return;
    }
    if (bpm) {
        bt_hrs_notify(bpm);
    }
    if (bat != last) {
        bt_bas_set_battery_level(bat);
        last = bat;
    }
}
int ble_init(lp0_dev_t *d, struct k_mutex *l) {
    dev = d;
    mtx = l;
    k_work_init(&adv_work, adv);
    int e = bt_enable(NULL);
    if (!e) {
        k_work_submit(&adv_work);
    }
    return e;
}
