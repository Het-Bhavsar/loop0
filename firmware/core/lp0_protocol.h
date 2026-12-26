/* Generated from protocol/protocol.json. Do not edit. */
#pragma once
#include <stdint.h>
#include <string.h>
#define LP0_PROTOCOL 7
#define LP0_MAX_PAYLOAD 236
#define LP0_REPLY 128
enum {LP0_CMD_GET_INFO=1, LP0_CMD_SET_TIME=2, LP0_CMD_STREAM=3, LP0_CMD_ECG_START=4, LP0_CMD_ECG_STOP=5, LP0_CMD_HAPTIC=6, LP0_CMD_LIGHT=7, LP0_CMD_LOG_INFO=8, LP0_CMD_LOG_READ=9, LP0_CMD_LOG_ERASE=10, LP0_CMD_SHOW_BATTERY=11, LP0_CMD_RAW_INFO=12, LP0_CMD_RAW_READ=13, LP0_CMD_RAW_ERASE=14, LP0_CMD_ALARM=15, LP0_CMD_SPO2_START=16, LP0_CMD_SPO2_STOP=17};
enum {LP0_EVT_VITALS=32, LP0_EVT_PPG=33, LP0_EVT_MOTION=34, LP0_EVT_ECG=35, LP0_EVT_LOG_RECORD=36, LP0_EVT_LOG_END=37, LP0_EVT_ECG_STATE=38, LP0_EVT_RAW_PART=39, LP0_EVT_RAW_END=40, LP0_EVT_ALARM_STATE=41, LP0_EVT_HRV=42, LP0_EVT_SPO2=43};
enum {LP0_ST_OK=0, LP0_ST_BAD_FRAME=1, LP0_ST_UNKNOWN=2, LP0_ST_BAD_ARGUMENT=3, LP0_ST_REFUSED_CHARGING=4, LP0_ST_NO_SENSOR=5, LP0_ST_BUSY=6, LP0_ST_FRAME_ON_SKIN=7};
enum {LP0_ECG_RECORDING=1, LP0_ECG_FINISHED=2, LP0_ECG_FINGER_LIFTED=3, LP0_ECG_NO_FINGER=4, LP0_ECG_CHARGER=5};
enum {LP0_SPO2_MEASURING=1, LP0_SPO2_DONE=2, LP0_SPO2_MOVED=3, LP0_SPO2_WEAK=4, LP0_SPO2_CHARGER=5};
enum {LP0_RAW_PPG=1, LP0_RAW_ACC=2, LP0_RAW_ECG=3, LP0_RAW_RED_IR=4};
enum {LP0_STREAM_VITALS=1, LP0_STREAM_PPG=2, LP0_STREAM_MOTION=4};
enum {LP0_FLAG_CHARGING=1, LP0_FLAG_WORN=2, LP0_FLAG_MOVING=4, LP0_FLAG_SIMULATED=8, LP0_FLAG_SENSOR_FAULT=16, LP0_FLAG_NOT_CHARGING=32, LP0_FLAG_ASLEEP=64};
#define LP0_UUID_SERVICE 0x4c500001, 0x6c6f, 0x6f70, 0x3063, 0x6f6d6d6f6e31
#define LP0_UUID_COMMAND 0x4c500002, 0x6c6f, 0x6f70, 0x3063, 0x6f6d6d6f6e31
#define LP0_UUID_EVENT 0x4c500003, 0x6c6f, 0x6f70, 0x3063, 0x6f6d6d6f6e31
typedef struct {uint8_t protocol; uint8_t fw_major; uint8_t fw_minor; uint8_t flags; uint8_t battery_pct; uint32_t uptime_s; uint32_t log_count; uint32_t time;} lp0_info_t;
#define LP0_INFO_SIZE 17
static inline void lp0_info_pack(const lp0_info_t *v, uint8_t *o) {
    o[0] = (uint8_t)((uint32_t)v->protocol >> 0);
    o[1] = (uint8_t)((uint32_t)v->fw_major >> 0);
    o[2] = (uint8_t)((uint32_t)v->fw_minor >> 0);
    o[3] = (uint8_t)((uint32_t)v->flags >> 0);
    o[4] = (uint8_t)((uint32_t)v->battery_pct >> 0);
    o[5] = (uint8_t)((uint32_t)v->uptime_s >> 0);
    o[6] = (uint8_t)((uint32_t)v->uptime_s >> 8);
    o[7] = (uint8_t)((uint32_t)v->uptime_s >> 16);
    o[8] = (uint8_t)((uint32_t)v->uptime_s >> 24);
    o[9] = (uint8_t)((uint32_t)v->log_count >> 0);
    o[10] = (uint8_t)((uint32_t)v->log_count >> 8);
    o[11] = (uint8_t)((uint32_t)v->log_count >> 16);
    o[12] = (uint8_t)((uint32_t)v->log_count >> 24);
    o[13] = (uint8_t)((uint32_t)v->time >> 0);
    o[14] = (uint8_t)((uint32_t)v->time >> 8);
    o[15] = (uint8_t)((uint32_t)v->time >> 16);
    o[16] = (uint8_t)((uint32_t)v->time >> 24);
}
typedef struct {uint32_t time; uint16_t hr_x10; uint16_t rmssd_ms; int16_t temp_c100; uint32_t steps; uint8_t confidence; uint8_t battery_pct; uint8_t flags;} lp0_vitals_t;
#define LP0_VITALS_SIZE 17
static inline void lp0_vitals_pack(const lp0_vitals_t *v, uint8_t *o) {
    o[0] = (uint8_t)((uint32_t)v->time >> 0);
    o[1] = (uint8_t)((uint32_t)v->time >> 8);
    o[2] = (uint8_t)((uint32_t)v->time >> 16);
    o[3] = (uint8_t)((uint32_t)v->time >> 24);
    o[4] = (uint8_t)((uint32_t)v->hr_x10 >> 0);
    o[5] = (uint8_t)((uint32_t)v->hr_x10 >> 8);
    o[6] = (uint8_t)((uint32_t)v->rmssd_ms >> 0);
    o[7] = (uint8_t)((uint32_t)v->rmssd_ms >> 8);
    o[8] = (uint8_t)((uint32_t)v->temp_c100 >> 0);
    o[9] = (uint8_t)((uint32_t)v->temp_c100 >> 8);
    o[10] = (uint8_t)((uint32_t)v->steps >> 0);
    o[11] = (uint8_t)((uint32_t)v->steps >> 8);
    o[12] = (uint8_t)((uint32_t)v->steps >> 16);
    o[13] = (uint8_t)((uint32_t)v->steps >> 24);
    o[14] = (uint8_t)((uint32_t)v->confidence >> 0);
    o[15] = (uint8_t)((uint32_t)v->battery_pct >> 0);
    o[16] = (uint8_t)((uint32_t)v->flags >> 0);
}
typedef struct {uint32_t index; uint32_t time; uint16_t hr_x10; uint16_t rmssd_ms; int16_t temp_c100; uint16_t steps; uint8_t confidence; uint8_t flags;} lp0_log_record_t;
#define LP0_LOG_RECORD_SIZE 18
static inline void lp0_log_record_pack(const lp0_log_record_t *v, uint8_t *o) {
    o[0] = (uint8_t)((uint32_t)v->index >> 0);
    o[1] = (uint8_t)((uint32_t)v->index >> 8);
    o[2] = (uint8_t)((uint32_t)v->index >> 16);
    o[3] = (uint8_t)((uint32_t)v->index >> 24);
    o[4] = (uint8_t)((uint32_t)v->time >> 0);
    o[5] = (uint8_t)((uint32_t)v->time >> 8);
    o[6] = (uint8_t)((uint32_t)v->time >> 16);
    o[7] = (uint8_t)((uint32_t)v->time >> 24);
    o[8] = (uint8_t)((uint32_t)v->hr_x10 >> 0);
    o[9] = (uint8_t)((uint32_t)v->hr_x10 >> 8);
    o[10] = (uint8_t)((uint32_t)v->rmssd_ms >> 0);
    o[11] = (uint8_t)((uint32_t)v->rmssd_ms >> 8);
    o[12] = (uint8_t)((uint32_t)v->temp_c100 >> 0);
    o[13] = (uint8_t)((uint32_t)v->temp_c100 >> 8);
    o[14] = (uint8_t)((uint32_t)v->steps >> 0);
    o[15] = (uint8_t)((uint32_t)v->steps >> 8);
    o[16] = (uint8_t)((uint32_t)v->confidence >> 0);
    o[17] = (uint8_t)((uint32_t)v->flags >> 0);
}
typedef struct {uint32_t uptime_ms; int16_t x; int16_t y; int16_t z;} lp0_motion_event_t;
#define LP0_MOTION_EVENT_SIZE 10
static inline void lp0_motion_event_pack(const lp0_motion_event_t *v, uint8_t *o) {
    o[0] = (uint8_t)((uint32_t)v->uptime_ms >> 0);
    o[1] = (uint8_t)((uint32_t)v->uptime_ms >> 8);
    o[2] = (uint8_t)((uint32_t)v->uptime_ms >> 16);
    o[3] = (uint8_t)((uint32_t)v->uptime_ms >> 24);
    o[4] = (uint8_t)((uint32_t)v->x >> 0);
    o[5] = (uint8_t)((uint32_t)v->x >> 8);
    o[6] = (uint8_t)((uint32_t)v->y >> 0);
    o[7] = (uint8_t)((uint32_t)v->y >> 8);
    o[8] = (uint8_t)((uint32_t)v->z >> 0);
    o[9] = (uint8_t)((uint32_t)v->z >> 8);
}
typedef struct {uint32_t time; uint16_t hr_x10; uint16_t rmssd_x10; uint16_t sdnn_x10; uint8_t pnn50; uint8_t beats; uint8_t good_pct;} lp0_hrv_event_t;
#define LP0_HRV_EVENT_SIZE 13
static inline void lp0_hrv_event_pack(const lp0_hrv_event_t *v, uint8_t *o) {
    o[0] = (uint8_t)((uint32_t)v->time >> 0);
    o[1] = (uint8_t)((uint32_t)v->time >> 8);
    o[2] = (uint8_t)((uint32_t)v->time >> 16);
    o[3] = (uint8_t)((uint32_t)v->time >> 24);
    o[4] = (uint8_t)((uint32_t)v->hr_x10 >> 0);
    o[5] = (uint8_t)((uint32_t)v->hr_x10 >> 8);
    o[6] = (uint8_t)((uint32_t)v->rmssd_x10 >> 0);
    o[7] = (uint8_t)((uint32_t)v->rmssd_x10 >> 8);
    o[8] = (uint8_t)((uint32_t)v->sdnn_x10 >> 0);
    o[9] = (uint8_t)((uint32_t)v->sdnn_x10 >> 8);
    o[10] = (uint8_t)((uint32_t)v->pnn50 >> 0);
    o[11] = (uint8_t)((uint32_t)v->beats >> 0);
    o[12] = (uint8_t)((uint32_t)v->good_pct >> 0);
}
typedef struct {uint32_t time; uint16_t spo2_x10; uint16_t ratio_x1000; uint16_t perfusion_x1000; uint8_t state; uint8_t progress_pct;} lp0_spo2_event_t;
#define LP0_SPO2_EVENT_SIZE 12
static inline void lp0_spo2_event_pack(const lp0_spo2_event_t *v, uint8_t *o) {
    o[0] = (uint8_t)((uint32_t)v->time >> 0);
    o[1] = (uint8_t)((uint32_t)v->time >> 8);
    o[2] = (uint8_t)((uint32_t)v->time >> 16);
    o[3] = (uint8_t)((uint32_t)v->time >> 24);
    o[4] = (uint8_t)((uint32_t)v->spo2_x10 >> 0);
    o[5] = (uint8_t)((uint32_t)v->spo2_x10 >> 8);
    o[6] = (uint8_t)((uint32_t)v->ratio_x1000 >> 0);
    o[7] = (uint8_t)((uint32_t)v->ratio_x1000 >> 8);
    o[8] = (uint8_t)((uint32_t)v->perfusion_x1000 >> 0);
    o[9] = (uint8_t)((uint32_t)v->perfusion_x1000 >> 8);
    o[10] = (uint8_t)((uint32_t)v->state >> 0);
    o[11] = (uint8_t)((uint32_t)v->progress_pct >> 0);
}
typedef struct {uint32_t first; uint32_t next; uint32_t lost; uint16_t bad_blocks; uint8_t state;} lp0_raw_info_t;
#define LP0_RAW_INFO_SIZE 15
static inline void lp0_raw_info_pack(const lp0_raw_info_t *v, uint8_t *o) {
    o[0] = (uint8_t)((uint32_t)v->first >> 0);
    o[1] = (uint8_t)((uint32_t)v->first >> 8);
    o[2] = (uint8_t)((uint32_t)v->first >> 16);
    o[3] = (uint8_t)((uint32_t)v->first >> 24);
    o[4] = (uint8_t)((uint32_t)v->next >> 0);
    o[5] = (uint8_t)((uint32_t)v->next >> 8);
    o[6] = (uint8_t)((uint32_t)v->next >> 16);
    o[7] = (uint8_t)((uint32_t)v->next >> 24);
    o[8] = (uint8_t)((uint32_t)v->lost >> 0);
    o[9] = (uint8_t)((uint32_t)v->lost >> 8);
    o[10] = (uint8_t)((uint32_t)v->lost >> 16);
    o[11] = (uint8_t)((uint32_t)v->lost >> 24);
    o[12] = (uint8_t)((uint32_t)v->bad_blocks >> 0);
    o[13] = (uint8_t)((uint32_t)v->bad_blocks >> 8);
    o[14] = (uint8_t)((uint32_t)v->state >> 0);
}
typedef struct {uint32_t magic; uint32_t seq; uint32_t time; uint32_t uptime_ms; uint32_t crc32; uint16_t used; uint16_t flags; uint16_t spare; uint16_t crc16;} lp0_raw_page_t;
#define LP0_RAW_PAGE_SIZE 28
static inline void lp0_raw_page_pack(const lp0_raw_page_t *v, uint8_t *o) {
    o[0] = (uint8_t)((uint32_t)v->magic >> 0);
    o[1] = (uint8_t)((uint32_t)v->magic >> 8);
    o[2] = (uint8_t)((uint32_t)v->magic >> 16);
    o[3] = (uint8_t)((uint32_t)v->magic >> 24);
    o[4] = (uint8_t)((uint32_t)v->seq >> 0);
    o[5] = (uint8_t)((uint32_t)v->seq >> 8);
    o[6] = (uint8_t)((uint32_t)v->seq >> 16);
    o[7] = (uint8_t)((uint32_t)v->seq >> 24);
    o[8] = (uint8_t)((uint32_t)v->time >> 0);
    o[9] = (uint8_t)((uint32_t)v->time >> 8);
    o[10] = (uint8_t)((uint32_t)v->time >> 16);
    o[11] = (uint8_t)((uint32_t)v->time >> 24);
    o[12] = (uint8_t)((uint32_t)v->uptime_ms >> 0);
    o[13] = (uint8_t)((uint32_t)v->uptime_ms >> 8);
    o[14] = (uint8_t)((uint32_t)v->uptime_ms >> 16);
    o[15] = (uint8_t)((uint32_t)v->uptime_ms >> 24);
    o[16] = (uint8_t)((uint32_t)v->crc32 >> 0);
    o[17] = (uint8_t)((uint32_t)v->crc32 >> 8);
    o[18] = (uint8_t)((uint32_t)v->crc32 >> 16);
    o[19] = (uint8_t)((uint32_t)v->crc32 >> 24);
    o[20] = (uint8_t)((uint32_t)v->used >> 0);
    o[21] = (uint8_t)((uint32_t)v->used >> 8);
    o[22] = (uint8_t)((uint32_t)v->flags >> 0);
    o[23] = (uint8_t)((uint32_t)v->flags >> 8);
    o[24] = (uint8_t)((uint32_t)v->spare >> 0);
    o[25] = (uint8_t)((uint32_t)v->spare >> 8);
    o[26] = (uint8_t)((uint32_t)v->crc16 >> 0);
    o[27] = (uint8_t)((uint32_t)v->crc16 >> 8);
}
