#pragma once
#include "policy.hpp"
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <chrono>
#include <thread>
#include <vector>

// This class only writes kAudioHardwarePropertyDefaultInputDevice. Output/alerts
// and permissions are never changed. Core Audio device IDs can change on reboot.
class CoreInputs {
    static constexpr AudioObjectID system = kAudioObjectSystemObject;
    static constexpr auto global = kAudioObjectPropertyScopeGlobal;
    static constexpr auto input = kAudioHardwarePropertyDefaultInputDevice;
    static CFStringRef key() { return CFSTR("BridgeOriginalInputUID"); }
    template <typename T>
    static bool read(AudioObjectID id, AudioObjectPropertySelector selector, T &value) {
        AudioObjectPropertyAddress address{selector, global, kAudioObjectPropertyElementMain};
        UInt32 size = sizeof(value);
        return AudioObjectGetPropertyData(id, &address, 0, nullptr, &size, &value) == noErr &&
               size == sizeof(value);
    }
    static bool list(AudioObjectID id, AudioObjectPropertySelector selector,
                     AudioObjectPropertyScope scope, std::vector<AudioObjectID> &out) {
        AudioObjectPropertyAddress address{selector, scope, kAudioObjectPropertyElementMain};
        UInt32 size = 0;
        if (AudioObjectGetPropertyDataSize(id, &address, 0, nullptr, &size) != noErr ||
            size % sizeof(AudioObjectID))
            return false;
        out.resize(size / sizeof(AudioObjectID));
        if (size && AudioObjectGetPropertyData(id, &address, 0, nullptr, &size, out.data()) != noErr)
            return false;
        out.resize(size / sizeof(AudioObjectID));
        return true;
    }
    static std::string string(CFStringRef s) {
        char value[1024];
        return s && CFStringGetCString(s, value, sizeof(value), kCFStringEncodingUTF8)
                   ? std::string(value) : std::string{};
    }
    static std::string uid(AudioDeviceID device) {
        CFStringRef ref = nullptr;
        if (!device || !read(device, kAudioDevicePropertyDeviceUID, ref) || !ref)
            return {};
        auto value = string(ref);
        CFRelease(ref);
        return value;
    }
    struct Clients {
        bool processes(std::vector<AudioObjectID> &ids) const {
            return list(system, kAudioHardwarePropertyProcessObjectList, global, ids);
        }
        bool runningInput(AudioObjectID p, UInt32 &running) const {
            return read(p, kAudioProcessPropertyIsRunningInput, running);
        }
        bool inputDevices(AudioObjectID p, std::vector<AudioObjectID> &ids) const {
            return list(p, kAudioProcessPropertyDevices, kAudioObjectPropertyScopeInput, ids);
        }
    };
    static AudioDeviceID findDevice(const std::string &target) {
        std::vector<AudioObjectID> devices;
        if (target.empty() || !list(system, kAudioHardwarePropertyDevices, global, devices))
            return 0;
        AudioDeviceID destination = 0;
        for (auto device : devices) {
            if (uid(device) != target) continue;
            if (destination) return 0;
            destination = device;
        }
        UInt32 alive = 0;
        if (!destination || !read(destination, kAudioDevicePropertyDeviceIsAlive, alive) || !alive)
            return 0;
        return destination;
    }

  public:
    std::string current() const {
        AudioDeviceID id = 0;
        return read(system, input, id) ? uid(id) : std::string{};
    }
    std::string previous() const {
        auto saved = CFPreferencesCopyAppValue(key(), kCFPreferencesCurrentApplication);
        if (!saved)
            return {};
        auto value = CFGetTypeID(saved) == CFStringGetTypeID()
            ? string(static_cast<CFStringRef>(saved)) : std::string{};
        CFRelease(saved);
        return value;
    }
    void remember(const std::string &value) {
        auto saved = value.empty() ? nullptr : CFStringCreateWithCString(nullptr, value.c_str(), kCFStringEncodingUTF8);
        CFPreferencesSetAppValue(key(), saved, kCFPreferencesCurrentApplication);
        if (saved)
            CFRelease(saved);
        CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication);
    }
    static ReaderState loopbackReaders() {
        return inputReaders(findDevice(kLoopback), Clients{});
    }
    bool inUse() const {
        // Never switch microphones on an inconclusive scan. Unlike the UI,
        // this guard applies to the current input, even if it isn't BlackHole.
        AudioDeviceID selected = 0;
        return !read(system, input, selected) || inputReaders(selected, Clients{}) != ReaderState::idle;
    }
    bool choose(const std::string &target) {
        AudioDeviceID destination = findDevice(target);
        if (!destination) return false;
        AudioObjectPropertyAddress address{input, global, kAudioObjectPropertyElementMain};
        if (AudioObjectSetPropertyData(system, &address, 0, nullptr, sizeof(destination), &destination) != noErr)
            return false;
        for (int i = 0; i < 20; ++i) {
            if (current() == target) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return current() == target;
    }
};
