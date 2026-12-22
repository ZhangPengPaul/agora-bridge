# 版本记录

[Agora Bridge](README.zh-CN.md) · [English](CHANGELOG.md) · **简体中文**

## v1.3.0 · 首个公开版本

用 ESP32-S3 当远程麦克风，把语音交给 Mac 上已有的语音应用，再从设备屏幕查看操作结果。无需自建语音识别或桌面控制服务。

### 支持的功能

- **Mac 菜单栏应用**：连接声网 RTC，将设备语音送入 BlackHole 2ch，显示配对设备和音频读取状态，暂停或退出时尝试恢复原输入。
- **设备固件**：支持 M5Stack CoreS3 和 Wireless-Tag AD35-S3 V1.1。按住说话、松开静音；触屏配网支持保存、临时连接和重新配网。
- **屏幕回传**：支持纯语音或语音加 JPEG 回传。可固定主屏或在用户选定的屏幕间跟随活动窗口。默认 3 fps，CoreS3 上限 320 × 208，AD35-S3 上限 480 × 288。
- **统一配对**：一份本地配置生成两端所需文件。默认使用 Token；仅限隔离测试项目显式选择免 Token 模式。

### 验证与限制

- Mac 应用和两块板的固件已从源码构建并通过离线检查。AD35-S3 与 Mac 已用临时 RTC Token 验证屏幕回传和 Skydive 语音复述。该联调没有验证两个独立 UID 的 Token 互换拒绝。
- 本版不提供 Token Server 或自动续期。更新设备 Token 后需重新构建并烧录应用，Mac 端重新导入配对。只上行设备麦克风，不回传 Mac 扬声器声音。
- **松开说话键不会停止屏幕共享**。结束后先停止语音应用，再暂停或退出 Bridge。设备配对文件、固件和网络凭据应保留在本地。
- 提供源码和指定的 RTSA 组件，不提供预配对固件、Mac 安装包或 AOSL 源码。部署前请确认第三方授权范围。

[快速开始](README.zh-CN.md) · [配对和 Token](docs/rtc.zh-CN.md) · [固件与分区](docs/firmware.zh-CN.md) · [验证方法](docs/testing.zh-CN.md) · [第三方许可](THIRD_PARTY_NOTICES.zh-CN.md)
