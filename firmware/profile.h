#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

// Preserve the CoreS3 desk_wifi/profile ABI. Other stores use their own namespace.
typedef struct {
    char ssid[33];
    char password[65];
} Profile;

// The touchscreen flow is for protected personal networks, not an open AP.
static inline bool valid_setup(const char *ssid, const char *password) {
    return ssid && password && ssid[0] && strlen(ssid) <= 32 &&
           strlen(password) >= 8 && strlen(password) <= 63;
}

static inline bool valid_profile(const Profile *p, size_t size) {
    return p && size == sizeof(*p) && p->ssid[0] && !p->ssid[32] && !p->password[64];
}
