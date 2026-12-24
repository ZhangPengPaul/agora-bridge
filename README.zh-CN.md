# Agora Bridge

[English](README.md) · **简体中文**

用带麦克风和屏幕的 ESP32-S3 或 ESP32-S31 远程操作 Mac 上的语音应用。轻点底部按钮开始说话，再点一次静音。可选把 Mac 正在操作的屏幕通过同一 RTC 频道回传。两端只需能上网，不必在同一个局域网。

## 演示

**我给 AI 做了一个对讲机。**

我对着 ESP-Mosaico 说话，让 Skydive 修改 Mac 上的 PPT。Agora RTC 把我的语音传到 Mac，再把桌面画面传回小屏。

*48.5 秒 · 中英文字幕 · 打开播放器声音即可听到中文指令。*

https://github.com/user-attachments/assets/fb989baf-5f05-40fc-9f8f-74d0760477be

## 工作原理

```text
设备麦克风 → Agora RTSA (G.722) → RTC → Agora Bridge → BlackHole 2ch → 语音应用
设备显示屏 ← Agora RTSA (JPEG)  ← RTC ← Agora Bridge ← ScreenCaptureKit
```

Bridge 不识别指令、不控制桌面、不需要 ConvoAI 或大模型密钥。Skydive、Freefall 等语音应用由用户另行启动、授权和配置。音频只有设备 → Mac 方向；没有回传 Mac 的扬声器声音。

> **松手后仍在开麦，没有 30 秒上限。** 再点红色按钮才会静音。要停止屏幕回传，请暂停或退出 Bridge。

**[v1.4.2 更新](CHANGELOG.zh-CN.md)**：轻点绿色的 `TAP TO TALK` 开麦，再点红色的 `ON AIR - TAP TO STOP` 静音。如果仍显示 `HOLD TO TALK`，设备运行的还是旧固件。

**从 v1.4.1 升级？** 可沿用现有 Mac 应用和有效配对。使用原来的私有 YAML 文件重新构建固件，核对后只更新应用分区。详见 [ESP-Mosaico](docs/mosaico.zh-CN.md) 或 [CoreS3 / AD35-S3](docs/firmware.zh-CN.md) 指南。只升级 Mac 应用不会改变按钮的操作方式。

| 板型 | 配置值 | 芯片 / 已验证的 ESP-IDF | 屏幕 | 回传上限 | 底部按键 |
|---|---|---|---|---|---|
| [乐鑫 ESP-Mosaico](docs/mosaico.zh-CN.md) | `esp-mosaico` | ESP32-S31 / 6.1.1 | 480 × 480 | 480 × 416 | 64 px |
| [M5Stack CoreS3](docs/firmware.zh-CN.md) | `cores3` | ESP32-S3 / 5.4.1 | 320 × 240 | 320 × 208 | 32 px |
| [Wireless-Tag AD35-S3 V1.1](docs/firmware.zh-CN.md) | `ad35-s3` | ESP32-S3 / 5.4.1 | 480 × 320 | 480 × 288 | 32 px |

Mac 应用和固件均需自行构建，不提供 Mac 安装包或已配对固件。仓库内附 ESP32-S3 的 RTSA 头文件和预编译库；ESP32-S31 单独下载对应的 RISC-V SDK。

部署前请先看[第三方说明](THIRD_PARTY_NOTICES.zh-CN.md)。特别是固件构建所需的 AOSL 有额外的终端设备使用限制；请确认你的使用和分发场景获得相应授权。

## 快速开始

使用 macOS 14.2+、Xcode 命令行工具、Git，并在对应 ESP-IDF 的 Python 环境中安装 PyYAML。两端均需联网。克隆仓库后在仓库根目录执行命令，按板型**二选一**，不要混用 S3 和 S31 工具链。

```sh
git clone --branch v1.4.2 https://github.com/ZhangPengPaul/agora-bridge.git
cd agora-bridge
```

### 1. 安装虚拟麦克风

