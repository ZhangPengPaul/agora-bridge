#pragma once
#include "esp_err.h"
#include <stdbool.h>

typedef void (*bridge_network_cb)(bool up, int reason);
esp_err_t bridge_network_start(bridge_network_cb state);
