#pragma once
#include <stddef.h>
#include "mic_local.h"

// Firmware gets only its own RTC credential. Never retry with NULL in token mode.
#ifndef MIC_USE_TOKEN
#error Regenerate credentials with tools/setup.py
#endif
_Static_assert(sizeof(MIC_APP_ID) == 33 && sizeof(MIC_CHANNEL) > 1 && sizeof(MIC_CHANNEL) <= 64,
               "Invalid project or channel");
_Static_assert(MIC_BOARD_UID && MIC_MAC_UID && MIC_BOARD_UID != MIC_MAC_UID, "Invalid UIDs");
static inline const char *bridge_rtc_token(void) {
#if MIC_USE_TOKEN == 1
    _Static_assert(sizeof(MIC_TOKEN) >= 33 && sizeof(MIC_TOKEN) <= 513, "RTSA expects 32-512 bytes");
    return MIC_TOKEN;
#elif MIC_USE_TOKEN == 0
    return NULL;
#else
#error Unknown RTC authentication mode
#endif
}
