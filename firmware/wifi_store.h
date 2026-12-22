#pragma once
#include "profile.h"

// Prefer a dedicated data/NVS partition on boards with one. On existing
// 1500 KiB AD35 and CoreS3 layouts isolate the blob in our own namespace.
bool wifi_store_init(void);
bool wifi_store_load(Profile *profile);
bool wifi_store_commit(const Profile *profile, bool remember, bool got_ip);
