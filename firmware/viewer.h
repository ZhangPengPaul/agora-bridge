#pragma once
#include "preview.h"

// Called from the LVGL thread except preview_submit, which borrows the RTC buffer.
bool preview_init(uint32_t (*current_link)(void));
bool preview_visible(int64_t now);
void preview_submit(const uint8_t *src, size_t length);
