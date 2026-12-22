# Changelog

[Agora Bridge](README.md) · **English** · [简体中文](CHANGELOG.zh-CN.md)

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
