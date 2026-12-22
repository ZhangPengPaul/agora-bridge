#pragma once
#include "pipe.hpp"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdexcept>
#include <vector>

class VirtualOutput {
    AudioUnit unit = nullptr;
    AudioDeviceID device = kAudioObjectUnknown;
    AudioPipe &pipe;
    static constexpr auto global = kAudioObjectPropertyScopeGlobal;
    template <typename T> static bool read(AudioObjectID id, AudioObjectPropertySelector sel, T &out) {
        AudioObjectPropertyAddress key{sel, global, kAudioObjectPropertyElementMain};
        UInt32 bytes = sizeof(T);
        return AudioObjectGetPropertyData(id, &key, 0, nullptr, &bytes, &out) == noErr;
    }
    static AudioDeviceID locate() {
        AudioObjectPropertyAddress key{kAudioHardwarePropertyDevices, global,
                                       kAudioObjectPropertyElementMain};
        UInt32 bytes = 0;
        if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &key, 0, nullptr, &bytes) != noErr ||
            !bytes)
            return 0;
        std::vector<AudioDeviceID> devices(bytes / sizeof(AudioDeviceID));
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &key, 0, nullptr, &bytes, devices.data()) !=
            noErr)
            return 0;
        AudioDeviceID result = 0;
        for (auto id : devices) {
            CFStringRef uid = nullptr;
            if (!read(id, kAudioDevicePropertyDeviceUID, uid) || !uid)
                continue;
            bool match = CFEqual(uid, CFSTR("BlackHole2ch_UID"));
            CFRelease(uid);
            if (match) {
                if (result)
                    return 0;
                result = id;
            }
        }
        return result;
    }
    static OSStatus callback(void *opaque, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32,
                             UInt32 n, AudioBufferList *dest) {
        auto self = static_cast<VirtualOutput *>(opaque);
        if (!dest || dest->mNumberBuffers != 1 || dest->mBuffers[0].mNumberChannels != 2 ||
            !dest->mBuffers[0].mData || dest->mBuffers[0].mDataByteSize < 2 * n * sizeof(float))
            return kAudio_ParamError;
        self->pipe.render(static_cast<float *>(dest->mBuffers[0].mData), n);
        self->rendered += n;
        return noErr;
    }
    static void check(OSStatus s) {
        if (s != noErr)
            throw std::runtime_error("BlackHole AudioUnit error " + std::to_string(s));
    }

  public:
    std::atomic<unsigned long> rendered{0};
    explicit VirtualOutput(AudioPipe &p) : pipe(p) {}
    ~VirtualOutput() {
        if (unit) {
            AudioOutputUnitStop(unit);
            AudioUnitUninitialize(unit);
            AudioComponentInstanceDispose(unit);
        }
    }
    bool valid() const {
        UInt32 transport = 0, alive = 0;
        Float64 hz = 0;
        AudioDeviceID def = 0, alert = 0;
        if (!device || locate() != device || !read(device, kAudioDevicePropertyTransportType, transport) ||
            transport != kAudioDeviceTransportTypeVirtual ||
            !read(device, kAudioDevicePropertyDeviceIsAlive, alive) || !alive ||
            !read(device, kAudioDevicePropertyNominalSampleRate, hz) || hz != 48000 ||
            !read(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice, def) ||
            def == device ||
            !read(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultSystemOutputDevice, alert) ||
            alert == device)
            return false;
        if (!unit)
            return true;
        AudioDeviceID actual = 0;
        UInt32 sz = sizeof(actual);
        return AudioUnitGetProperty(unit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0,
                                    &actual, &sz) == noErr &&
               actual == device;
    }
    void start() {
        device = locate();
        if (!valid())
            throw std::runtime_error("Require BlackHole 2ch at 48k, not the system output");
        AudioComponentDescription desc{kAudioUnitType_Output, kAudioUnitSubType_HALOutput,
                                       kAudioUnitManufacturer_Apple, 0, 0};
        auto component = AudioComponentFindNext(nullptr, &desc);
        if (!component)
            throw std::runtime_error("No HAL output");
        check(AudioComponentInstanceNew(component, &unit));
        UInt32 inputOff = 0, outputOn = 1;
        check(AudioUnitSetProperty(unit, kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Input, 1,
                                   &inputOff, sizeof(inputOff)));
        check(AudioUnitSetProperty(unit, kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Output, 0,
                                   &outputOn, sizeof(outputOn)));
        check(AudioUnitSetProperty(unit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0,
                                   &device, sizeof(device)));
        AudioStreamBasicDescription fmt{
            48000, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, 8, 1, 8, 2, 32, 0};
        check(AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fmt,
                                   sizeof(fmt)));
        AURenderCallbackStruct cb{callback, this};
        check(AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb,
                                   sizeof(cb)));
        check(AudioUnitInitialize(unit));
        if (!valid())
            throw std::runtime_error("output changed");
        check(AudioOutputUnitStart(unit));
    }
};
