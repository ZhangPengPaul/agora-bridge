#include "../firmware/status.h"
#include <assert.h>
#include <string.h>
int main(void) {
    assert(strstr(wifi_hint(201), "AP not found"));
    assert(strstr(wifi_hint(202), "auth"));
    assert(strstr(wifi_hint(15), "handshake"));
    assert(strstr(wifi_hint(204), "handshake"));
    assert(strstr(wifi_hint(0), "Connecting"));
    assert(strstr(wifi_hint(999), "retry"));
    return 0;
}
