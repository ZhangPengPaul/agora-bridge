# Agora Bridge

[English](README.md) · **简体中文**

用带麦克风和屏幕的 ESP32-S3 或 ESP32-S31 远程操作 Mac 上的语音应用。按住设备底部说话，松开停发。可选把 Mac 正在操作的屏幕通过同一 RTC 频道回传。两端只需能上网，不必在同一个局域网。

```text
设备麦克风 → 声网 RTSA (G.722) → RTC → Agora Bridge → BlackHole 2ch → 语音应用
设备显示屏 ← 声网 RTSA (JPEG)  ← RTC ← Agora Bridge ← ScreenCaptureKit
```

Bridge 不识别指令、不控制桌面、不需要 ConvoAI 或大模型密钥。Skydive、Freefall 等语音应用由用户另行启动、授权和配置。音频只有设备 → Mac 方向；没有回传 Mac 的扬声器声音。**松开按键不代表停止共享屏幕。**

| 板型 | 配置值 | 屏幕 | 回传上限 | 底部按键 |
|---|---|---|---|---|
| M5Stack CoreS3 | `cores3` | 320 × 240 | 320 × 208 | 32 px |
| Wireless-Tag AD35-S3 V1.1 | `ad35-s3` | 480 × 320 | 480 × 288 | 32 px |
| [乐鑫 ESP-Mosaico](docs/mosaico.zh-CN.md)（实验性） | `esp-mosaico` | 480 × 480 | 480 × 416 | 64 px |

> **ESP-Mosaico** 请使用 [S31 专用构建与分区指南](docs/mosaico.zh-CN.md)，不要套用下文 S3 命令。此板需要 ESP-IDF 6.1.x、单独的 RISC-V SDK 和新版 Mac 应用，不在 v1.3.0 中。

**[v1.3.0 首个公开版本](CHANGELOG.zh-CN.md)** 面向自行构建的开发者。仓库提供 Mac 和设备端源码、配对工具，以及 ESP32-S3 的 RTSA 头文件和预编译库，不提供已配对固件或 Mac 安装包。

部署前请先看[第三方说明](THIRD_PARTY_NOTICES.zh-CN.md)。特别是固件构建所需的 AOSL 有额外的终端设备使用限制；请确认你的使用和分发场景获得相应授权。

## 快速开始

