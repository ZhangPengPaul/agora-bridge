#include "../firmware/rx_probe.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    // A datagram with JPEG markers can be a candidate, never proof of a decoded frame.
    const uint8_t jpeg[] = {0xff,0xd8,0xff,0xc0,0,0,0xff,0xd9,0,0};
    Probe p = {0};
    probe_packet(&p, NULL, 0);
    assert(p.packets == 0 && p.bytes == 0);
    probe_packet(&p, jpeg, 1);
    probe_packet(&p, jpeg, 5);
    probe_packet(&p, jpeg+5, 5);
    assert(p.packets == 3 && p.bytes == 11 && p.starts == 1 && p.ends == 1 && p.both == 0);
    probe_packet(&p, jpeg, sizeof(jpeg));
    assert(p.starts == 2 && p.ends == 2 && p.both == 1 && p.bytes == 21);
    assert(probe_ping("CoreS3 JPEG probe v1", 20));
    assert(!probe_ping("CoreS3 JPEG probe", 17));
    assert(!probe_ping(NULL, 20));
    assert(!probe_ping("CoreS3 JPEG probe v2", 20));
    puts("PASS video packet counts, split JPEG, valid probe and unrelated message");
}
