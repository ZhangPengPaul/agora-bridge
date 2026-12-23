#pragma once
#include "screen.hpp"
#include <charconv>
#include <cstdint>
#include <fstream>
#include <regex>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

inline uint32_t positiveNumber(std::string_view text) {
    uint32_t value = 0;
    const char *end = text.data() + text.size();
    auto r = std::from_chars(text.data(), end, value);
    if (r.ec != std::errc{} || r.ptr != end || !value)
        throw std::invalid_argument("Expected a positive integer");
    return value;
}

inline int videoNumber(std::string_view text) {
    uint32_t value = positiveNumber(text);
    if (value > 1280) throw std::invalid_argument("Video parameter out of range");
    return int(value);
}

struct Pair {
    std::string app, room;
    uint32_t board, mac;
    std::string token;
    std::string preset;
    VideoConfig video{};
    bool share = false;

    static std::string credential(const std::string &mode, const std::string &value) {
        if (mode == "app_id_only" && value == "-") return {};
        if (mode != "token" || value.size() < 32 || value.size() > 512 ||
            !std::regex_match(value, std::regex("00[67][A-Za-z0-9+/=_-]+")))
            throw std::invalid_argument("Expected an RTC token, not an App Certificate");
        return value;
    }
    const char *rtcToken() const { return token.empty() ? nullptr : token.c_str(); }

    Pair(std::string project, std::string channel, uint32_t peer, uint32_t local,
         std::string rtc = {})
        : app(std::move(project)), room(std::move(channel)), board(peer), mac(local), token(std::move(rtc)) {
        if (!std::regex_match(app, std::regex("[a-fA-F0-9]{32}")) ||
            !std::regex_match(room, std::regex("[A-Za-z0-9_.-]{1,63}")) ||
            !board || !mac || board == mac)
            throw std::invalid_argument("Invalid RTC pairing");
        if (!token.empty()) credential("token", token);
    }

    static bool fitsPreset(const std::string &name, const VideoConfig &box) {
        if (!box.valid()) return false;
        if (name == "cores3") return box.validForCoreS3();
        if (name == "esp-mosaico") return box.width <= 480 && box.height <= 416;
        if (name == "ad35-s3") return box.width <= 480 && box.height <= 288;
        return false;
    }

    // Generated mac.agorapair and the original read-only CoreS3 room file.
    explicit Pair(const char *path) {
        struct stat meta {};
        if (lstat(path, &meta) || !S_ISREG(meta.st_mode) || meta.st_uid != getuid() ||
            (meta.st_mode & 0077) || meta.st_size > 2048)
            throw std::runtime_error("Require a private pairing file (0600)");
        std::ifstream f(path);
        std::string first, project, channel, peer, local, extra;
        if (!(f >> first)) throw std::runtime_error("Empty pairing");
        if (first == "agora-pair-v2") {
            std::string name, mode, media, w, h, rate, secret;
            if (!(f >> name >> mode >> media >> w >> h >> rate >> project >> channel >> peer >> local >> secret) ||
                (media != "screen" && media != "voice"))
                throw std::runtime_error("Invalid profile");
            *this = Pair(project,channel,positiveNumber(peer),positiveNumber(local),credential(mode,secret));
            preset = name;
            share = media == "screen";
            video = {videoNumber(w),videoNumber(h),videoNumber(rate)};
            if (!fitsPreset(name, video))
                throw std::runtime_error("Invalid board preview");
        } else {
            if (!(f >> channel >> peer >> local)) throw std::runtime_error("Invalid legacy pairing");
            *this = Pair(first,channel,positiveNumber(peer),positiveNumber(local));
            if (!std::regex_match(room, std::regex("mic_[a-f0-9]{32}")) ||
                board < 100000 || board >= 900000 || mac < 1000000 || mac >= 1800000)
                throw std::runtime_error("Invalid legacy pairing");
        }
        if (f >> extra || !f.eof()) throw std::runtime_error("Unexpected pairing data");
    }
};
