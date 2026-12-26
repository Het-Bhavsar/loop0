"""Generated from protocol/protocol.json. Do not edit."""
VERSION=7
MAX_PAYLOAD=236
REPLY=128
UUID_SERVICE="4c500001-6c6f-6f70-3063-6f6d6d6f6e31"
UUID_COMMAND="4c500002-6c6f-6f70-3063-6f6d6d6f6e31"
UUID_EVENT="4c500003-6c6f-6f70-3063-6f6d6d6f6e31"

class Cmd:
    GET_INFO=1
    SET_TIME=2
    STREAM=3
    ECG_START=4
    ECG_STOP=5
    HAPTIC=6
    LIGHT=7
    LOG_INFO=8
    LOG_READ=9
    LOG_ERASE=10
    SHOW_BATTERY=11
    RAW_INFO=12
    RAW_READ=13
    RAW_ERASE=14
    ALARM=15
    SPO2_START=16
    SPO2_STOP=17

class Evt:
    VITALS=32
    PPG=33
    MOTION=34
    ECG=35
    LOG_RECORD=36
    LOG_END=37
    ECG_STATE=38
    RAW_PART=39
    RAW_END=40
    ALARM_STATE=41
    HRV=42
    SPO2=43

class Status:
    OK=0
    BAD_FRAME=1
    UNKNOWN=2
    BAD_ARGUMENT=3
    REFUSED_CHARGING=4
    NO_SENSOR=5
    BUSY=6
    FRAME_ON_SKIN=7

class EcgState:
    RECORDING=1
    FINISHED=2
    FINGER_LIFTED=3
    NO_FINGER=4
    CHARGER=5

class Spo2State:
    MEASURING=1
    DONE=2
    MOVED=3
    WEAK=4
    CHARGER=5

class RawKind:
    PPG=1
    ACC=2
    ECG=3
    RED_IR=4

class Stream:
    VITALS=1
    PPG=2
    MOTION=4

class Flag:
    CHARGING=1
    WORN=2
    MOVING=4
    SIMULATED=8
    SENSOR_FAULT=16
    NOT_CHARGING=32
    ASLEEP=64

STRUCTS={'INFO': ('<BBBBBIII', ['protocol', 'fw_major', 'fw_minor', 'flags', 'battery_pct', 'uptime_s', 'log_count', 'time']), 'VITALS': ('<IHHhIBBB', ['time', 'hr_x10', 'rmssd_ms', 'temp_c100', 'steps', 'confidence', 'battery_pct', 'flags']), 'LOG_RECORD': ('<IIHHhHBB', ['index', 'time', 'hr_x10', 'rmssd_ms', 'temp_c100', 'steps', 'confidence', 'flags']), 'MOTION_EVENT': ('<Ihhh', ['uptime_ms', 'x', 'y', 'z']), 'HRV_EVENT': ('<IHHHBBB', ['time', 'hr_x10', 'rmssd_x10', 'sdnn_x10', 'pnn50', 'beats', 'good_pct']), 'SPO2_EVENT': ('<IHHHBB', ['time', 'spo2_x10', 'ratio_x1000', 'perfusion_x1000', 'state', 'progress_pct']), 'RAW_INFO': ('<IIIHB', ['first', 'next', 'lost', 'bad_blocks', 'state']), 'RAW_PAGE': ('<IIIIIHHHH', ['magic', 'seq', 'time', 'uptime_ms', 'crc32', 'used', 'flags', 'spare', 'crc16'])}
