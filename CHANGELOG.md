# Changelog

[Agora Bridge](README.md) · **English** · [简体中文](CHANGELOG.zh-CN.md)

## Unreleased

- **Firmware:** Tap once to stream microphone audio hands-free, then tap again to mute. Lifting your finger no longer mutes, and the 30-second limit is gone. Disconnects and UI stalls force mute. Screen sharing is independent. Existing Mac pairings remain compatible.

## v1.4.1 — Global SDK and Agora branding

**Upgrading from v1.4.0?** Rebuild only the Mac app with `python3 tools/build.py macos`. Keep your working pairing and board firmware. No reflash is required for CoreS3, AD35-S3, or ESP-Mosaico.

- **Mac 1.4.1 (build 8):** The menu now shows **Agora RTC**. The app still uses RTC SDK 4.7.0, now from the global Agora distribution.
- **Build:** The first build downloads [seven pinned frameworks](macos/sdk.json) from `download.agora.io`, checks their SHA-256 hashes, and caches them in `build/rtc/agora/`. You can leave the old cache in place.
- **Pairing:** The wizard and both language guides now use [Agora Console](https://console.agora.io/). For UID-bound tokens, use the same channel and issue one token per UID. Token renewal remains manual.

This source release includes the specified ESP32-S3 RTSA components, not a Mac installer or pre-paired firmware. Verification covers Mac builds, signing, and offline tests, not a new live RTC session.

[Quick start](README.md) · [Pairing and tokens](docs/rtc.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## v1.4.0 — ESP-Mosaico support

ESP-Mosaico joins CoreS3 and AD35-S3 as the third board supported by Agora Bridge. Switch between their saved profiles on the Mac without re-entering credentials.

### What's new

- **ESP32-S31 firmware:** The 480 × 480 touchscreen reserves 64 pixels for push-to-talk and fits the desktop preview in the remaining 480 × 416 at a default 3 fps. Audio comes from the ES8311 microphone. Wi-Fi setup supports saved and one-time connections.
- **Offline hardware test:** `python3 tools/build.py mosaico-self-test` builds a color, touch, and microphone-level test. No RTC account, pairing, or network connection is needed to run it.
- **Mac 1.4.0 (build 7):** A dedicated ESP-Mosaico profile preserves the CoreS3 and AD35-S3/custom profiles and their existing Keychain references. Only one device profile is active at a time.

### Upgrade and verification

- Back up settings before saving a Mosaico profile. That first save upgrades settings to **v3**, which v1.3.0 cannot open. Use Mac 1.4.0 to import `build/private/esp-mosaico/mac.agorapair`.
- ESP-Mosaico uses ESP-IDF 6.1.1 and separately downloaded RISC-V RTSA/AOSL components. The two ESP32-S3 targets stay on ESP-IDF 5.4.1. **Do not reuse S3 flash commands** on a dual-OTA Mosaico.
- Hardware integration was confirmed on CoreBoard V1.2 in an isolated App ID-only project. V1.0 and V1.1 pin selection was tested in software only. All three RTC firmware targets, the offline test, and the Mac app were built from source. Token renewal remains manual.

[Quick start](README.md) · [ESP-Mosaico guide](docs/mosaico.md) · [RTC pairing](docs/rtc.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## v1.3.0 — First public release

Use an ESP32-S3 as a remote microphone for an existing Mac voice app and see the result on the board. You do not need to host your own speech recognition or desktop control service.

### Features

- **Mac menu bar app:** Connects to Agora RTC, routes audio to BlackHole 2ch, and shows the paired device and audio reader status. Pausing or quitting attempts to restore the previous input.
- **Device firmware:** Supports M5Stack CoreS3 and Wireless-Tag AD35-S3 V1.1. Hold to talk and release to mute. The touchscreen lets you save a Wi-Fi network, connect once, or switch networks.
- **Optional screen preview:** Use voice only or add a JPEG preview. Share the main display or follow the active window across selected displays. The default is 3 fps, with a maximum of 320 × 208 on CoreS3 and 480 × 288 on AD35-S3.
- **Pairing:** One local configuration generates the files for both endpoints. Token authentication is the default. App ID only is an explicit option for isolated testing.

### Verification and limitations

- The Mac app and both firmware targets were built from source and passed offline checks. A hardware test with an AD35-S3, a Mac, and a temporary RTC token verified screen return and a spoken digit read-back in Skydive. It did not test whether swapping two UID-bound tokens is rejected.
- There is no bundled token server or automatic renewal. When the device token changes, rebuild and flash the app partition, then reimport the Mac pairing. Audio goes from the board to the Mac only.
- **Releasing the talk button does not end screen sharing.** Stop the voice app, then pause or quit Bridge. Keep pairing files, firmware images, and network credentials private.
- This release includes source code and the specified RTSA components, not a Mac installer, pre-paired firmware, or AOSL source. Check third-party terms before deployment.

[Quick start](README.md) · [Pairing and tokens](docs/rtc.md) · [Firmware and partitions](docs/firmware.md) · [Testing](docs/testing.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
