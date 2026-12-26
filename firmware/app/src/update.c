/* New firmware over the radio: Zephyr's MCUmgr takes it, the boot loader MCUboot checks its signature and swaps it in. Only a paired
 * phone may send one (CONFIG_MCUMGR_TRANSPORT_BT_PERM_RW_ENCRYPT). A new firmware is on trial: if it has not run for 30 s with a
 * paired phone connected before the next start, MCUboot brings the old one back. So a firmware whose radio fails cannot stay. */
#include "app.h"
#ifndef CONFIG_BOOTLOADER_MCUBOOT
void update_init(lp0_dev_t *d) {
    ARG_UNUSED(d);
}
void update_tick(uint32_t now, bool phone) {
    ARG_UNUSED(now);
    ARG_UNUSED(phone);
}
#else
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/logging/log.h>
#include <zephyr/mgmt/mcumgr/mgmt/mgmt.h>
#include <zephyr/mgmt/mcumgr/mgmt/callbacks.h>
#include <zephyr/mgmt/mcumgr/grp/img_mgmt/img_mgmt.h>
#include <zephyr/mgmt/mcumgr/grp/img_mgmt/img_mgmt_callbacks.h>
LOG_MODULE_REGISTER(update, LOG_LEVEL_INF);
static lp0_dev_t *dev;
static bool ok_to_start(void) { /* a swap that dies half way goes on at the next start, but only if there is power for one */
    bool power = (dev->info.flags & LP0_FLAG_CHARGING) || dev->info.battery_pct >= 30;
    return power && !dev->safety->ecg_phase && !dev->spo2_on;
}
static enum mgmt_cb_return asked(uint32_t event, enum mgmt_cb_return before, int32_t *rc, uint16_t *group, bool *stop, void *data,
                                 size_t n) {
    ARG_UNUSED(before);
    ARG_UNUSED(group);
    ARG_UNUSED(stop);
    ARG_UNUSED(n);
    if (event == MGMT_EVT_OP_IMG_MGMT_DFU_CHUNK && !((struct img_mgmt_upload_check *)data)->req->off && !ok_to_start()) {
        *rc = MGMT_ERR_EBUSY;
        return MGMT_CB_ERROR_RC;
    }
    if (event == MGMT_EVT_OP_OS_MGMT_RESET) {
        if (!ok_to_start()) {
            *rc = MGMT_ERR_EBUSY;
            return MGMT_CB_ERROR_RC;
        }
        power_leds(false); /* dark before the processor lets go of its pins */
    }
    return MGMT_CB_OK;
}
static struct mgmt_callback chunk = {.callback = asked, .event_id = MGMT_EVT_OP_IMG_MGMT_DFU_CHUNK},
                            reset = {.callback = asked, .event_id = MGMT_EVT_OP_OS_MGMT_RESET};
void update_init(lp0_dev_t *d) {
    dev = d;
    mgmt_callback_register(&chunk);
    mgmt_callback_register(&reset);
}
void update_tick(uint32_t now, bool phone) {
    static bool kept;
    if (kept || now < 30000 || !phone) {
        return;
    }
    int e = boot_is_img_confirmed() ? 0 : boot_write_img_confirmed();
    if (e) {
        LOG_ERR("keep new firmware: %d", e);
        return;
    }
    kept = true;
}
#endif
