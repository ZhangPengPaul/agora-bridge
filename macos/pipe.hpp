#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <mutex>

// Exactly one permitted sender. The audio callback never blocks on a network thread.
class AudioPipe {
    const uint32_t source;
    std::mutex lock;
    std::array<int16_t, 4800> pcm{};
    size_t first = 0, size = 0;
    bool online = false, present = false, foreign = false;
    void clear() { first = size = 0; }

  public:
    std::atomic<unsigned> dropped{0}, accepted{0}, peak{0};
    explicit AudioPipe(uint32_t uid) : source(uid) {}
    void connected(bool on) {
        std::lock_guard<std::mutex> l(lock);
        if (!on) {
            clear();
            present = false;
        }
        online = on;
    }
    void peer(uint32_t uid, bool on) {
        std::lock_guard<std::mutex> l(lock);
        if (uid != source) {
            if (on) {
                foreign = true;
                clear();
            }
            return;
        }
        present = on;
        if (!present)
            clear();
    }
    bool submit(uint32_t uid, const int16_t *data, int n, int rate, int ch) {
        if (uid != source || !data || n <= 0 || n > 960 || ch != 1 || rate != 48000)
            return false;
        std::lock_guard<std::mutex> l(lock);
        if (!online || !present || foreign)
            return false;
        if (size + n > pcm.size()) {
            clear();
            ++dropped;
        }
        unsigned p = peak.load();
        for (int i = 0; i < n; ++i) {
            pcm[(first + size++) % pcm.size()] = data[i];
            unsigned mag = data[i] < 0 ? -int(data[i]) : data[i];
            if (mag > p)
                p = mag;
        }
        peak.store(p);
        ++accepted;
        return true;
    }
    void render(float *out, size_t frames) {
        std::fill_n(out, frames * 2, 0.0f);
        std::unique_lock<std::mutex> l(lock, std::try_to_lock);
        if (!l.owns_lock() || !online || !present || foreign)
            return;
        const size_t n = std::min(frames, size);
        for (size_t i = 0; i < n; i++) {
            const float sample = pcm[(first + i) % pcm.size()] / 32768.0f;
            out[2 * i] = out[2 * i + 1] = sample;
        }
        first = (first + n) % pcm.size();
        size -= n;
    }
};
