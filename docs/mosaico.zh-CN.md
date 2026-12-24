# ESP-Mosaico（ESP32-S31）

[Agora Bridge](../README.zh-CN.md) · [English](mosaico.md) · **简体中文**

轻点 ESP-Mosaico 屏幕底部开麦，再点一次静音，在设备上查看 Mac 当前操作的屏幕。首次配对时请使用同一版本的源码构建两端。Mac 从 v1.4.0 起支持 ESP-Mosaico，点击切换麦克风需要[更新设备固件](#写入前检查)，无需升级 Mac 应用。

| 验证范围 | 结果 |
|---|---|
| CoreBoard V1.2，v1.4.2 固件 | 已在真机上验证轻点开麦、再点静音，保留了原有配对和已保存的 Wi-Fi。测试使用仅 App ID 的隔离项目，常规使用建议启用 Token 鉴权。 |
| CoreBoard V1.0 和 V1.1 | 已通过引脚选择逻辑的主机测试，本版未在这两个版本的实板上验证。 |
| 固件 | 已用 ESP-IDF 6.1.1 构建 RTC 版和离线自检版。Token 模式编译通过不等于完成 Token 真机鉴权。 |

> **不要套用 ESP32-S3 的烧录命令。** 本工程面向 ESP32-S31 和特定的双 OTA 布局。[写入前请核对实板](#写入前检查)。

## 硬件

- CO5300 QSPI AMOLED 480 × 480，CST9220 触摸，ES8311 麦克风。JPEG 预览上限 480 × 416，默认 3 fps，底部 64 像素用于点击开关麦克风。横向桌面按比例缩放后通常达不到 416 像素高。
- 启动先只读 eFuse USER_DATA 低 16 位，再选择引脚。[V1.0](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide_v1.0.html) 的 SDA/SCL 为 0/1，屏幕时钟/复位为 44/42，GPIO56 独立控制音频供电。[V1.2](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) 分别为 56/3、42/44。V1.1 按[乐鑫 BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/tree/587a20eaa284deee6db8bbdae1317638aaeecaf6)使用 V1.2 引脚。版本读取失败、为零或未知时停止初始化，不试探其他引脚，不要为绕过检查烧写 eFuse。
- I²S 使用 MCU GPIO40（编解码器 DOUT）接收 16 kHz、16 位音频，取槽位 0，功放保持关闭。USB 仅提供 CDC 日志，不提供 UAC 声卡或自动下载。测试前请取下扩展模块。

## 构建

为 `esp32s31` 单独准备 [ESP-IDF v6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1)，两块 Xtensa 板继续使用 5.4.1。新开终端，在仓库根目录运行以下命令，路径按本机安装位置调整。构建命令**不自动刷机**。

```sh
. "$HOME/esp/esp-idf-v6.1.1/export.sh"
idf.py --version
python3 -c 'import yaml'
```

### 可选的离线自检

```sh
python3 tools/build.py mosaico-self-test
```

可选自检版无需账号或配对，路径为 `build/fw-esp-mosaico-self-test/agora_bridge_mosaico_self_test.bin`。观察红绿蓝色块，轻点 **TAP TO TEST MIC** 后松手说话，按钮应变红，音量条应变化。再点一次 **MIC ON - TAP TO STOP** 停止，不发送、不保存语音。自检不验证 Wi-Fi 或 RTC。

### RTC 固件与 Mac 应用

**将设备升级到 v1.4.2？** 如果原配对仍有效，请在 ESP-IDF 6.1.1 环境中使用原来的私有 YAML 文件，只运行下方的固件构建命令。跳过 `--init` 和 Mac 构建。先完成[写入前检查](#写入前检查)，再更新当前应用槽，保留 NVS 和 OTA 选择数据。

先阅读[第三方说明](../THIRD_PARTY_NOTICES.zh-CN.md)和[配对指南](rtc.zh-CN.md)。脚本下载固定版本的 [S31 RTSA Lite 1.10.1（build 1366494）与配套 AOSL](https://github.com/junlon2006/mybot-esp32s31/tree/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/components/mybot_stack)，存入 `build/mosaico-sdk`，校验合并的 SHA-256 摘要，不使用 S3 库或 MyBot 应用。已有该版本的本地副本时，下面第一条可改用 `python3 tools/mosaico_sdk.py --local /path/to/mybot-esp32s31/components/mybot_stack`。

```sh
python3 tools/mosaico_sdk.py
# 选择 esp-mosaico。已有私有配置则跳过 --init。
python3 tools/setup.py --init --config mosaico.local.yaml
python3 tools/build.py firmware --board esp-mosaico --config mosaico.local.yaml
python3 tools/build.py macos
```

向导会在要求输入 Token 前显示频道和两端 UID。建议各板使用独立频道。请勿公开 `mosaico.local.yaml`、`build/fw-esp-mosaico/agora_bridge_esp_mosaico.bin` 和 `build/private/esp-mosaico/mac.agorapair`。[Token 续期](rtc.zh-CN.md#更新与切换)时须重新构建并更新设备固件，再导入新的 Mac 配对文件。

## 升级 Mac 应用

已有 v1.4.1 Mac 应用的用户可跳过此步骤。如需更新菜单提示，在 v1.4.2 源码目录运行 `python3 tools/build.py macos`，完成下面的第 1、2 步。有效配对无需重新导入，选中原配置后启动桥接即可。本地重新构建后，macOS 可能要求重新授予录屏权限。

1. 退出旧版。如果存在 `~/Library/Application Support/Agora Bridge/settings.conf`，请先备份，同时保留原有的私有配对文件。设置文件只保存钥匙串引用，不是 Token 本身的备份。
2. 将 `build/Agora Bridge.app` 移到 `~/Applications`。需要回滚时可将旧应用压缩为 ZIP 保留，避免误开旧版。以暂停模式启动：

```sh
open -a "$HOME/Applications/Agora Bridge.app" --args --paused
```

3. 打开「设备与桥接设置…」→「导入配对文件…」，选择 `build/private/esp-mosaico/mac.agorapair`，确认已选 **ESP-Mosaico** 再保存。若设备菜单里没有此项，先确认打开的是新版 **1.4.2（build 9）**，不必先改凭据或文件权限。
4. 首次保存 Mosaico 配对时，设置文件会升级到 **v3**，保留 CoreS3、AD35-S3 / 自定义配对和未变更的钥匙串引用。**v1.3.0 不支持 v3**。降级时请先退出 Bridge，再同时恢复旧版应用和旧设置。只保存 S3 配对时仍使用 v2 格式。

## 写入前检查

1. 核对实物、版本、ROM 端口、Flash 容量、引导、安全状态和真实布局。[MyBot 的 CDC 固件](https://github.com/junlon2006/mybot-esp32s31/blob/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/docs/esp-mosaico-v1.2.zh-CN.md)等应用需要关机后按住 BOOT 开机再松开。下载端口与应用串口不同。
2. 保留两份一致的完整 NOR 私有备份。工程参考 MyBot **双 OTA** 布局，两个槽位各 5 MiB。[参考分区表](../firmware/boards/esp-mosaico/partitions.csv)不能当成实板结果。仅在已知分区表位于 0x8000 时，将实板的 3072 字节分区表副本与编译结果比较：

```sh
python3 tools/check_layout.py esp-mosaico build/live-table.bin
# 自检版改用：
python3 tools/check_layout.py esp-mosaico build/live-table.bin --self-test
```

3. 离线检查不判断当前活动槽。必须独立核实启动选择与应用镜像。槽位不明、布局不符、启用安全启动或 Flash 加密时停止。不要使用 S3 的 factory 地址、通用 `app-flash`、全量烧录或擦除命令。保留引导、分区表、OTA 选择数据、另一应用、资源、NVS 和 eFuse。写后先读回核验再启动。

## 首次连接

RTC 版使用[触屏配网](firmware.zh-CN.md#4-wi-fi-和更换网络)，不导入 MyBot 的网络凭据。看到 `WAIT MAC` 后，收起敏感内容并启动桥接。设备显示 `TAP TO TALK` 时，在语音应用中开启监听。轻点底部按钮，等显示 `ON AIR - TAP TO STOP` 再说话。再点一次静音，**画面会继续回传，直到暂停或退出 Bridge**。详见[验收清单](testing.zh-CN.md)。
