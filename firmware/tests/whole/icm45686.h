/* what imu.c uses of the private header of Zephyr's driver */
#pragma once
#include "icm456xx/imu/inv_imu_edmp.h"
struct icm45686_data { inv_imu_device_t driver; };
