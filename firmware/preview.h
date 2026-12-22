#pragma once
#include "../panel.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PREVIEW_MAX_JPEG (128u * 1024u + 16u)
#define PREVIEW_RGB_SIZE (PREVIEW_WIDTH * PREVIEW_HEIGHT * 2u)

typedef struct {
    uint16_t width, height;
    size_t length;
} PreviewMeta;

static inline bool preview_current(uint32_t current, uint32_t generation, int64_t captured, int64_t now) {
    return current && current == generation && now >= captured && now - captured < 3000;
}

static inline uint16_t preview_u16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | p[1];
}

// Bounds-check the baseline SOF and segment lengths before giving bytes to the ROM decoder.
// Never assume a fixed RTC trailer, SDK width/height fields, or a fixed desktop aspect ratio.
static inline bool preview_meta(const uint8_t *src, size_t len, PreviewMeta *out) {
    if (!out || !src || len < 16 || len > PREVIEW_MAX_JPEG || preview_u16(src) != 0xffd8)
        return false;
    size_t limit = len - 16;
    while (len >= 4 && len >= limit && preview_u16(src + len - 2) != 0xffd9)
        --len;
    if (len < 16 || len < limit || len > PREVIEW_MAX_JPEG - 16)
        return false;
    uint16_t w = 0, h = 0;
    for (size_t off = 2; off + 4 <= len - 2;) {
        if (src[off++] != 0xff)
            return false;
        const uint8_t marker = src[off++];
        const size_t seg = preview_u16(src + off);
        if (seg < 2 || seg > len - 2 - off)
            return false;
        if (marker == 0xc0) {
            if (w || seg < 11 || src[off+2] != 8)
                return false;
            const uint8_t channels = src[off+7];
            if ((channels != 1 && channels != 3) || seg != 8u + channels * 3u)
                return false;
            h = preview_u16(src + off + 3);
            w = preview_u16(src + off + 5);
            if (!w || !h || w > PREVIEW_WIDTH || h > PREVIEW_HEIGHT)
                return false;
        } else if (marker == 0xda) {
            if (!w || seg < 8 || off + seg >= len - 2)
                return false;
            *out = (PreviewMeta){.width=w, .height=h, .length=len};
            return true;
        } else if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4) {
            return false;
        }
        off += seg;
    }
    return false;
}
