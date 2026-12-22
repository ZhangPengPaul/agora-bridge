#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

inline constexpr char kLoopback[] = "BlackHole2ch_UID";
enum class RouteResult { ok, recording, unavailable, changed };

enum class ReaderState { unknown, idle, active };

// Only running inputs count. A process can list a device even when it only
// writes to it. A partial scan must not conceal a confirmed reader.
template<class Audio>
ReaderState inputReaders(uint32_t device, const Audio &audio) {
    std::vector<uint32_t> processes, inputs;
    if (!device || !audio.processes(processes)) return ReaderState::unknown;
    ReaderState result = ReaderState::idle;
    for (auto process : processes) {
        uint32_t running = 0;
        if (!audio.runningInput(process, running)) {
            result = ReaderState::unknown;
            continue;
        }
        if (!running) continue;
        if (!audio.inputDevices(process, inputs) || inputs.empty())
            result = ReaderState::unknown;
        else if (std::find(inputs.begin(), inputs.end(), device) != inputs.end())
            return ReaderState::active;
    }
    return result;
}

// Save the stable device UID before changing the default. Do not steal a later
// user selection or route an active voice session to a physical mic on exit.
template<class Devices> class InputRoute {
    Devices &io;
    bool claimed = false;
  public:
    explicit InputRoute(Devices &devices) : io(devices) {}
    bool active() const { return claimed && io.current() == kLoopback; }
    RouteResult acquire() {
        if (claimed) return active() ? RouteResult::ok : RouteResult::changed;
        const auto original = io.current();
        if (original.empty()) return RouteResult::unavailable;
        if (original == kLoopback) {
            claimed = true;
            return RouteResult::ok;
        }
        if (io.inUse()) return RouteResult::recording;
        io.remember(original);
        if (io.previous() != original) return RouteResult::unavailable;
        if (io.current() != original || !io.choose(kLoopback)) {
            if (io.current() != kLoopback) io.remember({});
            return RouteResult::unavailable;
        }
        claimed = true;
        return RouteResult::ok;
    }
    RouteResult restore(bool confirmed = false) {
        claimed = false;
        const auto original = io.previous();
        if (original.empty()) return RouteResult::ok;
        const auto current = io.current();
        if (current.empty()) return RouteResult::unavailable;
        if (current == kLoopback && original != kLoopback) {
            if (!confirmed && io.inUse()) return RouteResult::recording;
            if (io.current() != kLoopback || !io.choose(original)) return RouteResult::unavailable;
        }
        io.remember({});
        return RouteResult::ok;
    }
};

struct RetryDelay {
    unsigned next = 2;
    unsigned take() {
        unsigned delay = next;
        next = std::min(30u, next * 2);
        return delay;
    }
    void reset() { next = 2; }
};

inline bool joinTimedOut(bool connected, double elapsedSeconds) {
    return !connected && elapsedSeconds >= 25;
}
enum class MenuPhase { connecting, waiting, online, sharing };
inline MenuPhase menuPhase(bool connected, bool online, bool sending) {
    if (!connected) return MenuPhase::connecting;
    if (!online) return MenuPhase::waiting;
    return sending ? MenuPhase::sharing : MenuPhase::online;
}
