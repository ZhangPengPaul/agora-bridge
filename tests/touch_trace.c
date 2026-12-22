#include "../firmware/boards/ad35-s3/trace_sample.h"
#include "../firmware/boards/ad35-s3/touch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void expect(const uint8_t *bytes, const char *why) {
    uint16_t x = 0, y = 0;
    const bool valid = ad35_touch(bytes, &x, &y);
    TraceSample s = trace_decode(bytes, valid, 0, 288);
    assert(!strcmp(s.reason, why));
    if (valid) assert(s.x == x && s.y == y);
}

int main(void) {
    uint8_t r[] = {1, 0, 31, 0x31, 223};
    expect(r, "BAR");
    TraceSample s = trace_decode(r, true, 0, 288);
    assert(s.n == 1 && s.id == 3 && s.event == 0 && s.x == 479 && s.y == 288);
    r[1] = 0x80;
    r[2] = 32;
    expect(r, "OUT");
    r[1] = 0x40;
    expect(r, "UP");
    r[1] = 0xc0;
    expect(r, "EVENT");
    r[1] = 0x81;
    r[2] = 64;
    expect(r, "RANGE");
    r[0] = 2;
    expect(r, "MULTI");
    r[0] = 0;
    expect(r, "EMPTY");
    s = trace_decode(r, false, 0, 288);
    assert(s.x == -1 && s.y == -1 && s.raw_x == -1 && s.event == -1);
    s = trace_decode(NULL, false, 0x107, 288);
    assert(!strcmp(s.reason, "I2C") && s.n == -1 && s.raw_y == -1);
    puts("PASS diagnostic tags, FT6336U rotation, empty/error frames never reuse coordinates");
}
