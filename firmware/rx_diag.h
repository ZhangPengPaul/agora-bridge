#pragma once
#include <string.h>

// Retain only aggregate counters. Never relay the SDK's free-form logs to the console.
enum video_event {
    DIAG_OTHER, DIAG_NO_HANDLER, DIAG_MUTED, DIAG_PKT, DIAG_INCOMPLETE, DIAG_FORMAT,
    DIAG_ALLOC, DIAG_DELIVER, DIAG_CALLBACK, DIAG_KEY, DIAG_MAX
};
static inline enum video_event diag_video(const char *s) {
    if (!s) return DIAG_OTHER;
    if (strstr(s, "cb video data:")) return DIAG_CALLBACK;
    if (strstr(s, "not register video handler")) return DIAG_NO_HANDLER;
    if (strstr(s, "not subscribe video") || strstr(s, "ideo is muted")) return DIAG_MUTED;
    if (strstr(s, "update_frame:") || strstr(s, "video_data: uid=")) return DIAG_PKT;
    if (strstr(s, "not complete video frame") || strstr(s, "in-compelete") ||
        strstr(s, "no-continuous") || strstr(s, "regroup_video_frame_data failed")) return DIAG_INCOMPLETE;
    if (strstr(s,"Generic padding error") || strstr(s,"Invalid video") || strstr(s,"not jpeg") ||
        strstr(s,"Invalid payload") || strstr(s,"unsupported") || strstr(s,"Unknown video") ||
        strstr(s,"drop video pkt")) return DIAG_FORMAT;
    if (strstr(s,"webrtc_video_cache_alloc failed") || strstr(s,"mpq queue failed") ||
        strstr(s,"get video stream failed")) return DIAG_ALLOC;
    if (strstr(s,"deliver frame_seq")) return DIAG_DELIVER;
    if (strstr(s,"no key frame found")) return DIAG_KEY;
    return DIAG_OTHER;
}