从 [BlackHole 官方仓库](https://github.com/ExistentialAudio/BlackHole#installation) 了解并独立安装 **BlackHole 2ch**。已使用 Homebrew 的开发者也可以运行：

```sh
brew install blackhole-2ch
```

按安装提示重启，在「音频 MIDI 设置」确认 BlackHole **2ch / 48,000 Hz**。不要将系统扬声器或提示音输出设为 BlackHole。Bridge 不附带或安装驱动。

### 2. 选择板型并生成配对

从 [Agora Console](https://console.agora.io/) 复制项目的 App ID。**先确定频道，再生成 Token**。已有 Token 时，频道和 UID 必须与签发时一致。请把 ESP-IDF 路径换成本机安装路径。

**ESP-Mosaico（ESP32-S31）**：[ESP-IDF 6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1)，向导中选择 `esp-mosaico`。

```sh
. "$HOME/esp/esp-idf-v6.1.1/export.sh"
python3 tools/mosaico_sdk.py
python3 tools/setup.py --init --config mosaico.local.yaml
```

**CoreS3 或 AD35-S3（ESP32-S3）**：[ESP-IDF 5.4.1](https://docs.espressif.com/projects/esp-idf/zh_CN/v5.4.1/esp32s3/get-started/index.html)，向导中选择 `cores3` 或 `ad35-s3`。

```sh
. "$HOME/esp/esp-idf-v5.4.1/export.sh"
python3 tools/setup_sdk.py
python3 tools/setup.py --init
```

向导创建私有 YAML 文件，已有配置就跳过 `--init`。选好板型、输入 App ID，保留推荐的 `token` 模式。输入频道或留空生成随机频道，向导显示频道和两端 UID 后再生成匹配的 RTC Token。Mac 和设备分别粘贴各自的 Token。**永远不要把 App Certificate、REST 凭据或 Wi-Fi 密码填入项目配置。**

- [如何从控制台取临时 Token、部署 Token Server、更新配对](docs/rtc.zh-CN.md)
- 若测试项目明确允许免 Token 入会，手动选 `app_id_only`。不得用于真实敏感屏幕、语音或无人值守环境。
- 手工配置：复制 [config.example.yaml](config.example.yaml) 为 `mosaico.local.yaml` 或 `config.local.yaml`，先将副本权限设为 `0600`，再编辑 `device.board` 等字段。Token 模式必须把 `channel: auto` 改为签发时的频道。构建固件时会自动生成配对文件。不要直接修改示例，私有配置和构建产物都不可公开。

### 3. 构建 Mac 应用及对应板型的固件

首次构建 Mac 应用时，脚本会从 `download.agora.io` 下载 [Agora SDK 组件](macos/sdk.json)，校验 SHA-256 后缓存到 `build/rtc/agora/`。如果之前构建过旧版，无需清理旧缓存。

```sh
python3 tools/build.py macos
```

**ESP-Mosaico：**

```sh
python3 tools/build.py firmware --board esp-mosaico --config mosaico.local.yaml
```

**CoreS3 或 AD35-S3：**

```sh
python3 tools/build.py firmware
```

- 应用：先退出旧版，再将 `build/Agora Bridge.app` 移到 `~/Applications`，避免留下多个可启动副本。应用本体不含配对凭据。**从 v1.3.0 升级时**，请在首次保存 Mosaico 配对前备份设置，详见 [Mac 升级说明](docs/mosaico.zh-CN.md#升级-mac-应用)。
- 固件：`build/fw-<板型>/agora_bridge_<板型>.bin`（文件名中的短横线变下划线）。**里面有真实配对和设备 Token**，只供你自己的设备使用。
- 构建不自动刷机。先核对硬件并备份，再按板型阅读 [ESP-Mosaico 双 OTA 指南](docs/mosaico.zh-CN.md#写入前检查)或 [CoreS3 / AD35-S3 刷机指南](docs/firmware.zh-CN.md)。不要套用其他板子的分区，不要直接擦除已有设备。
- 初次上电选择 2.4 GHz 网络，输入密码，点 **Save + join**。取得 IP 后保存，下次上电自动连接。点 **Use once** 不覆盖原网络。需要换网？启动时点 **Change Wi-Fi**，或者运行中按住屏幕顶部 3 秒重启进入配网。

### 4. 导入并连接

```sh
# 首次配置或升级时先暂停，避免复用原来的会话
open -a "$HOME/Applications/Agora Bridge.app" --args --paused
```

1. 先停止其他录音。菜单栏 → 设备与桥接设置 → **导入配对文件…**，选择 `build/private/<板型>/mac.agorapair`。导入的是 Mac 的凭据、两端 UID 和画面预设，**不要导入头文件**。确认模式后保存，点击「启动桥接」。Bridge 会将 Mac 的默认输入切换为 BlackHole 2ch。
2. 纯语音模式不申请录屏权限。选择屏幕回传时，先收起敏感窗口，并按 macOS 提示授权录屏；本地签名变化后可能需要重新授权。配对设备在线后才发画面。
3. 确认菜单中 **Agora RTC** 显示「已连接」。设备从 `WAIT MAC` 变为 `TAP TO TALK` 后，在目标应用选择 BlackHole 2ch，开启语音（例如 Skydive 的 Session → Start Voice）。橙点表示没有读取者，绿点只代表有程序在读，不保证已识别。
4. 轻点绿色按钮后松手，等红色按钮显示 `ON AIR - TAP TO STOP` 再说话。先用「请只复述四位数字」测试，说完再点红色按钮，确认恢复绿色。没有 30 秒上限。开机默认静音，断线重连后需重新点击开麦。
5. 菜单栏 → 画面来源：默认固定主屏；先核对勾选范围再选择 **智能跟屏**。跟随前台普通窗口，鼠标路过不会触发。以 60% 窗口面积和约 300 ms 稳定时间选屏，信号冲突时延长至 600 ms。仅在已允许的屏幕间切换，不重新入会。纯后台操作不保证切屏。勾选范围只用于本次运行，重新启动默认固定主屏。
6. 使用后先停止语音应用，再暂停或退出 Bridge。Bridge 会尝试恢复原输入设备；如果仍有录音程序，会提示等待。重新打开已配对的应用默认自动连接。

## 开发与验证

- [ESP-Mosaico：自检、RTC 构建、分区核对与 Mac 升级](docs/mosaico.zh-CN.md)
- [CoreS3 和 AD35-S3：构建、备份、烧录与重新配网](docs/firmware.zh-CN.md)
- [项目布局、各板型驱动及新增板型](firmware/README.zh-CN.md)
- [离线测试与真机验收](docs/testing.zh-CN.md)
- [RTC 鉴权和本地文件边界](docs/rtc.zh-CN.md)
- [第三方组件及许可](THIRD_PARTY_NOTICES.zh-CN.md)

Mac 菜单栏版和 CLI 在 `macos/`；ESP-IDF 工程在 `firmware/`；配置与构建脚本在 `tools/`。两端默认 3 fps，单路 JPEG（codec 20），等比缩小，不拼接多个屏幕。设备保持在线会继续使用 RTC 资源。

## 许可证

Copyright 2026 Agora Bridge contributors.

本项目自有代码和文档采用 [Apache License 2.0](LICENSE)。第三方组件不在此授权范围内，包括仓库内的 RTSA 头文件和静态库，以及单独获取的 RTC SDK、AOSL 和 BlackHole。具体来源和许可见[第三方说明](THIRD_PARTY_NOTICES.zh-CN.md)。
