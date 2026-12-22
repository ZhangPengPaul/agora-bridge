#include "../firmware/preview.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    // A minimal structural header for the preflight parser, not a decodable image.
    uint8_t data[] = {255,216,255,224,0,4,0,0,255,192,0,11,8,0,180,1,64,1,1,17,0,
                      255,218,0,8,1,1,0,0,63,0,17,255,217,0,0,0};
    PreviewMeta m;
    assert(preview_meta(data, sizeof(data), &m));
    assert(m.width==320 && m.height==180 && m.length==34);
    for (size_t i=0; i<34; ++i)
        assert(!preview_meta(data,i,&m));
    assert(!preview_meta(NULL,100,&m));
    assert(!preview_meta(data, PREVIEW_MAX_JPEG+1, &m));
    data[16]=65;
    assert(!preview_meta(data,sizeof(data),&m));
    data[16]=40;
    data[14]=192;
    assert(preview_meta(data,sizeof(data),&m) && m.width==296 && m.height==192);
    data[16]=64;
    data[14]=208;
    assert(preview_meta(data,sizeof(data),&m) && m.width==320 && m.height==208);
    assert(PREVIEW_RGB_SIZE == 320 * 208 * 2);
    data[14]=209;
    assert(!preview_meta(data,sizeof(data),&m));
    data[14]=0;
    assert(!preview_meta(data,sizeof(data),&m));
    data[14]=180;
    data[9]=194;
    assert(!preview_meta(data,sizeof(data),&m));
    data[9]=192;
    data[5]=255;
    assert(!preview_meta(data,sizeof(data),&m));
    data[5]=0;
    assert(!preview_meta(data,sizeof(data),&m));
    assert(preview_current(1,1,1000,1001));
    assert(!preview_current(1,2,1000,1001));
    assert(!preview_current(0,0,1000,1001));
    assert(!preview_current(1,1,1000,4100));
    puts("PASS JPEG dimensions, trailer, truncation, baseline only, stale and disconnect");
}
