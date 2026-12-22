#include "viewer.h"
#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "jpeg_decoder.h"
#include <string.h>

#define TAG "rtc_mic"

typedef struct {
    uint8_t *bytes;
    size_t length;
    int64_t arrived;
    uint32_t link;
} Slot;

static uint32_t (*current_link)(void);
static SemaphoreHandle_t guard;
static TaskHandle_t decoder;
static Slot pending, work;
static lv_obj_t *image;
static uint8_t *pixels[2];
static lv_image_dsc_t descriptors[2];
// Only accessed from the LVGL thread or under the display lock.
static uint32_t shown_link;
static int64_t shown_at;

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

void preview_submit(const uint8_t *src, size_t length) {
    if (!decoder || !src || length < 16 || length > PREVIEW_MAX_JPEG)
        return;
    const uint32_t link = current_link();
    if (!link || xSemaphoreTake(guard, 0) != pdTRUE)
        return;
    // A single waiting frame. Never wait for a decoder or display in the RTC callback.
    memcpy(pending.bytes, src, length);
    pending.length = length;
    pending.arrived = now_ms();
    pending.link = link;
    xSemaphoreGive(guard);
    xTaskNotifyGive(decoder);
}

bool preview_visible(int64_t now) {
    if (!image)
        return false;
    const bool fresh = preview_current(current_link(), shown_link, shown_at, now);
    if (!fresh && !lv_obj_has_flag(image, LV_OBJ_FLAG_HIDDEN))
        lv_obj_add_flag(image, LV_OBJ_FLAG_HIDDEN);
    return fresh;
}

static void decode_task(void *unused) {
    unsigned front = 0, shown = 0, rejected = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xSemaphoreTake(guard, portMAX_DELAY);
        Slot tmp = work;
        work = pending;
        pending = tmp;
        pending.length = 0;
        xSemaphoreGive(guard);
        if (!work.length || !preview_current(current_link(), work.link, work.arrived, now_ms()))
            continue;
        PreviewMeta meta;
        if (!preview_meta(work.bytes, work.length, &meta)) {
            if (++rejected == 1 || rejected % 30 == 0)
                ESP_LOGW(TAG, "JPEG invalid header bytes=%u rejected=%u", (unsigned)work.length, rejected);
            continue;
        }
        const unsigned back = front ^ 1u;
        esp_jpeg_image_cfg_t config = {
            .indata = work.bytes, .indata_size = meta.length,
            .outbuf = pixels[back], .outbuf_size = PREVIEW_RGB_SIZE,
            .out_format = JPEG_IMAGE_FORMAT_RGB565, .out_scale = JPEG_IMAGE_SCALE_0,
        };
        esp_jpeg_image_output_t out = {0};
        esp_err_t rc = esp_jpeg_decode(&config, &out);
        if (rc != ESP_OK || out.width != meta.width || out.height != meta.height ||
            out.output_len != (size_t)meta.width * meta.height * 2u) {
            if (++rejected == 1 || rejected % 30 == 0)
                ESP_LOGW(TAG, "JPEG decode error=%d rejected=%u", rc, rejected);
            continue;
        }
        if (!lvgl_port_lock(100))
            continue;
        if (!preview_current(current_link(), work.link, work.arrived, now_ms())) {
            lvgl_port_unlock();
            continue;
        }
        // The board driver swaps RGB565 bytes at flush, not in the JPEG decoder.
        lv_image_dsc_t *d = &descriptors[back];
        *d = (lv_image_dsc_t){
            .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565,
                       .w = meta.width, .h = meta.height, .stride = meta.width * 2},
            .data_size = out.output_len,
            .data = pixels[back],
        };
        lv_image_set_src(image, d);
        lv_obj_align(image, LV_ALIGN_TOP_MID, 0, (PREVIEW_HEIGHT - meta.height) / 2);
        lv_obj_remove_flag(image, LV_OBJ_FLAG_HIDDEN);
        shown_link = work.link;
        shown_at = work.arrived;
        front = back;
        lvgl_port_unlock();
        if (++shown == 1 || shown % 15 == 0)
            ESP_LOGI(TAG, "JPEG displayed=%u size=%ux%u rejected=%u", shown, meta.width, meta.height, rejected);
    }
}

bool preview_init(uint32_t (*link)(void)) {
    current_link = link;
    const uint32_t caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    pending.bytes = heap_caps_malloc(PREVIEW_MAX_JPEG, caps);
    work.bytes = heap_caps_malloc(PREVIEW_MAX_JPEG, caps);
    pixels[0] = heap_caps_malloc(PREVIEW_RGB_SIZE, caps);
    pixels[1] = heap_caps_malloc(PREVIEW_RGB_SIZE, caps);
    guard = xSemaphoreCreateMutex();
    if (!pending.bytes || !work.bytes || !pixels[0] || !pixels[1] || !guard)
        goto fail;
    image = lv_image_create(lv_screen_active());
    lv_obj_add_flag(image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE);
    if (xTaskCreatePinnedToCore(decode_task, "jpeg_lcd", 8192, NULL, 2, &decoder, 1) == pdPASS)
        return true;
    lv_obj_delete(image);
    image = NULL;
fail:
    decoder = NULL;
    if (guard)
        vSemaphoreDelete(guard);
    free(pending.bytes);
    free(work.bytes);
    free(pixels[0]);
    free(pixels[1]);
    return false;
}
