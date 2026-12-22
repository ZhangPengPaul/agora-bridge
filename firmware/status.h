#pragma once

// ESP-IDF 5.4 esp_wifi_types_generic.h. Never display the SSID or credentials.
static inline const char *wifi_hint(int reason) {
    switch (reason) {
    case 0:
        return "Connecting to Wi-Fi";
    case 201:
        return "201: AP not found - use 2.4 GHz";
    case 202:
        return "202: Wi-Fi auth failed";
    case 15:
    case 204:
        return "Wi-Fi handshake timed out";
    default:
        return "Wi-Fi lost - retrying";
    }
}
