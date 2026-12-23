#include "../firmware/preview.h"
#include "../firmware/mic_samples.h"
#include "../firmware/boards/ad35-s3/touch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    assert(argc == 2);
    const int core = !strcmp(argv[1], "cores3");
    const int square = !strcmp(argv[1], "esp-mosaico");
    const int w = core ? 320 : 480, h = core ? 208 : square ? 416 : 288;
    assert(PREVIEW_WIDTH == w && PREVIEW_HEIGHT == h);
    assert(PTT_BAR_HEIGHT == (square ? 64 : 32) && PREVIEW_HEIGHT + PTT_BAR_HEIGHT == BOARD_HEIGHT);
    uint8_t data[] = {255,216,255,192,0,11,8,h >> 8,h,w >> 8,w,1,1,17,0,
                      255,218,0,8,1,1,0,0,63,0,17,255,217};
    PreviewMeta m;
    assert(preview_meta(data, sizeof data, &m) && m.width == w && m.height == h);
    assert(PREVIEW_RGB_SIZE == w * h * (size_t)2);
    ++data[8];
    assert(!preview_meta(data, sizeof data, &m));
    --data[8];
    ++data[10];
    assert(!preview_meta(data, sizeof data, &m));
    if (!core && !square) {
        data[10] = 444 - 256;
        assert(preview_meta(data, sizeof data, &m) && m.width == 444);
        uint16_t x, y;
        uint8_t sample[5] = {1, 0, 0, 1, 223};
        assert(ad35_touch(sample, &x, &y) && x == 479 && y == 319);
        sample[2] = 31;
        assert(ad35_touch(sample, &x, &y) && y == 288);
        sample[2] = 32;
        assert(ad35_touch(sample, &x, &y) && y == 287);
        assert(!ad35_release(sample));
        sample[0] = 0;
        assert(!ad35_touch(sample, &x, &y) && ad35_release(sample));
        sample[0] = 2;
        assert(!ad35_touch(sample, &x, &y) && !ad35_release(sample));
        sample[0] = 1;
        sample[1] = 0x40; // release
        assert(!ad35_touch(sample, &x, &y) && ad35_release(sample));
        sample[1] = 0x81;
        sample[2] = 64; // outside portrait panel
        assert(!ad35_touch(sample, &x, &y) && !ad35_release(sample));
    }
    assert(BOARD_MIC_CHANNELS == (core ? 4 : 2));
    const int16_t samples[] = {11, 12, 13, 14, 21, 22, 23, 24};
    assert(board_sample(samples, 0) == (core ? 12 : 11));
    assert(board_sample(samples, 1) == (core ? 22 : 13));
    printf("PASS %s: %d x %d preview, %d px PTT and mic slots\n", argv[1], w, h, PTT_BAR_HEIGHT);
}
