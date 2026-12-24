#include "app.h"
#include <zephyr/drivers/sensor.h>
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(imu, LOG_LEVEL_INF);
static const struct device *const imu = DEVICE_DT_GET(DT_ALIAS(imu));
static struct k_spinlock guard;
static float sum[3];
static int count;
static void work(void *a, void *b, void *c) {
    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);
    for (int64_t next = k_uptime_get();; next += 1000 / LP0_IMU_HZ) {
        k_sleep(K_TIMEOUT_ABS_MS(next));
        struct sensor_value v[3];
        if (sensor_sample_fetch(imu) || sensor_channel_get(imu, SENSOR_CHAN_ACCEL_XYZ, v)) {
            continue;
        }
        k_spinlock_key_t k = k_spin_lock(&guard);
        for (int i = 0; i < 3; i++) {
            sum[i] += (float)sensor_value_to_double(&v[i]) / 9.80665f;
        }
        count++;
        k_spin_unlock(&guard, k);
    }
}
static K_THREAD_STACK_DEFINE(stack, 1536);
static struct k_thread thread;
int imu_init(void) {
    if (!device_is_ready(imu)) {
        LOG_ERR("motion sensor not answering");
        return -ENODEV;
    }
    /* above the main loop, which can be busy for some ms with flash and radio */
    k_thread_create(&thread, stack, K_THREAD_STACK_SIZEOF(stack), work, NULL, NULL, NULL,
                    CONFIG_MAIN_THREAD_PRIORITY - 1, K_FP_REGS, K_NO_WAIT);
    k_thread_name_set(&thread, "imu");
    return 0;
}
bool imu_take(float g[3]) {
    k_spinlock_key_t k = k_spin_lock(&guard);
    bool any = count > 0;
    for (int i = 0; i < 3 && any; i++) {
        g[i] = sum[i] / count;
    }
    sum[0] = sum[1] = sum[2] = 0;
    count = 0;
    k_spin_unlock(&guard, k);
    return any;
}
