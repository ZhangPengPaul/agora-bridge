#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Diagnostic counters only. No header guessing, retained SDK buffers or packet rewriting.
typedef struct {
    uint32_t packets, bytes, starts, ends, both;
    uint32_t stats, pings, video_signals;
    uint16_t kbps;
} Probe;

static inline void probe_packet(Probe *p, const void *src, size_t len) {
    if (!src || !len)
        return;
    const uint8_t *data = src;
    ++p->packets;
    p->bytes += len;
    bool start = false, end = false;
    // Count markers close to either edge without assuming packet boundaries are frames.
    for (size_t i = 0; i + 1 < len && i <= 16; ++i) {
        start |= data[i] == 0xff && data[i+1] == 0xd8;
        end |= data[len-2-i] == 0xff && data[len-1-i] == 0xd9;
    }
    p->starts += start;
    p->ends += end;
    p->both += start && end;
}

static inline bool probe_ping(const char *data, size_t len) {
    static const char msg[] = "CoreS3 JPEG probe v1";
    return data && len == sizeof(msg)-1 && !memcmp(data, msg, len);
}
