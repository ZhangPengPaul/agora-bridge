// Standalone tap-to-talk sender and opt-in RTSA downlink probe. No REST, speaker or camera.
#include <string.h>
#include "board.h"
#include "network.h"
#include "wifi_setup.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "agora_rtc_api.h"
#include "rtc_credentials.h"
#include "mic_button.h"
#ifdef BRIDGE_TOUCH_DIAG
#include "touch_diag.h"
#endif
#include "status.h"
#ifdef BRIDGE_RX_PROBE
#include "rx_probe.h"
#ifdef BRIDGE_RX_VIDEO
#include <stdarg.h>
#include "rx_diag.h"
#endif
#endif

#define TAG "rtc_mic"
#ifdef BRIDGE_RX_VIDEO
#include "viewer.h"
// Match the ESP32-S3 1.10.1 package's 60 ms G.722 cadence.
#define PACKET_MS 60
static uint32_t link_epoch;
static lv_obj_t *heading;
#else
#define PACKET_MS 20
#endif
#define SAMPLES (16 * PACKET_MS)
static connection_id_t conn = CONNECTION_ID_INVALID;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static Gate gate;
static bool wifi, joined, receiver, failed, capturing, auth_failed;
static uint32_t frames;
static int wifi_reason;
static lv_obj_t *button, *caption, *status;

static int64_t ms(void) { return esp_timer_get_time() / 1000; }
#ifdef BRIDGE_RX_PROBE
static Probe probe;
#ifdef BRIDGE_RX_VIDEO
static unsigned sdk_events[DIAG_MAX], callbacks, accepted;
static int tally_log(const char *fmt, ...) {
    const char *s = fmt;
    va_list args;
    va_start(args, fmt);
    if (fmt && (!strcmp(fmt, "%s") || !strcmp(fmt, "%s\n")))
        s = va_arg(args, const char *);
    enum video_event event = diag_video(s);
    va_end(args);
    __atomic_fetch_add(&sdk_events[event], 1, __ATOMIC_RELAXED);
    return 0;
}
static unsigned event_count(enum video_event e) {
    return __atomic_load_n(&sdk_events[e], __ATOMIC_RELAXED);
}
#endif
static void video_signal(connection_id_t id, uint32_t uid, bool muted) {
    if (id != conn || uid != MIC_MAC_UID)
        return;
    portENTER_CRITICAL(&lock);
    ++probe.video_signals;
    portEXIT_CRITICAL(&lock);
    ESP_LOGI(TAG, "video muted=%d", muted);
}
static void rtc_stats(connection_id_t id, rtc_stats_t stats) {
    if (id != conn)
        return;
    portENTER_CRITICAL(&lock);
    ++probe.stats;
    probe.kbps = stats.rx_video_kbitrate;
    portEXIT_CRITICAL(&lock);
}
#ifndef BRIDGE_RX_VIDEO
static int input_probe(connection_id_t id, rtc_packet_type_e type, const void *src,
                       uint16_t len, void *dst, uint16_t capacity) {
    if (id == conn && type == RTC_PACKET_TYPE_VIDEO) {
        portENTER_CRITICAL(&lock);
        if (joined && receiver && !failed)
            probe_packet(&probe, src, len);
        portEXIT_CRITICAL(&lock);
    }
    return 0; // Pass through; the input hook does not identify a sender or deliver complete frames.
}
#endif
static void message_probe(connection_id_t id, uint32_t uid, int stream, const char *data,
                          size_t len, uint64_t sent) {
    if (id != conn || uid != MIC_MAC_UID || !probe_ping(data, len))
        return;
    portENTER_CRITICAL(&lock);
    if (joined && receiver && !failed)
        ++probe.pings;
    portEXIT_CRITICAL(&lock);
}
static void report_probe(int64_t now) {
    static int64_t due;
    if (now < due)
        return;
    due = now + 2000;
    portENTER_CRITICAL(&lock);
    Probe p = probe;
    bool active = joined && receiver && !failed;
    portEXIT_CRITICAL(&lock);
    if (!active)
        return;
#ifdef BRIDGE_RX_VIDEO
    ESP_LOGI(TAG, "av stats=%lu kbps=%u ping=%lu cb=%u matched=%u free=%u", (unsigned long)p.stats,
             p.kbps, (unsigned long)p.pings, __atomic_load_n(&callbacks, __ATOMIC_RELAXED),
             __atomic_load_n(&accepted, __ATOMIC_RELAXED), (unsigned)esp_get_free_heap_size());
    ESP_LOGI(TAG, "diag logs=%u nohandler=%u muted=%u pkt=%u loss=%u fmt=%u mem=%u out=%u cb=%u key=%u",
             event_count(DIAG_OTHER), event_count(DIAG_NO_HANDLER), event_count(DIAG_MUTED),
             event_count(DIAG_PKT), event_count(DIAG_INCOMPLETE), event_count(DIAG_FORMAT),
             event_count(DIAG_ALLOC), event_count(DIAG_DELIVER), event_count(DIAG_CALLBACK),
             event_count(DIAG_KEY));
#else
        ESP_LOGI(TAG, "rx stats=%lu kbps=%u signals=%lu ping=%lu pkts=%lu bytes=%lu jpg=%lu/%lu/%lu",
                 (unsigned long)p.stats, p.kbps, (unsigned long)p.video_signals, (unsigned long)p.pings,
                 (unsigned long)p.packets, (unsigned long)p.bytes, (unsigned long)p.starts,
                 (unsigned long)p.ends, (unsigned long)p.both);
#endif
}
#endif
static void refresh_link(void) {
    bool ready = wifi && joined && receiver && !failed;
#ifdef BRIDGE_RX_VIDEO
    if (ready && !gate.connected)
        ++link_epoch;
#endif
    link_state(&gate, ready);
}
#ifdef BRIDGE_RX_VIDEO
static uint32_t current_link(void) {
    portENTER_CRITICAL(&lock);
    uint32_t gen = gate.connected ? link_epoch : 0;
    portEXIT_CRITICAL(&lock);
    return gen;
}
static void video_data(connection_id_t id, uint32_t uid, uint16_t sent_ts,
                       const void *src, size_t length, const video_frame_info_t *info) {
#ifdef BRIDGE_RX_PROBE
    if (__atomic_add_fetch(&callbacks, 1, __ATOMIC_RELAXED) == 1)
        ESP_LOGI(TAG, "callback conn_ok=%d uid_ok=%d data_ok=%d codec=%d", id == conn,
                 uid == MIC_MAC_UID, src != NULL && length != 0, info ? (int)info->data_type : -1);
#endif
    if (id != conn || uid != MIC_MAC_UID || !info || !src || !length)
        return;
#ifdef BRIDGE_RX_PROBE
    __atomic_fetch_add(&accepted, 1, __ATOMIC_RELAXED);
#endif
    static unsigned seen;
    if (++seen == 1 || seen % 30 == 0)
        ESP_LOGI(TAG, "video frames=%u codec=%d bytes=%u", seen, info->data_type, (unsigned)length);
    if (info->data_type == VIDEO_DATA_TYPE_GENERIC_JPEG)
        preview_submit(src, length);
}
// Register the complete receive path, but never play or persist downlink audio.
static void ignore_audio(connection_id_t id, uint32_t uid, uint16_t ts,
                         const void *data, size_t length, const audio_frame_info_t *info) {}

