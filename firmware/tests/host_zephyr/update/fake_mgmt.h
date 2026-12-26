/* Stand-ins for the MCUmgr and MCUboot calls in app/src/update.c. Values as in Zephyr 4.5.1 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define CONFIG_BOOTLOADER_MCUBOOT 1
#define ARG_UNUSED(x) (void)(x)
#define LOG_LEVEL_INF 3
#define LOG_MODULE_REGISTER(...) extern int nothing
#define LOG_ERR(...) (void)0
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
