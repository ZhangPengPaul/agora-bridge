#include "touch_diag.h"
#include "trace_sample.h"
#include "../../../panel.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define TAG "ptt_diag"

typedef struct {
    uint32_t at, seq;
    const char *action;
    union {
        struct { TraceSample sample; int rc; uint32_t gap_ms, read_us; } hw;
        struct { Gate state; uint32_t mic_epoch; } ptt;
    };
} Record;

static QueueHandle_t records;
static bool ready;
static uint32_t sequence, dropped;

static void enqueue(const Record *r) {
    if (xQueueSend(records, r, 0) != pdTRUE)
        __atomic_fetch_add(&dropped, 1, __ATOMIC_RELAXED);
}

// Only the low priority consumer prints. Timestamp at sample/event, not at drain.
static void report(void *arg) {
    Record r;
    while (xQueueReceive(records, &r, portMAX_DELAY) == pdTRUE) {
        unsigned lost = __atomic_exchange_n(&dropped, 0, __ATOMIC_RELAXED);
        if (lost) ESP_LOGW(TAG, "dropped=%u", lost);
        if (!r.action) {
            const TraceSample *s = &r.hw.sample;
            ESP_LOGI(TAG, "t=%lu s=%lu %s n=%d ev=%d id=%d raw=%d,%d xy=%d,%d rc=%d dt=%lu us=%lu",
                     (unsigned long)r.at, (unsigned long)r.seq, s->reason, s->n, s->event, s->id,
                     s->raw_x, s->raw_y, s->x, s->y, r.hw.rc,
                     (unsigned long)r.hw.gap_ms, (unsigned long)r.hw.read_us);
        } else {
            const Gate *g = &r.ptt.state;
            ESP_LOGI(TAG, "t=%lu s=%lu %s link=%d armed=%d open=%d epoch=%lu mic=%lu age=%lu ui_gap=%lu",
                     (unsigned long)r.at, (unsigned long)r.seq, r.action, g->connected, g->armed, g->open,
                     (unsigned long)g->epoch, (unsigned long)r.ptt.mic_epoch,
                     g->open ? (unsigned long)(r.at - (uint32_t)g->started_ms) : 0UL,
                     g->open ? (unsigned long)(r.at - (uint32_t)g->last_ui_ms) : 0UL);
        }
    }
    vTaskDelete(NULL);
}

void touch_diag_start(void) {
    records = xQueueCreate(48, sizeof(Record));
    if (!records || xTaskCreate(report, "ptt_trace", 4096, NULL, 1, NULL) != pdPASS) {
        if (records) vQueueDelete(records);
        ESP_LOGE(TAG, "trace unavailable");
        return;
    }
    __atomic_store_n(&ready, true, __ATOMIC_RELEASE);
    ESP_LOGI(TAG, "ready after Wi-Fi setup");
}

void touch_diag_sample(const uint8_t *raw, bool accepted, int rc, int64_t start_us) {
    if (!__atomic_load_n(&ready, __ATOMIC_ACQUIRE)) return;
    static uint32_t previous, last_print;
    static bool last_active;
    const int64_t end_us = esp_timer_get_time();
    uint32_t now = end_us / 1000;
    uint32_t seq = __atomic_add_fetch(&sequence, 1, __ATOMIC_RELAXED);
    uint32_t gap = previous ? now - previous : 0;
    previous = now;
    TraceSample sample = trace_decode(raw, accepted, rc, PREVIEW_HEIGHT);
    bool active = sample.n != 0;
    // Include the first idle sample after every contact, and a quiet heartbeat.
    if (active || last_active || gap >= 100 || now - last_print >= 2000) {
        Record r = {.at = now, .seq = seq,
                    .hw = {.sample = sample, .rc = rc, .gap_ms = gap, .read_us = end_us - start_us}};
        enqueue(&r);
        last_print = now;
    }
    last_active = active;
}

void touch_diag_gate(const char *event, int64_t at_ms, Gate state, uint32_t mic_epoch) {
    if (!__atomic_load_n(&ready, __ATOMIC_ACQUIRE)) return;
    Record r = {.at = at_ms, .seq = __atomic_load_n(&sequence, __ATOMIC_RELAXED), .action = event,
                .ptt = {.state = state, .mic_epoch = mic_epoch}};
    enqueue(&r);
}
