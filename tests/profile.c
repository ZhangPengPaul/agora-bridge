#include "../firmware/profile.h"
#include <assert.h>
#include <string.h>
int main(void) {
    Profile p = {.ssid = "test", .password = "12345678"};
    assert(valid_setup("Cafe 5", "12345678"));
    assert(!valid_setup("", "12345678") && !valid_setup("test", "short"));
    assert(!valid_setup("test", "") && !valid_setup("test", "1234567"));
    assert(!valid_setup("012345678901234567890123456789012", "12345678"));
    assert(!valid_setup("test", "1234567890123456789012345678901234567890123456789012345678901234"));
    assert(sizeof p == 98);
    assert(valid_profile(&p, sizeof p));
    assert(!valid_profile(&p, 97));
    p.password[64] = 'X';
    assert(!valid_profile(&p, sizeof p));
    p.password[64] = 0;
    p.ssid[32] = 'Y';
    assert(!valid_profile(&p, sizeof p));
    p.ssid[32] = 0;
    p.ssid[0] = 0;
    assert(!valid_profile(&p, sizeof p));
    memset(p.ssid, 'x', 32);
    p.password[0] = 0;
    assert(valid_profile(&p, sizeof p));
}
