// Generated from protocol/protocol.json. Do not edit.
export const VERSION=5, MAX_PAYLOAD=236, REPLY=128;
export const UUID={"service": "4c500001-6c6f-6f70-3063-6f6d6d6f6e31", "command": "4c500002-6c6f-6f70-3063-6f6d6d6f6e31", "event": "4c500003-6c6f-6f70-3063-6f6d6d6f6e31"};
export const Cmd={"GET_INFO": 1, "SET_TIME": 2, "STREAM": 3, "ECG_START": 4, "ECG_STOP": 5, "HAPTIC": 6, "LIGHT": 7, "LOG_INFO": 8, "LOG_READ": 9, "LOG_ERASE": 10, "SHOW_BATTERY": 11, "RAW_INFO": 12, "RAW_READ": 13, "RAW_ERASE": 14, "ALARM": 15};
export const Evt={"VITALS": 32, "PPG": 33, "MOTION": 34, "ECG": 35, "LOG_RECORD": 36, "LOG_END": 37, "ECG_STATE": 38, "RAW_PART": 39, "RAW_END": 40, "ALARM_STATE": 41, "HRV": 42};
export const Status={"OK": 0, "BAD_FRAME": 1, "UNKNOWN": 2, "BAD_ARGUMENT": 3, "REFUSED_CHARGING": 4, "NO_SENSOR": 5, "BUSY": 6, "FRAME_ON_SKIN": 7};
export const EcgState={"RECORDING": 1, "FINISHED": 2, "FINGER_LIFTED": 3, "NO_FINGER": 4, "CHARGER": 5};
export const RawKind={"PPG": 1, "ACC": 2, "ECG": 3};
export const Stream={"VITALS": 1, "PPG": 2, "MOTION": 4};
export const Flag={"CHARGING": 1, "WORN": 2, "MOVING": 4, "SIMULATED": 8, "SENSOR_FAULT": 16, "NOT_CHARGING": 32, "ASLEEP": 64};
export const STRUCTS={"INFO": [["protocol", "u8"], ["fw_major", "u8"], ["fw_minor", "u8"], ["flags", "u8"], ["battery_pct", "u8"], ["uptime_s", "u32"], ["log_count", "u32"]], "VITALS": [["time", "u32"], ["hr_x10", "u16"], ["rmssd_ms", "u16"], ["temp_c100", "i16"], ["steps", "u32"], ["confidence", "u8"], ["battery_pct", "u8"], ["flags", "u8"]], "LOG_RECORD": [["index", "u32"], ["time", "u32"], ["hr_x10", "u16"], ["rmssd_ms", "u16"], ["temp_c100", "i16"], ["steps", "u16"], ["confidence", "u8"], ["flags", "u8"]], "HRV_EVENT": [["time", "u32"], ["hr_x10", "u16"], ["rmssd_x10", "u16"], ["sdnn_x10", "u16"], ["pnn50", "u8"], ["beats", "u8"], ["good_pct", "u8"]], "RAW_INFO": [["first", "u32"], ["next", "u32"], ["lost", "u32"], ["bad_blocks", "u16"], ["state", "u8"]], "RAW_PAGE": [["magic", "u32"], ["seq", "u32"], ["time", "u32"], ["uptime_ms", "u32"], ["crc32", "u32"], ["used", "u16"], ["flags", "u16"], ["spare", "u16"], ["crc16", "u16"]]};
