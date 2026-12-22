#pragma once
#include <CoreGraphics/CoreGraphics.h>
#include <chrono>
#include <set>
#include <vector>

struct DisplayArea {
    CGDirectDisplayID id;
    CGRect bounds;
};
using DisplayLayout = std::vector<DisplayArea>;
using DisplaySet = std::set<CGDirectDisplayID>;

// Quartz global points throughout: mixing Retina pixels and points biases the vote.
inline CGDirectDisplayID dominantDisplay(CGRect window, const DisplayLayout &layout) {
    if (CGRectIsEmpty(window) || CGRectIsInfinite(window)) return 0;
    const double threshold = window.size.width * window.size.height * .60;
    for (const auto &d : layout) {
        const auto overlap = CGRectIntersection(window, d.bounds);
        if (!CGRectIsEmpty(overlap) && overlap.size.width * overlap.size.height >= threshold)
            return d.id;
    }
    return 0;
}

class DisplayFollow {
    using Millis = std::chrono::milliseconds;
    CGDirectDisplayID main = 0, selected = 0, pending = 0;
    DisplaySet extra;
    Millis since{}, last{};
    unsigned count = 0;

    bool allowed(CGDirectDisplayID id) const { return id && (id == main || extra.count(id)); }
    void clear() { pending = count = 0; }

  public:
    void configure(CGDirectDisplayID pinned, const DisplaySet &displays) {
        main = pinned;
        extra = displays;
        if (!allowed(selected)) selected = main;
        clear();
    }
    CGDirectDisplayID current() const { return selected; }
    bool following() const { return !extra.empty(); }
    void observe(CGDirectDisplayID window, CGDirectDisplayID key, CGDirectDisplayID pointer, Millis now) {
        if (!following() || !allowed(window) || window == selected) return clear();
        if (window != pending || now - last > Millis(400)) {
            pending = window;
            count = 0;
            since = now;
        }
        last = now;
        // The pointer never chooses a display. A conflicting keyboard screen and
        // pointer can be a transient app switch: require a longer stable window.
        const Millis delay(key && key != window && pointer != window ? 600 : 300);
        if (++count >= 3 && now - since >= delay) {
            selected = window;
            clear();
        }
    }
};