static void service_video_link(void) {
    static uint32_t subscribed;
    static int64_t key_due;
    uint32_t link = current_link();
    if (!link)
        return;
    if (link != subscribed) {
        subscribed = link;
        int rc = agora_rtc_mute_remote_video(conn, MIC_MAC_UID, false);
        ESP_LOGI(TAG, "explicit remote video subscribe rc=%d", rc);
        key_due = ms() + 1500;
    } else if (key_due && ms() >= key_due) {
        key_due = 0;
        int rc = agora_rtc_request_video_key_frame(conn, MIC_MAC_UID, VIDEO_STREAM_HIGH);
        ESP_LOGI(TAG, "key frame request rc=%d", rc);
    }
}
#endif
static void fail(const char *stage, int code) {
    portENTER_CRITICAL(&lock);
    failed = true;
    if (code == 109 || code == 110 || code == 115 || code == -109 || code == -110 || code == -115)
        auth_failed = true;
    capturing = false;
    refresh_link();
    portEXIT_CRITICAL(&lock);
    ESP_LOGE(TAG, "blocked stage=%s code=%d", stage, code);
}
static void touch(lv_event_t *e) {
    const lv_event_code_t code = lv_event_get_code(e);
    const int64_t t = ms();
    portENTER_CRITICAL(&lock);
    mic_button_event(&gate, code, t);
#ifdef BRIDGE_TOUCH_DIAG
    const Gate observed = gate;
#endif
    portEXIT_CRITICAL(&lock);
#ifdef BRIDGE_TOUCH_DIAG
    if (code == LV_EVENT_PRESSED)
        touch_diag_gate("PRESSED", t, observed, 0);
    else if (code == LV_EVENT_RELEASED)
        touch_diag_gate("RELEASED", t, observed, 0);
    else if (code == LV_EVENT_PRESS_LOST)
        touch_diag_gate("PRESS_LOST", t, observed, 0);
    else if (code == LV_EVENT_SHORT_CLICKED)
        touch_diag_gate("SHORT_CLICKED", t, observed, 0);
    else if (code == LV_EVENT_LONG_PRESSED)
        touch_diag_gate("LONG_PRESSED", t, observed, 0);
#endif
}
static void render(lv_timer_t *unused) {
    static int previous = -1, previous_reason = -1;
    const int64_t t = ms();
#ifdef BRIDGE_RX_PROBE
    report_probe(t);
#endif
    portENTER_CRITICAL(&lock);
    const bool allowed = gate_ui_tick(&gate, t);
    int why = wifi_reason;
    int phase = auth_failed             ? 8
                : failed                ? 0
                : !wifi                 ? 1
                : !joined               ? 2
                : !receiver             ? 3
                : capturing && !allowed ? 4
                : allowed               ? (capturing ? 7 : 6)
                                        : 5;
    portEXIT_CRITICAL(&lock);
#ifdef BRIDGE_RX_VIDEO
    static bool was_visible;
    bool visible = preview_visible(t);
    if (was_visible != visible) {
        if (visible) {
            lv_obj_add_flag(heading, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(status, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(heading, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(status, LV_OBJ_FLAG_HIDDEN);
        }
        was_visible = visible;
    }
#endif
    if (previous == phase && previous_reason == why)
        return;
    previous_reason = why;
    previous = phase;
    const char *labels[] = {"STOPPED", "WI-FI", "JOINING", "WAIT MAC", "STOPPING",
                            "TAP TO TALK", "STARTING", "ON AIR - TAP TO STOP", "RTC AUTH"};
    const char *details[] = {"Check USB log / restart", wifi_hint(why),
                             "Connecting to Agora RTC", "Open the Mac receiver",
                             "Closing microphone",      "Mic off - tap to start",
                             "Opening microphone",      "Live microphone - tap to mute",
                             "Check / refresh RTC token"};
    lv_label_set_text(caption, labels[phase]);
    lv_label_set_text(status, details[phase]);
    lv_obj_set_style_bg_color(button,
                              lv_color_hex((phase == 6 || phase == 7) ? 0xd54233
                                           : phase == 5 ? 0x057f70
                                                        : 0x33485e),
                              0);
    ESP_LOGI(TAG, "state=%s", labels[phase]);
}
static bool display(void) {
    if (board_display_start() != ESP_OK || !lvgl_port_lock(1500))
        return false;
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x0d1927), 0);
    lv_obj_set_style_text_color(screen, lv_color_white(), 0);
#ifdef BRIDGE_RX_VIDEO
    if (!preview_init(current_link))
        ESP_LOGW(TAG, "preview allocation failed - keeping audio");
    heading = lv_label_create(screen);
#else
    lv_obj_t *heading = lv_label_create(screen);
#endif
    lv_label_set_text(heading, "AGORA    /    " BOARD_NAME);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 16);
    button = lv_button_create(screen);
#ifdef BRIDGE_RX_VIDEO
    _Static_assert(PREVIEW_WIDTH == BOARD_WIDTH && PREVIEW_HEIGHT + PTT_BAR_HEIGHT == BOARD_HEIGHT,
                   "Preview and microphone bar must fit the screen exactly");
    lv_obj_set_size(button, BOARD_WIDTH, PTT_BAR_HEIGHT);
    lv_obj_set_style_pad_ver(button, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(button, 0, LV_PART_MAIN);
    lv_obj_align(button, LV_ALIGN_BOTTOM_MID, 0, 0);
#else
    lv_obj_set_size(button, 284, 135);
    lv_obj_center(button);
#endif
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(button, touch, LV_EVENT_ALL, NULL);
    caption = lv_label_create(button);
    lv_obj_center(caption);
    status = lv_label_create(screen);
#ifdef BRIDGE_RX_VIDEO
    lv_obj_align(status, LV_ALIGN_TOP_MID, 0, PREVIEW_HEIGHT / 2 - 8);
#else
    lv_obj_align(status, LV_ALIGN_BOTTOM_MID, 0, -16);
#endif
    render(NULL);
    lv_timer_create(render, 70, NULL);
    lvgl_port_unlock();
    return board_backlight_on() == ESP_OK;
}
static void network(bool up, int reason) {
    portENTER_CRITICAL(&lock);
    wifi = up;
    wifi_reason = reason;
    refresh_link();
    portEXIT_CRITICAL(&lock);
}
static void join_ok(connection_id_t id, uint32_t uid, int elapsed) {
    if (id != conn || uid != MIC_BOARD_UID) {
        fail("uid", 1);
        return;
    }
    portENTER_CRITICAL(&lock);
    joined = true;
    refresh_link();
    portEXIT_CRITICAL(&lock);
    ESP_LOGI(TAG, "RTC joined in %d ms", elapsed);
}
static void lost(connection_id_t id) {
    portENTER_CRITICAL(&lock);
    joined = receiver = false;
    refresh_link();
    portEXIT_CRITICAL(&lock);
    ESP_LOGW(TAG, "RTC offline");
}
static void peer_in(connection_id_t id, uint32_t uid, int elapsed) {
    if (id != conn || uid != MIC_MAC_UID) {
        fail("unknown-peer", 1);
        return;
    }
    portENTER_CRITICAL(&lock);
    receiver = true;
#ifdef BRIDGE_RX_PROBE
    probe = (Probe){0};
#endif
    refresh_link();
    portEXIT_CRITICAL(&lock);
    ESP_LOGI(TAG, "Mac joined");
}
static void peer_out(connection_id_t id, uint32_t uid, int reason) {
    if (uid != MIC_MAC_UID)
        return;
    portENTER_CRITICAL(&lock);
    receiver = false;
    refresh_link();
    portEXIT_CRITICAL(&lock);
    ESP_LOGI(TAG, "Mac left");
}
static void error_cb(connection_id_t id, int code, const char *message) { fail("RTC", code); }
static void token_expiring(connection_id_t id, const char *unused) {
    if (id == conn) ESP_LOGW(TAG, "RTC credential expiring: refresh the local pairing");
}
static agora_rtc_event_handler_t cb = {.on_error = error_cb,
                                       .on_token_privilege_will_expire = token_expiring,
#ifdef BRIDGE_RX_VIDEO
                                       .on_audio_data = ignore_audio,
                                       .on_video_data = video_data,
#endif
#ifdef BRIDGE_RX_PROBE
                                       .on_user_mute_video = video_signal,
                                       .on_rtc_stats = rtc_stats,
#ifndef BRIDGE_RX_VIDEO
                                       .on_packet_input_hook = input_probe,
#endif
                                       .on_stream_message = message_probe,
#endif
                                       .on_join_channel_success = join_ok,
                                       .on_rejoin_channel_success = join_ok,
                                       .on_connection_lost = lost,
                                       .on_reconnecting = lost,
                                       .on_user_joined = peer_in,
                                       .on_user_offline = peer_out};
static void audio(void) {
    static int16_t mono[SAMPLES];
    bool opened = false;
    uint32_t epoch = 0;
    while (true) {
#ifdef BRIDGE_RX_VIDEO
        // A latched microphone may never go idle for the deferred keyframe request.
        service_video_link();
#endif
        portENTER_CRITICAL(&lock);
        bool valid = can_stream(&gate, ms());
        uint32_t next = gate.epoch;
#ifdef BRIDGE_TOUCH_DIAG
        const Gate observed = gate;
#endif
        portEXIT_CRITICAL(&lock);
        if (opened && (!valid || epoch != next)) {
#ifdef BRIDGE_TOUCH_DIAG
            touch_diag_gate("MIC_CLOSE", ms(), observed, epoch);
#endif
            int rc = board_mic_close();
            opened = false;
            portENTER_CRITICAL(&lock);
            capturing = false;
            portEXIT_CRITICAL(&lock);
            ESP_LOGI(TAG, "mic closed frames=%lu", (unsigned long)frames);
            if (rc != ESP_OK)
                fail("close", rc);
            continue;
        }
        if (!valid) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        if (!opened) {
            epoch = next;
#ifdef BRIDGE_TOUCH_DIAG
            touch_diag_gate("MIC_OPEN", ms(), observed, epoch);
#endif
            int rc = board_mic_open();
            if (rc != ESP_OK) {
                fail("mic-open", rc);
                return;
            }
            opened = true;
            portENTER_CRITICAL(&lock);
            capturing = epoch == gate.epoch && can_stream(&gate, ms());
#ifdef BRIDGE_TOUCH_DIAG
            const Gate after_open = gate;
#endif
            portEXIT_CRITICAL(&lock);
#ifdef BRIDGE_TOUCH_DIAG
            touch_diag_gate("MIC_READY", ms(), after_open, epoch);
#endif
            frames = 0;
            continue;
        }
        int rc = board_mic_read(mono, SAMPLES);
        if (rc != ESP_OK) {
            board_mic_close();
            fail("read", rc);
            return;
        }
        portENTER_CRITICAL(&lock);
        bool send = can_stream(&gate, ms()) && epoch == gate.epoch;
        portEXIT_CRITICAL(&lock);
        if (!send)
            continue;
        audio_frame_info_t info = {.data_type = AUDIO_DATA_TYPE_PCM};
        rc = agora_rtc_send_audio_data(conn, mono, sizeof(mono), &info);
        if (rc != 0) {
            fail("send", rc);
            continue;
        }
#ifdef BRIDGE_TOUCH_DIAG
        if (!frames) touch_diag_gate("FIRST_SENT", ms(), observed, epoch);
#endif
        ++frames;
    }
}
void app_main(void) {
    esp_log_level_set("wifi", ESP_LOG_ERROR);
    ESP_LOGI(TAG, BOARD_NAME " RTC microphone / boot muted");
#ifdef BRIDGE_TOUCH_DIAG
    ESP_LOGI(TAG, "PTT trace build; sampling disabled during Wi-Fi setup");
#endif
    if (!display()) {
        fail("display", 1);
        return;
    }
    esp_err_t net = bridge_network_start(network);
    wifi_enable_reconfigure();
    if (net != ESP_OK) {
        fail("wifi", net);
        return;
    }
    while (true) {
        portENTER_CRITICAL(&lock);
        bool up = wifi, blocked = failed;
        portEXIT_CRITICAL(&lock);
        if (blocked)
            return;
        if (up)
            break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
#ifdef BRIDGE_TOUCH_DIAG
    touch_diag_start();
#endif
    rtc_service_option_t *service = NULL;
#if defined(BRIDGE_RX_PROBE) && defined(BRIDGE_RX_VIDEO)
    static rtc_service_option_t diag = {
        .area_code = AREA_CODE_GLOB,
        .log_cfg = {.log_level = RTC_LOG_DEBUG, .log_printf = tally_log},
    };
    service = &diag;
#endif
    int rc = agora_rtc_init(MIC_APP_ID, &cb, service);
    if (rc) {
        fail("init", rc);
        return;
    }
    if (!service)
        agora_rtc_set_log_level(RTC_LOG_ERROR);
    rc = agora_rtc_create_connection(&conn);
    if (rc) {
        fail("create", rc);
        return;
    }
    rtc_channel_options_t options = {0};
    options.auto_subscribe_audio = false;
#if defined(BRIDGE_RX_PROBE) || defined(BRIDGE_RX_VIDEO)
    options.auto_subscribe_video = true;
    ESP_LOGI(TAG, "JPEG probe active video_sub=1");
#ifdef BRIDGE_RX_VIDEO
    options.auto_subscribe_audio = true;
    options.enable_audio_jitter_buffer = true;
    options.enable_audio_decode = true;
    ESP_LOGI(TAG, "AV preview=%dx%d ptt=%d", PREVIEW_WIDTH, PREVIEW_HEIGHT, PTT_BAR_HEIGHT);
    ESP_LOGI(TAG, "JPEG callback ready audio_ms=%d", PACKET_MS);
#endif
#else
    options.auto_subscribe_video = false;
#endif
    options.audio_codec_opt.audio_codec_type = AUDIO_CODEC_TYPE_G722;
    options.audio_codec_opt.pcm_sample_rate = 16000;
    options.audio_codec_opt.pcm_channel_num = 1;
    options.audio_codec_opt.pcm_duration = PACKET_MS;
    rc = agora_rtc_join_channel(conn, MIC_CHANNEL, MIC_BOARD_UID, bridge_rtc_token(), &options);
    if (rc) {
        fail("join", rc);
        return;
    }
    audio();
}