使用 macOS 14.2+、Xcode 命令行工具、Git、Python 3.9+ 和 [ESP-IDF 5.4.1（ESP32-S3）](https://docs.espressif.com/projects/esp-idf/zh_CN/v5.4.1/esp32s3/get-started/index.html)。激活 IDF 的 Python 环境后需要能 `import yaml`（PyYAML）。克隆仓库后，在仓库根目录执行后续命令。

```sh
git clone https://github.com/ZhangPengPaul/agora-bridge.git
cd agora-bridge
```

### 1. 安装虚拟麦克风

从 [BlackHole 官方仓库](https://github.com/ExistentialAudio/BlackHole#installation) 了解并独立安装 **BlackHole 2ch**。已使用 Homebrew 的开发者也可以运行：

```sh
brew install blackhole-2ch
```

按安装提示重启，在「音频 MIDI 设置」确认 BlackHole **2ch / 48,000 Hz**。不要将系统扬声器或提示音输出设为 BlackHole。Bridge 不附带或安装驱动。

### 2. 一份配置产生两端配对

```sh
# 将路径换成自己安装的 ESP-IDF
. "$HOME/esp/esp-idf-v5.4.1/export.sh"
python3 tools/setup_sdk.py
python3 tools/setup.py --init
```

向导创建私有 `config.local.yaml`，默认推荐 **Token**。先选板型和频道；留空生成随机频道。向导显示两端 UID 后再生成匹配的 RTC Token。Mac 和设备分别粘贴自己的 Token。**永远不要把 App Certificate、REST 凭据或 Wi-Fi 密码填入项目配置。**

- [如何从控制台取临时 Token、部署 Token Server、更新配对](docs/rtc.zh-CN.md)
- 若测试项目明确允许免 Token 入会，手动选 `app_id_only`。不得用于真实敏感屏幕、语音或无人值守环境。
- 喜欢手工配置？复制 [config.example.yaml](config.example.yaml) 为 `config.local.yaml`，先 `chmod 600 config.local.yaml` 再编辑，执行 `python3 tools/setup.py`。Token 模式必须把 `channel: auto` 改为签发时的频道。不要直接修改示例。配置、输出文件和编译产物都不可公开。

### 3. 构建和上电

```sh
python3 tools/build.py macos
python3 tools/build.py firmware
```

- 应用：`build/Agora Bridge.app`。将它复制到 `~/Applications`，不覆盖正在使用的旧版。应用本体不包含你的配对。
- 固件：`build/fw-<板型>/agora_bridge_<板型>.bin`（文件名中的短横线变下划线）。**里面有真实配对和设备 Token**，只供你自己的设备使用。
- 烧录前先读 [板型、分区核对、备份和烧录指南](docs/firmware.zh-CN.md)。不要套用其他板子的分区，不要直接擦除已有设备。
- 初次上电选择 2.4 GHz 网络，输入密码，点 **Save + join**。取得 IP 后保存，下次上电自动连接。点 **Use once** 不覆盖原网络。需要换网？启动时点 **Change Wi-Fi**，或者运行中按住屏幕顶部 3 秒重启进入配网。

### 4. 导入并连接

```sh
# 首次配置或升级时先暂停，避免复用原来的会话
open -a "$HOME/Applications/Agora Bridge.app" --args --paused
```

1. 先停止其他录音。菜单栏 → 设备与桥接设置 → **导入配对文件…**，选择 `build/private/<板型>/mac.agorapair`。导入的是 Mac 的凭据、两端 UID 和画面预设，**不要导入头文件**。确认模式后保存，点击「启动桥接」。Bridge 会将 Mac 的默认输入切换为 BlackHole 2ch。
2. 纯语音模式不申请录屏权限。选择屏幕回传时，先收起敏感窗口，并按 macOS 提示授权录屏；本地签名变化后可能需要重新授权。配对设备在线后才发画面。
3. 设备从 `WAIT MAC` 变为 `HOLD TO TALK` 后，在目标应用选择 BlackHole 2ch，开启语音（例如 Skydive 的 Session → Start Voice）。橙点表示没有读取者，绿点只代表有程序在读，不保证已识别。
4. 按住等 `ON AIR` 再说话，松开静音；最长单次 30 秒。先用「请只复述四位数字」做无副作用测试。
5. 菜单栏 → 画面来源：默认固定主屏；先核对勾选范围再选择 **智能跟屏**。跟随前台普通窗口，鼠标路过不会触发。以 60% 窗口面积和约 300 ms 稳定时间选屏，信号冲突时延长至 600 ms。仅在已允许的屏幕间切换，不重新入会。纯后台操作不保证切屏。勾选范围只用于本次运行，重新启动默认固定主屏。
6. 使用后先停止语音应用，再暂停或退出 Bridge。Bridge 会尝试恢复原输入设备；如果仍有录音程序，会提示等待。重新打开已配对的应用默认自动连接。

## 开发与验证

- [项目布局、各板型驱动及新增板型](firmware/README.zh-CN.md)
- [离线测试与真机验收](docs/testing.zh-CN.md)
- [RTC 鉴权和本地文件边界](docs/rtc.zh-CN.md)
- [第三方组件及许可](THIRD_PARTY_NOTICES.zh-CN.md)

Mac 菜单栏版和 CLI 在 `macos/`；ESP-IDF 工程在 `firmware/`；配置与构建脚本在 `tools/`。两端默认 3 fps，单路 JPEG（codec 20），等比缩小，不拼接多个屏幕。设备保持在线会继续使用 RTC 资源。

## 许可证

Copyright 2026 Agora Bridge contributors.

本项目自有代码和文档采用 [Apache License 2.0](LICENSE)。第三方组件不在此授权范围内，包括仓库内的 RTSA 头文件和静态库，以及单独获取的 RTC SDK、AOSL 和 BlackHole。具体来源和许可见[第三方说明](THIRD_PARTY_NOTICES.zh-CN.md)。
