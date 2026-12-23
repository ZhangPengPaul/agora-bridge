# 第三方组件与发布边界

[Agora Bridge](README.zh-CN.md) · [English](THIRD_PARTY_NOTICES.md) · **简体中文**

仓库根目录的 [Apache License 2.0](LICENSE) 适用于 Agora Bridge 自有代码和文档。以下组件仍由各自权利人按其原有条款授权，本项目不变更其许可，也不授予第三方商标使用权。

仓库中随附的第三方 SDK 文件仅为 `firmware/components/agora_rtc/include/` 下的头文件和 `firmware/components/agora_rtc/lib/xtensa/libagora-rtc-sdk.a`。请保留原版权声明。**AOSL 的许可另有限制，并非标准 Apache-2.0。** 其附加条款涉及在终端用户设备上托管 AOSL 或其衍生作品、应用范围和竞争性用途。独立下载并不免除这些条件；在 ESP32 设备上部署或向他人提供固件前，请向权利方确认对应授权。

| 组件 | 本仓库如何使用 | 来源与注意事项 |
|---|---|---|
| Agora RTSA Lite 1.10.1 (1270872) | 随源保留 ESP32-S3 头文件和静态库，构建时校验头文件与库 | 项目方已确认本 SDK 可以分发。保留原版权声明；并非将 SDK 以本项目许可证开源。[固定来源](https://github.com/junlon2006/mybot-esp32/tree/a5f5393b664125579a202e0d567a240fc0288dfd/components/mybot_stack/agora_rtc) · [ESP32-S3 的 Agora RTSA Lite API 头文件](firmware/components/agora_rtc/include/agora_rtc_api.h) |
| ESP-Mosaico（ESP32-S31） | [RTSA Lite 1.10.1 build 1366494 与配套 AOSL 适配层](https://github.com/junlon2006/mybot-esp32s31/tree/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/components/mybot_stack) 由脚本单独下载，不打包，不改变许可。 | S31 有独立的[清单](firmware/boards/esp-mosaico/main/idf_component.yml)及[依赖锁](firmware/boards/esp-mosaico/dependencies.lock)。驱动的 CO5300 寄存器设置改编自[乐鑫 BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/blob/587a20eaa284deee6db8bbdae1317638aaeecaf6/components/esp-mosaico-bsp/onboard/display.c)，Copyright 2026 Espressif Systems (Shanghai) CO LTD，[Apache-2.0](LICENSE)，修改了 LVGL 接入、分区刷新对齐和初始亮度。 |
| AOSL | 不将源码或库提交进 Git。由开发者获取配套 ESP32-S3 版本并保留其 LICENSE。 | [Agora AOSL](https://github.com/AgoraIO-Community/aosl) · [上游许可](https://github.com/AgoraIO-Community/aosl/blob/master/LICENSE) · [配套源码和许可](https://github.com/junlon2006/mybot-esp32/tree/a5f5393b664125579a202e0d567a240fc0288dfd/components/mybot_stack/aosl)。请以实际取用版本中的 LICENSE 和你获得的授权为准。 |
| Agora RTC SDK for macOS 4.7.0 及配套组件 | 构建时按[清单](macos/sdk.json)下载、校验并打包到本地应用。下载地址和 SHA-256 来自 Agora 官方的 [AgoraRtcEngine_macOS 4.7.0](https://github.com/AgoraIO/AgoraRtcEngine_macOS/blob/4.7.0/Package.swift) 和 [AgoraInfra_macOS 1.3.16](https://github.com/AgoraIO/AgoraInfra_macOS/blob/1.3.16/Package.swift) 清单。 | 不把框架或构建成品提交到 Git；分发 Mac 安装包前另行确认 SDK 协议。 |
| BlackHole 2ch | 仅使用用户自行安装的 Core Audio 设备；仓库和本地应用均不包含该驱动或源码 | [安装和 FAQ](https://github.com/ExistentialAudio/BlackHole#installation) · [许可及集成说明](https://github.com/ExistentialAudio/BlackHole#can-i-integrate-blackhole-into-my-app)。驱动标明 GPL-3.0。文档链接用于帮助安装，不代表取得集成、打包或再分发授权。计划集成时请按上游说明联系 Existential Audio。 |
| ESP-IDF、Espressif 组件、LVGL | 由开发者环境及 IDF 组件管理器提供 | [组件清单](firmware/main/idf_component.yml)及[版本锁](firmware/dependencies.lock)，请查阅安装后对应版本的各自许可。 |
| PyYAML | 仅本地配置工具使用 | [PyYAML](https://github.com/yaml/pyyaml) |

AOSL 主线的 `esp32` 端口与已配套验证的 `esp32-s3` 目录不同。本工程只使用匹配版本，不依赖 MyBot 应用代码、服务或密钥。
