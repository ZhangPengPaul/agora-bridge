# Third-party notices

[Agora Bridge](README.md) · **English** · [简体中文](THIRD_PARTY_NOTICES.zh-CN.md)

The [Apache License 2.0](LICENSE) at the repository root applies to Agora Bridge's own code and documentation. The components below remain subject to their respective owners' terms. This project does not change those terms or grant rights to third-party trademarks.

## Included in the repository

**Agora RTSA Lite 1.10.1 (build 1270872)** is the only third-party SDK distributed in this repository. The project maintainers have confirmed permission to distribute the following ESP32-S3 files:

- Headers in `firmware/components/agora_rtc/include/`
- `firmware/components/agora_rtc/lib/xtensa/libagora-rtc-sdk.a`

The firmware build checks the API header and static library against their expected hashes. Preserve the original copyright notices. Distributing these files with the project does not make the SDK available under this project's Apache license.

[Pinned RTSA source directory](https://github.com/junlon2006/mybot-esp32/tree/a5f5393b664125579a202e0d567a240fc0288dfd/components/mybot_stack/agora_rtc) · [Agora RTSA Lite API header for ESP32-S3](firmware/components/agora_rtc/include/agora_rtc_api.h)

## Obtained separately

### ESP-Mosaico (ESP32-S31)

The [pinned RTSA Lite 1.10.1 build 1366494 and companion AOSL port](https://github.com/junlon2006/mybot-esp32s31/tree/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/components/mybot_stack) are downloaded separately. Their SDK and license terms still apply; they are not bundled or relicensed. The S31 [manifest](firmware/boards/esp-mosaico/main/idf_component.yml) and [lockfile](firmware/boards/esp-mosaico/dependencies.lock) are separate from the S3 project.

CO5300 register settings in the Bridge display driver are adapted from the [Espressif Mosaico BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/blob/587a20eaa284deee6db8bbdae1317638aaeecaf6/components/esp-mosaico-bsp/onboard/display.c), Copyright 2026 Espressif Systems (Shanghai) CO LTD, [Apache-2.0](LICENSE). Changes include LVGL port integration, aligned partial updates and initial brightness.

### AOSL for ESP32-S3

**The AOSL license has additional conditions. It is not the standard Apache-2.0 license.** These conditions restrict hosting AOSL or its derivatives on end-user devices, the scope of applications, and competitive uses. Downloading AOSL separately does not remove those conditions. Before deploying to ESP32 devices or distributing firmware, confirm that the rights holder authorizes your use.

The repository does not include AOSL source or libraries. The setup script retrieves the matching ESP32-S3 sources and retains their LICENSE. The upstream `esp32` port differs from the `esp32-s3` directory tested with this SDK. Use the license in the version you obtain, together with any separate authorization you have. The build does not require MyBot application code, services, or credentials.

[Upstream AOSL](https://github.com/AgoraIO-Community/aosl) · [Upstream license](https://github.com/AgoraIO-Community/aosl/blob/master/LICENSE) · [Pinned companion sources and license](https://github.com/junlon2006/mybot-esp32/tree/a5f5393b664125579a202e0d567a240fc0288dfd/components/mybot_stack/aosl)

### Agora RTC SDK for macOS 4.7.0 and companion frameworks

The Mac build downloads the frameworks listed in [macos/sdk.json](macos/sdk.json), verifies the archive checksums, and bundles them in your local app. The download URLs and SHA-256 checksums come from Agora's Swift package manifests for [AgoraRtcEngine_macOS 4.7.0](https://github.com/AgoraIO/AgoraRtcEngine_macOS/blob/4.7.0/Package.swift) and [AgoraInfra_macOS 1.3.16](https://github.com/AgoraIO/AgoraInfra_macOS/blob/1.3.16/Package.swift). Frameworks and compiled apps are not committed to Git. Review the SDK terms separately before distributing a Mac installer.

### BlackHole 2ch

Bridge accesses BlackHole through Core Audio. Users install the driver separately. Neither this repository nor the locally built Bridge app includes BlackHole source or a driver. BlackHole identifies its license as GPL-3.0. Linking to installation instructions does not grant permission to integrate, bundle, or redistribute the driver. For integration, follow Existential Audio's guidance.

[Installation and FAQ](https://github.com/ExistentialAudio/BlackHole#installation) · [Licensing and integration](https://github.com/ExistentialAudio/BlackHole#can-i-integrate-blackhole-into-my-app)

### Build dependencies

- **ESP-IDF, Espressif components, and LVGL:** Provided by the developer's environment and the ESP-IDF Component Manager. Check the [component manifest](firmware/main/idf_component.yml), [version lock](firmware/dependencies.lock), and each installed version's license.
- **[PyYAML](https://github.com/yaml/pyyaml):** Used only by local configuration tools.
