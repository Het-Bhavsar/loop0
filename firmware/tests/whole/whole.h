/* Stand-ins for every Zephyr 4.5.1 call in app/src, so that all files of the band's firmware run together on a computer, unchanged.
 * What the calls do is in whole_band.c and in the chip models. Time is made up: it only passes while everybody sleeps. */
#pragma once
#include <sys/types.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define CONFIG_PM 1
#define CONFIG_PM_DEVICE_RUNTIME 1
#define CONFIG_SERIAL 0
#define CONFIG_UART_INTERRUPT_DRIVEN 0
#define CONFIG_BOOTLOADER_MCUBOOT 1
#define CONFIG_LOOP0_CHARGE_MA 50 /* these as in Kconfig and prj.conf: journey.py compares them */
#define CONFIG_LOOP0_CHARGE_MV 4200
#define CONFIG_BT_ATT_TX_COUNT 14
#define CONFIG_BT_PERIPHERAL_PREF_MIN_INT 24
#define CONFIG_BT_PERIPHERAL_PREF_MAX_INT 40
#define CONFIG_BT_PERIPHERAL_PREF_LATENCY 9
#define CONFIG_BT_PERIPHERAL_PREF_TIMEOUT 500
#define CONFIG_BT_DEVICE_NAME "LOOP\xC3\x98"
#define CONFIG_MAIN_THREAD_PRIORITY 0
#define IS_ENABLED(x) (x)
#define ARG_UNUSED(x) (void)(x)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define CLAMP(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
#define BUILD_ASSERT(c, ...) _Static_assert(c, "" __VA_ARGS__)
/* devices and pins */
struct device { int id; void *data; };
enum { DEV_skin_temp, DEV_gauge, DEV_haptic, DEV_light, DEV_log_flash, DEV_watchdog0, DEV_imu, NODE_spi6, NODE_spi2, NODE_i2c5, DEV_COUNT };
extern const struct device devs[DEV_COUNT];
#define DT_ALIAS(a) DEV_##a
#define DT_NODELABEL(a) NODE_##a
#define DEVICE_DT_GET(n) (&devs[n])
bool device_is_ready(const struct device *d);
#define DT_CHOSEN(x) x
#define DT_REG_ADDR(x) 0x10010000u
#define DT_REG_SIZE(x) 0x50000u
struct gpio_dt_spec { int pin; };
enum { P_led_en_gpios, P_wdt_kick_gpios, P_chg_pg_gpios, P_chg_lp_gpios, P_afe_cs_gpios, P_afe_trig_gpios, P_nand_cs_gpios, P_COUNT };
#define DT_PATH(x) 0
#define GPIO_DT_SPEC_GET(n, p) {P_##p}
enum { GPIO_INPUT, GPIO_OUTPUT_INACTIVE };
bool gpio_is_ready_dt(const struct gpio_dt_spec *p);
int gpio_pin_configure_dt(const struct gpio_dt_spec *p, int f);
int gpio_pin_set_dt(const struct gpio_dt_spec *p, int v); /* 1 = active, whatever the wire does */
int gpio_pin_get_dt(const struct gpio_dt_spec *p);
int gpio_pin_toggle_dt(const struct gpio_dt_spec *p);
struct spi_config { uint32_t frequency, operation; struct { struct gpio_dt_spec gpio; int delay; } cs; };
struct spi_buf { void *buf; size_t len; };
struct spi_buf_set { const struct spi_buf *buffers; size_t count; };
enum { SPI_OP_MODE_MASTER, SPI_TRANSFER_MSB = 0 };
#define SPI_WORD_SET(x) (x)
int spi_write(const struct device *d, const struct spi_config *c, const struct spi_buf_set *t);
int spi_transceive(const struct device *d, const struct spi_config *c, const struct spi_buf_set *t, const struct spi_buf_set *r);
struct i2c_dt_spec { const struct device *dev; };
#define I2C_DT_SPEC_GET(n) {&devs[n]}
int i2c_reg_read_byte_dt(const struct i2c_dt_spec *b, uint8_t reg, uint8_t *v);
int i2c_reg_read_byte(const struct device *d, uint16_t a, uint8_t reg, uint8_t *v);
int i2c_reg_write_byte(const struct device *d, uint16_t a, uint8_t reg, uint8_t v);
/* time, threads, locks */
typedef struct { int64_t ms; bool at; } k_timeout_t;
#define K_FOREVER ((k_timeout_t){-1, false})
#define K_NO_WAIT ((k_timeout_t){0, false})
#define K_SECONDS(s) ((k_timeout_t){(s) * 1000, false})
#define K_TIMEOUT_ABS_MS(t) ((k_timeout_t){t, true})
int32_t k_sleep(k_timeout_t t);
int32_t k_msleep(int32_t ms);
int32_t k_usleep(int32_t us);
void k_busy_wait(uint32_t us);
int64_t k_uptime_get(void);
uint32_t k_uptime_get_32(void);
int64_t k_uptime_ticks(void); /* 32768 a second */
uint64_t k_ticks_to_us_near64(uint64_t t);
struct k_mutex { int held; };
#define K_MUTEX_DEFINE(m) struct k_mutex m
int k_mutex_lock(struct k_mutex *m, k_timeout_t t);
int k_mutex_unlock(struct k_mutex *m);
struct k_spinlock { int held; };
typedef int k_spinlock_key_t;
k_spinlock_key_t k_spin_lock(struct k_spinlock *l);
void k_spin_unlock(struct k_spinlock *l, k_spinlock_key_t k);
unsigned irq_lock(void);
void irq_unlock(unsigned k);
struct k_thread { int unused; };
#define K_THREAD_STACK_DEFINE(n, s) char n[s]
#define K_THREAD_STACK_SIZEOF(n) sizeof(n)
#define K_FP_REGS 0
void k_thread_create(struct k_thread *t, char *s, size_t n, void (*f)(void *, void *, void *), void *a, void *b, void *c, int prio, int opt, k_timeout_t d);
#define k_thread_name_set(t, n) (void)0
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
void say(const char *f, ...) __attribute__((format(printf, 1, 2)));
#define LOG_LEVEL_INF 3
#define LOG_MODULE_REGISTER(...) extern const struct device devs[DEV_COUNT]
#define LOG_ERR(...) say("error: " __VA_ARGS__)
#define LOG_WRN(...) say("warning: " __VA_ARGS__)
#define LOG_INF(...) say(__VA_ARGS__)
/* small parts */
int flash_read(const struct device *d, long a, void *b, size_t n);
int flash_write(const struct device *d, long a, const void *b, size_t n);
int flash_erase(const struct device *d, long a, size_t n);
int led_set_brightness(const struct device *d, uint32_t ch, uint8_t pct);
struct sensor_value { int32_t val1, val2; };
enum sensor_channel { SENSOR_CHAN_AMBIENT_TEMP, SENSOR_CHAN_ACCEL_XYZ, SENSOR_CHAN_ALL };
enum { SENSOR_TRIG_MOTION };
struct sensor_trigger { int type; enum sensor_channel chan; };
typedef void (*sensor_trigger_handler_t)(const struct device *, const struct sensor_trigger *);
int sensor_trigger_set(const struct device *d, const struct sensor_trigger *t, sensor_trigger_handler_t h);
int sensor_sample_fetch(const struct device *d);
int sensor_channel_get(const struct device *d, enum sensor_channel c, struct sensor_value *v);
double sensor_value_to_double(const struct sensor_value *v);
union fuel_gauge_prop_val { uint8_t relative_state_of_charge_pct; };
enum { FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE_PCT };
int fuel_gauge_get_prop(const struct device *d, int p, union fuel_gauge_prop_val *v);
enum { DRV2605_MODE_INTERNAL_TRIGGER, DRV2605_LIBRARY_LRA, DRV2605_HAPTICS_SOURCE_ROM };
struct drv2605_rom_data { int trigger, library; uint8_t seq_regs[8]; };
union drv2605_config_data { struct drv2605_rom_data *rom_data; };
int drv2605_haptic_config(const struct device *d, int s, const union drv2605_config_data *c);
int haptics_start_output(const struct device *d);
struct wdt_timeout_cfg { struct { uint32_t min, max; } window; void *callback; uint8_t flags; };
#define WDT_FLAG_RESET_SOC 1
int wdt_install_timeout(const struct device *d, const struct wdt_timeout_cfg *c);
int wdt_setup(const struct device *d, uint8_t o);
int wdt_feed(const struct device *d, int ch);
enum pm_device_action { PM_DEVICE_ACTION_SUSPEND, PM_DEVICE_ACTION_RESUME };
int pm_device_action_run(const struct device *d, enum pm_device_action a);
/* Bluetooth. The rules that matter are Zephyr's own: no address and no advertising until settings_load has run, one pairing slot that
 * stays taken until bt_unpair */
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
struct gatt_service { const struct bt_gatt_attr *attrs; size_t n; };
extern const struct gatt_service *gatt; /* the band's own service, as ble.c defines it */
#define BT_GATT_PRIMARY_SERVICE(u) {.uuid = &(u)->uuid}
#define BT_GATT_CHARACTERISTIC(u, prop, p, rd, wr, ud) {.uuid = (u)}, {.uuid = (u), .perm = (p), .fn = (void *)(wr)}
#define BT_GATT_CCC(f, p) {.perm = (p), .fn = (void *)(f)}
#define BT_GATT_SERVICE_DEFINE(n, ...) \
    static const struct bt_gatt_attr n##_a[] = {__VA_ARGS__}; \
    static const struct gatt_service n = {n##_a, ARRAY_SIZE(n##_a)}; \
    __attribute__((constructor)) static void n##_known(void) { gatt = &n; }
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
extern struct bt_conn_cb *conn_cb;
#define BT_CONN_CB_DEFINE(n) \
    static struct bt_conn_cb n; \
    __attribute__((constructor)) static void n##_known(void) { conn_cb = &n; } \
    static struct bt_conn_cb n
/* MCUmgr and MCUboot */
enum mgmt_cb_return { MGMT_CB_OK, MGMT_CB_ERROR_RC, MGMT_CB_ERROR_ERR };
enum { MGMT_ERR_EBUSY = 10 };
enum { MGMT_EVT_OP_IMG_MGMT_DFU_CHUNK = 1, MGMT_EVT_OP_OS_MGMT_RESET = 2 };
typedef enum mgmt_cb_return (*mgmt_cb)(uint32_t, enum mgmt_cb_return, int32_t *, uint16_t *, bool *, void *, size_t);
struct mgmt_callback { mgmt_cb callback; uint32_t event_id; };
struct img_mgmt_upload_req { size_t off; };
struct img_mgmt_upload_check { struct img_mgmt_upload_req *req; };
void mgmt_callback_register(struct mgmt_callback *c);
bool boot_is_img_confirmed(void);
int boot_write_img_confirmed(void);
/* Ambiq's library: the memory that is switched off */
#define SRAM_BASEADDR 0x10000000u
#define TCM_MAX_SIZE 0x60000u
typedef enum { AM_HAL_PWRCTRL_SRAM_NONE } am_hal_pwrctrl_sram_select_e;
typedef struct { am_hal_pwrctrl_sram_select_e eSRAMCfg, eActiveWithMCU, eActiveWithGFX, eActiveWithDISP, eActiveWithDSP, eSRAMRetain; } am_hal_pwrctrl_sram_memcfg_t;
uint32_t am_hal_pwrctrl_sram_config(am_hal_pwrctrl_sram_memcfg_t *c);
/* ---- between the models and the world, not Zephyr */
extern int64_t ns; /* time since the band's start */
struct body { double hr, jitter, shake, z, temp, blood; bool worn, finger; }; /* blood: strength of the pulse in the skin, 1 = normal */
extern struct body body;
double pulse_at(double t); /* blood in the skin, 0 to about 1 */
double heart_at(double t); /* ECG in uV */
void afe_power(bool leds);
int afe_spi(const struct spi_buf_set *t, const struct spi_buf_set *r);
void afe_trigger(void);
void afe_status(char *s, size_t n);
int nand_spi(const struct spi_buf_set *t, const struct spi_buf_set *r);
void nand_save(const char *file), nand_load(const char *file);
void nand_status(char *s, size_t n);
void imu_power(void);
bool imu_tapped(int times); /* true = the chip reports it */
