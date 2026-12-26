/* Stand-ins for the Zephyr Bluetooth calls in app/src/ble.c. The rules that matter are Zephyr 4.5.1's own: with CONFIG_BT_SETTINGS the
 * radio has no address, and does not advertise, until settings_load has run (hci_core.c, id.c, adv.c); a pairing slot that is taken
 * stays taken until bt_unpair (keys.c). */
#pragma once
#include <sys/types.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define ARG_UNUSED(x) (void)(x)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BUILD_ASSERT(c, m) _Static_assert(c, m)
#define CONFIG_BT_ATT_TX_COUNT 14
#define CONFIG_BT_PERIPHERAL_PREF_MIN_INT 24
#define CONFIG_BT_PERIPHERAL_PREF_MAX_INT 40
#define CONFIG_BT_PERIPHERAL_PREF_LATENCY 9
#define CONFIG_BT_PERIPHERAL_PREF_TIMEOUT 500
#define CONFIG_BT_DEVICE_NAME "LOOP0"
struct k_mutex { int held; };
typedef struct { int64_t ms; } k_timeout_t;
#define K_FOREVER ((k_timeout_t){-1})
#define K_NO_WAIT ((k_timeout_t){0})
#define K_SECONDS(s) ((k_timeout_t){(s) * 1000})
int k_mutex_lock(struct k_mutex *m, k_timeout_t t);
int k_mutex_unlock(struct k_mutex *m);
uint32_t k_uptime_get_32(void);
struct k_spinlock { int held; };
typedef int k_spinlock_key_t;
k_spinlock_key_t k_spin_lock(struct k_spinlock *l);
void k_spin_unlock(struct k_spinlock *l, k_spinlock_key_t k);
struct k_work { int unused; };
struct k_work_delayable { void (*fn)(struct k_work *); };
void k_work_init_delayable(struct k_work_delayable *w, void (*fn)(struct k_work *));
int k_work_schedule(struct k_work_delayable *w, k_timeout_t t);
typedef long atomic_t;
static inline long atomic_get(atomic_t *a) { return *a; }
static inline long atomic_set(atomic_t *a, long v) { long o = *a; return *a = v, o; }
static inline long atomic_inc(atomic_t *a) { return (*a)++; }
static inline long atomic_dec(atomic_t *a) { return (*a)--; }
static inline bool atomic_cas(atomic_t *a, long o, long n) { return *a == o ? (*a = n, true) : false; }
struct bt_uuid { int id; };
struct bt_uuid_128 { struct bt_uuid uuid; uint8_t v[16]; };
#define BT_UUID_128_ENCODE(a, b, c, d, e) (uint8_t)(a)
#define BT_UUID_INIT_128(...) {{1}, {__VA_ARGS__}}
struct bt_conn { int refs, security; bool up; };
struct bt_conn *bt_conn_ref(struct bt_conn *c);
void bt_conn_unref(struct bt_conn *c);
enum { BT_SECURITY_L1 = 1, BT_SECURITY_L2 };
int bt_conn_get_security(const struct bt_conn *c);
struct bt_gatt_attr { const struct bt_uuid *uuid; int perm; void *fn; };
struct bt_gatt_notify_params { const struct bt_uuid *uuid; const struct bt_gatt_attr *attr; const void *data; uint16_t len; void (*func)(struct bt_conn *, void *); void *user_data; };
int bt_gatt_notify_cb(struct bt_conn *c, struct bt_gatt_notify_params *p);
uint16_t bt_gatt_get_mtu(struct bt_conn *c);
struct bt_gatt_attr *bt_gatt_find_by_uuid(const struct bt_gatt_attr *a, uint16_t n, const struct bt_uuid *u);
extern const struct bt_uuid uuid_hr;
#define BT_UUID_HRS_MEASUREMENT (&uuid_hr)
#define BT_ATT_ERR_INVALID_OFFSET 7
#define BT_GATT_ERR(e) (-(e))
enum { BT_GATT_PERM_NONE, BT_GATT_PERM_READ, BT_GATT_PERM_WRITE, BT_GATT_PERM_WRITE_ENCRYPT = 8 };
enum { BT_GATT_CHRC_WRITE = 8, BT_GATT_CHRC_NOTIFY = 16 };
struct svc { const struct bt_gatt_attr *attrs; };
#define BT_GATT_PRIMARY_SERVICE(u) {.uuid = &(u)->uuid}
#define BT_GATT_CHARACTERISTIC(u, prop, p, rd, wr, ud) {.uuid = (u)}, {.uuid = (u), .perm = (p), .fn = (void *)(wr)}
#define BT_GATT_CCC(f, p) {.perm = (p), .fn = (void *)(f)}
#define BT_GATT_SERVICE_DEFINE(n, ...) static const struct bt_gatt_attr n##_a[] = {__VA_ARGS__}; static const struct svc n = {n##_a}
struct bt_data { uint8_t type, len; const uint8_t *data; };
#define BT_DATA(t, d, l) {(t), (l), (const uint8_t *)(d)}
#define BT_DATA_BYTES(t, ...) BT_DATA(t, ((uint8_t[]){__VA_ARGS__}), sizeof((uint8_t[]){__VA_ARGS__}))
enum { BT_DATA_FLAGS = 1, BT_DATA_UUID128_ALL = 7, BT_DATA_NAME_COMPLETE = 9, BT_LE_AD_GENERAL = 2, BT_LE_AD_NO_BREDR = 4, BT_LE_ADV_OPT_CONN = 1, BT_ID_DEFAULT = 0 };
struct bt_le_adv_param { int opt, lo, hi; };
#define BT_LE_ADV_PARAM(o, a, b, p) (&(struct bt_le_adv_param){o, a, b})
int bt_le_adv_start(const struct bt_le_adv_param *p, const struct bt_data *ad, size_t n, const struct bt_data *sd, size_t m);
int bt_enable(void (*cb)(int));
int bt_unpair(uint8_t id, const void *addr);
int bt_bas_set_battery_level(uint8_t p);
int settings_load(void);
struct bt_conn_cb { void (*connected)(struct bt_conn *, uint8_t); void (*disconnected)(struct bt_conn *, uint8_t); void (*recycled)(void); };
#define BT_CONN_CB_DEFINE(n) struct bt_conn_cb n
#define LOG_LEVEL_INF 3
#define LOG_MODULE_REGISTER(...) extern int nothing
#define LOG_ERR(...) (void)0
