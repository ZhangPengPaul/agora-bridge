# 版本记录

[Agora Bridge](README.zh-CN.md) · [English](CHANGELOG.md) · **简体中文**

## v1.4.2 · 轻点开麦，再点静音

**这次需要更新设备固件。** 可沿用 v1.4.1 的 Mac 应用和有效配对。只升级 Mac 应用不会改变按钮的操作方式。

轻点绿色的 `TAP TO TALK`，等按钮变红并显示 `ON AIR - TAP TO STOP` 后即可连续说话。**松手不再静音，也没有 30 秒上限。** 再点一次关麦，确认按钮恢复绿色。

- 设备开机默认静音。断线或界面心跳超时 1 秒会自动关麦，重连后不会自动开麦。
- 静音不影响屏幕回传。要停止共享，请暂停或退出 Bridge。
- Mac v1.4.2（build 9）更新了菜单提示。ESP-Mosaico 离线麦克风自检也改为轻点开启、再点停止。

**升级方法：** 使用原有私有配置重新构建，核对后只更新设备应用分区。请按板型参考 [ESP-Mosaico 双 OTA 指南](docs/mosaico.zh-CN.md) 或 [CoreS3 / AD35-S3 指南](docs/firmware.zh-CN.md)。本次提供源码及指定的 RTSA 组件，不提供 Mac 安装包或已配对固件。

**验证范围：** ESP-Mosaico CoreBoard V1.2 已真机验证点击开关麦克风。CoreS3 和 AD35-S3 本次仅做编译和离线测试。[验收清单](docs/testing.zh-CN.md)

## v1.4.1 · 全球版 SDK 与 Agora 品牌统一

**从 v1.4.0 升级？** 只需运行 `python3 tools/build.py macos` 重新构建 Mac 应用。已有配对仍有效时可直接沿用。CoreS3、AD35-S3 和 ESP-Mosaico 均无需为本次更新重新刷机。

- **Mac 1.4.1（build 8）**：菜单统一显示 **Agora RTC**。RTC SDK 版本仍为 4.7.0，改用 Agora 全球版下载源。
- **构建**：首次从 `download.agora.io` 下载[锁定版本的 7 个组件](macos/sdk.json)，校验 SHA-256 后单独缓存到 `build/rtc/agora/`。无需清理旧缓存。
- **配对**：向导和中英文指南统一使用 [Agora Console](https://console.agora.io/)。如果 Token 绑定了 UID，请在同一频道下为两个 UID 分别签发 Token。续期仍需手动操作。

本次发布提供源码及指定的 ESP32-S3 RTSA 组件，不包含 Mac 安装包或已配对固件。验证覆盖 Mac 构建、签名与离线测试，未重新进行 RTC 真机联调。

[快速开始](README.zh-CN.md) · [配对和 Token](docs/rtc.zh-CN.md) · [第三方说明](THIRD_PARTY_NOTICES.zh-CN.md)

## v1.4.0 · 新增 ESP-Mosaico 支持

ESP-Mosaico 成为继 CoreS3 和 AD35-S3 之后的第三款设备。Mac 端可切换已保存的配对，不必重新填写凭据。

### 新增功能

- **ESP32-S31 固件**：480 × 480 触屏底部保留 64 像素用于按住说话，其余 480 × 416 区域等比显示桌面，默认 3 fps。使用 ES8311 麦克风，支持保存 Wi-Fi 或仅本次连接。
- **离线硬件自检**：运行 `python3 tools/build.py mosaico-self-test` 构建色块、触摸和麦克风电平测试固件。运行自检无需 RTC 账号、配对或联网。
- **Mac 1.4.0（build 7）**：增加独立的 ESP-Mosaico 配对项，保留 CoreS3、AD35-S3 / 自定义配对及原有的钥匙串引用。同一时间只使用一份配对。

### 升级与验证

- 首次保存 Mosaico 配对前请备份设置。保存后设置文件升级到 **v3**，v1.3.0 无法读取。请使用 Mac 1.4.0 导入 `build/private/esp-mosaico/mac.agorapair`。
- ESP-Mosaico 使用 ESP-IDF 6.1.1，单独下载 RISC-V 版 RTSA 和配套 AOSL。两块 ESP32-S3 继续使用 ESP-IDF 5.4.1。双 OTA 布局的 Mosaico **不能套用 S3 刷机命令**。
- CoreBoard V1.2 已在仅 App ID 的隔离测试项目中完成真机联调。V1.0、V1.1 仅验证了引脚选择逻辑。三款 RTC 固件、离线自检版和 Mac 应用均已从源码构建。Token 仍需手动续期。

[快速开始](README.zh-CN.md) · [ESP-Mosaico 指南](docs/mosaico.zh-CN.md) · [RTC 配对](docs/rtc.zh-CN.md) · [第三方说明](THIRD_PARTY_NOTICES.zh-CN.md)

## v1.3.0 · 首个公开版本

用 ESP32-S3 当远程麦克风，把语音交给 Mac 上已有的语音应用，再从设备屏幕查看操作结果。无需自建语音识别或桌面控制服务。

### 支持的功能

- **Mac 菜单栏应用**：连接 Agora RTC，将设备语音送入 BlackHole 2ch，显示配对设备和音频读取状态，暂停或退出时尝试恢复原输入。
- **设备固件**：支持 M5Stack CoreS3 和 Wireless-Tag AD35-S3 V1.1。按住说话、松开静音；触屏配网支持保存、临时连接和重新配网。
- **屏幕回传**：支持纯语音或语音加 JPEG 回传。可固定主屏或在用户选定的屏幕间跟随活动窗口。默认 3 fps，CoreS3 上限 320 × 208，AD35-S3 上限 480 × 288。
- **统一配对**：一份本地配置生成两端所需文件。默认使用 Token；仅限隔离测试项目显式选择免 Token 模式。

### 验证与限制

- Mac 应用和两块板的固件已从源码构建并通过离线检查。AD35-S3 与 Mac 已用临时 RTC Token 验证屏幕回传和 Skydive 语音复述。该联调没有验证两个独立 UID 的 Token 互换拒绝。
- 本版不提供 Token Server 或自动续期。更新设备 Token 后需重新构建并烧录应用，Mac 端重新导入配对。只上行设备麦克风，不回传 Mac 扬声器声音。
- **松开说话键不会停止屏幕共享**。结束后先停止语音应用，再暂停或退出 Bridge。设备配对文件、固件和网络凭据应保留在本地。
- 提供源码和指定的 RTSA 组件，不提供预配对固件、Mac 安装包或 AOSL 源码。部署前请确认第三方授权范围。

[快速开始](README.zh-CN.md) · [配对和 Token](docs/rtc.zh-CN.md) · [固件与分区](docs/firmware.zh-CN.md) · [验证方法](docs/testing.zh-CN.md) · [第三方许可](THIRD_PARTY_NOTICES.zh-CN.md)
