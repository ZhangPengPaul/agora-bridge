#pragma once
#include "profile.h"
#include "esp_err.h"

bool wifi_change_requested(void);
bool wifi_setup_forced(void);
void wifi_save_failed(void);
void wifi_enable_reconfigure(void);
esp_err_t wifi_prompt(Profile *out, bool storage, bool retry, bool *save);
