#pragma once
#include "gate.h"

// The AD35 diagnostic build starts this observer only after Wi-Fi setup exits.
void touch_diag_start(void);
void touch_diag_sample(const uint8_t *raw, bool accepted, int rc, int64_t start_us);
void touch_diag_gate(const char *event, int64_t at_ms, Gate state, uint32_t mic_epoch);
