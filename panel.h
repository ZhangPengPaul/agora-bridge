#pragma once

// Mac defaults and old IDF invocations retain the original CoreS3 preset.
#ifdef BRIDGE_BOARD_PROFILE
#include BRIDGE_BOARD_PROFILE
#else
#include "firmware/boards/cores3/board_profile.h"
#endif
#define PREVIEW_WIDTH BOARD_WIDTH
#define PREVIEW_HEIGHT (BOARD_HEIGHT - PTT_BAR_HEIGHT)
#if PREVIEW_HEIGHT <= 0 || BOARD_WIDTH <= 0 || PTT_BAR_HEIGHT <= 0
#error Invalid board layout
#endif
