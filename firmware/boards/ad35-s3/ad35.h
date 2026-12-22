#pragma once
#include "driver/i2c_master.h"

// Wireless-Tag AD35-S3 V1.1 motherboard, not the alternative Arduino pin map.
#define AD35_I2C I2C_NUM_0
#define AD35_SDA 5
#define AD35_SCL 4
#define AD35_DC 45
#define AD35_WR 10
#define AD35_DATA {9, 3, 8, 18, 17, 16, 15, 7}
#define AD35_MCLK 47
#define AD35_BCLK 14
#define AD35_WS 13
#define AD35_DIN 21
#define AD35_EXPANDER 0x59
#define AD35_TOUCH 0x38

i2c_master_bus_handle_t ad35_bus(void);
