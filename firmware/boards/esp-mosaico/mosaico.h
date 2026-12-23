#pragma once
#include "driver/i2c_master.h"

#define MOSAICO_CODEC_ADDR 0x19
#define MOSAICO_TOUCH_INT GPIO_NUM_6

// Owned by the board for the entire session. The codec shares the touch I2C bus.
i2c_master_bus_handle_t mosaico_bus(void);
