#include "../firmware/boards/esp-mosaico/revision.h"
#include "../firmware/boards/esp-mosaico/touch.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    MosaicoPins p;
    assert(!mosaico_pins(0, &p) && !mosaico_pins(0xffff, &p) && !mosaico_pins(0x0103, &p));
    assert(mosaico_pins(0x0100, &p) && p.sda == 0 && p.scl == 1 && p.codec_power_gate);
    assert(p.lcd_clock == 44 && p.lcd_reset == 42);
    for (int v=0x0101; v<=0x0102; ++v) {
        assert(mosaico_pins(v, &p) && p.sda == 56 && p.scl == 3 && !p.codec_power_gate);
        assert(p.lcd_clock == 42 && p.lcd_reset == 44);
    }
    MosaicoContact c = {0};
    mosaico_report(&c,true,1,479,63);
    assert(c.down && c.x==479 && c.y==416);
    mosaico_report(&c,true,1,240,64);
    assert(c.down && c.y==415);
    mosaico_report(&c,false,0,0,0);
    assert(!c.down);
    mosaico_report(&c,true,1,240,0);
    assert(!c.down);
    mosaico_report(&c,true,0,0,0);
    mosaico_report(&c,true,1,240,0);
    assert(c.down && c.y==479);
    mosaico_report(&c,true,2,240,0);
    assert(!c.down);
    mosaico_report(&c,true,0,0,0);
    mosaico_report(&c,true,1,480,0);
    assert(!c.down);
    mosaico_report(&c,true,0,0,0);
    mosaico_report(&c,true,1,0,480);
    assert(!c.down);
    puts("PASS Mosaico pin maps, blank revision rejection, touch orientation and fail-closed release");
}
