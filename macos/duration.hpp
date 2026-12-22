#pragma once
#include <charconv>
#include <stdexcept>
#include <string_view>

inline int parseDuration(std::string_view text) {
    if (text == "forever") return 0;
    int seconds = 0;
    auto end = text.data() + text.size();
    auto r = std::from_chars(text.data(), end, seconds);
    if (r.ec != std::errc{} || r.ptr != end || seconds <= 0)
        throw std::invalid_argument("Use positive seconds or forever");
    return seconds;
}
