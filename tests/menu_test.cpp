#include "../macos/menu/policy.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>

struct ProcessTable {
    struct Client {
        int running; // -1: the process disappeared during the scan
        std::vector<uint32_t> inputs;
    };
    std::vector<Client> clients;
    bool readable = true;
    bool processes(std::vector<uint32_t> &ids) const {
        for (uint32_t i = 0; i < clients.size(); ++i) ids.push_back(i);
        return readable;
    }
    bool runningInput(uint32_t p, uint32_t &running) const {
        if (clients[p].running < 0) return false;
        running = clients[p].running;
        return true;
    }
    bool inputDevices(uint32_t p, std::vector<uint32_t> &ids) const {
        ids = clients[p].inputs;
        return true;
    }
};

static void testBlackHoleReaders() {
    constexpr uint32_t hole = 71, builtin = 22;
    // Bridge is writing to BlackHole, another app is reading the built-in mic.
    // A configured but stopped input must not turn the indicator green.
    ProcessTable table{{{0, {hole}}, {1, {builtin}}, {0, {builtin, hole}}}};
    assert(inputReaders(hole, table) == ReaderState::idle);
    table.clients.back().running = 1; // e.g. the system capture service on Start Voice
    assert(inputReaders(hole, table) == ReaderState::active);
    table.clients.back().running = 0;
    assert(inputReaders(hole, table) == ReaderState::idle);
    table.clients.front().running = -1;
    assert(inputReaders(hole, table) == ReaderState::unknown);
    table.clients.back().running = 1; // A confirmed reader wins over an unrelated error.
    assert(inputReaders(hole, table) == ReaderState::active);
    table.clients = {{1, {}}};
    assert(inputReaders(hole, table) == ReaderState::unknown);
    table.clients.clear();
    assert(inputReaders(0, table) == ReaderState::unknown);
    table.readable = false;
    assert(inputReaders(hole, table) == ReaderState::unknown);
}

struct FakeInputs {
    std::string selected = "builtin";
    std::string saved;
    bool busy = false, fail = false, cannotSave = false;
    std::vector<std::string> writes;
    std::string current() const { return selected; }
    std::string previous() const { return saved; }
    void remember(const std::string &s) { if (!cannotSave) saved = s; }
    bool inUse() const { return busy; }
    bool choose(const std::string &s) {
        if (fail) return false;
        if (s == kLoopback) assert(!saved.empty());
        writes.push_back(s);
        selected = s;
        return true;
    }
};

int main() {
    testBlackHoleReaders();
    FakeInputs io;
    InputRoute<FakeInputs> route(io);
    assert(route.acquire() == RouteResult::ok);
    assert(io.selected == kLoopback && io.saved == "builtin");
    assert(route.acquire() == RouteResult::ok && io.writes.size() == 1);
    io.busy = true;
    assert(route.restore() == RouteResult::recording && io.selected == kLoopback);
    io.busy = false;
    assert(route.restore() == RouteResult::ok && io.selected == "builtin" && io.saved.empty());
    assert(route.restore() == RouteResult::ok && io.writes.size() == 2);
    io.selected = kLoopback; // User chose BlackHole before launch.
    assert(route.acquire() == RouteResult::ok);
    assert(route.restore() == RouteResult::ok && io.selected == kLoopback && io.writes.size() == 2);
    io.selected = "USB";
    io.busy = true;
    assert(route.acquire() == RouteResult::recording && io.selected == "USB");
    io.busy = false;
    assert(route.acquire() == RouteResult::ok);
    io.selected = "bluetooth"; // External selection must win on quit.
    assert(route.restore() == RouteResult::ok && io.selected == "bluetooth" && io.saved.empty());
    io.fail = true;
    assert(route.acquire() == RouteResult::unavailable && io.saved.empty());
    io.fail = false;
    assert(route.acquire() == RouteResult::ok);
    io.fail = true;
    assert(route.restore() == RouteResult::unavailable && io.saved == "bluetooth");
    io.fail = false;
    io.busy = true;
    InputRoute<FakeInputs> recovery(io); // New process after a previous interruption.
    assert(recovery.acquire() == RouteResult::ok && io.saved == "bluetooth");
    assert(recovery.restore(true) == RouteResult::ok && io.selected == "bluetooth");
    assert(io.saved.empty());
    io.busy = false;
    io.cannotSave = true;
    assert(route.acquire() == RouteResult::unavailable && io.selected == "bluetooth");
    RetryDelay retry;
    assert(retry.take() == 2 && retry.take() == 4 && retry.take() == 8);
    for (int i=0; i<100; ++i) assert(retry.take() <= 30);
    retry.reset();
    assert(retry.take() == 2);
    // No overall call duration limit. Timeouts only cover failed connections.
    assert(!joinTimedOut(true, 900) && !joinTimedOut(true, 86400));
    assert(!joinTimedOut(false, 10) && joinTimedOut(false, 26));
    assert(menuPhase(false, false, false) == MenuPhase::connecting);
    assert(menuPhase(true, false, false) == MenuPhase::waiting);
    assert(menuPhase(true, true, false) == MenuPhase::online);
    assert(menuPhase(true, true, true) == MenuPhase::sharing);
    assert(menuPhase(true, false, true) == MenuPhase::waiting);
    FakeInputs call;
    InputRoute<FakeInputs> connection(call);
    assert(connection.acquire() == RouteResult::ok);
    call.busy = true; // Skydive using the virtual input when RTC drops.
    for (int attempt = 0; attempt < 3; ++attempt)
        assert(connection.acquire() == RouteResult::ok);
    assert(call.writes.size() == 1 && call.saved == "builtin");
    call.busy = false;
    call.selected = "headset"; // user changed device during the reconnect delay
    assert(connection.acquire() != RouteResult::ok);
    assert(call.writes.size() == 1 && call.selected == "headset");
    assert(connection.restore() == RouteResult::ok && call.saved.empty());
    puts("PASS BlackHole reader states, route recovery, no mic takeover, recording guard, retry cap, 24h connected, live peer status");
}
