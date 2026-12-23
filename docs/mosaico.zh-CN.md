# ESP-Mosaico（ESP32-S31）

[Agora Bridge](../README.zh-CN.md) · [English](mosaico.md) · **简体中文**

这是实验性适配，不在 v1.3.0 的源码包中。请使用同一份源码编译 Mac 应用，以便识别新板配对。**不要套用 ESP32-S3 的刷机命令。**

## 硬件

- CO5300 QSPI AMOLED 480 × 480，CST9220 触摸，ES8311 麦克风。JPEG 预览上限 480 × 416，默认 3 fps，底部 64 像素留给按住说话。横向桌面按比例缩放后通常达不到 416 像素高。
- 启动先只读 eFuse USER_DATA 低 16 位，再选择引脚。[V1.0](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide_v1.0.html) 的 SDA/SCL 为 0/1，屏幕时钟/复位为 44/42，GPIO56 独立控制音频供电。[V1.2](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) 分别为 56/3、42/44。V1.1 按[乐鑫 BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/tree/587a20eaa284deee6db8bbdae1317638aaeecaf6)使用 V1.2 引脚。版本读取失败、为零或未知时停止初始化，不试探其他引脚，不要为绕过检查烧写 eFuse。
- I²S 使用 MCU GPIO40（编解码器 DOUT）接收 16 kHz、16 位音频，取槽位 0，功放保持关闭。USB 仅提供 CDC 日志，不提供 UAC 声卡或自动下载。测试前请取下扩展模块。

## 构建

为 `esp32s31` 单独准备 [ESP-IDF v6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1)，两块 Xtensa 板继续使用 5.4.1。以下命令均在仓库根目录运行，**不自动刷机**。

```sh
. "$HOME/esp/esp-idf-v6.1.1/export.sh"
idf.py --version
python3 tools/build.py mosaico-self-test
```

可选自检版无需账号或配对，路径为 `build/fw-esp-mosaico-self-test/agora_bridge_mosaico_self_test.bin`。观察红绿蓝色块，按住 **HOLD TO TEST MIC** 说话，按钮应变红，音量条应变化。松开停止，不发送、不保存语音。自检不验证 Wi-Fi 或 RTC。

正式桥接版请先阅读[第三方说明](../THIRD_PARTY_NOTICES.zh-CN.md)和[配对指南](rtc.zh-CN.md)。脚本只下载固定版本的 [S31 RTSA 与 AOSL](https://github.com/junlon2006/mybot-esp32s31/tree/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/components/mybot_stack)，存入 `build/mosaico-sdk`，校验合并的 SHA-256 摘要，不使用 S3 库或 MyBot 应用。已有对应仓库时，下面第一条可改用 `python3 tools/mosaico_sdk.py --local /path/to/mybot-esp32s31/components/mybot_stack`。

```sh
python3 tools/mosaico_sdk.py
# 选择 esp-mosaico。已有私有配置则跳过 --init。
python3 tools/setup.py --init --config mosaico.local.yaml
python3 tools/build.py firmware --board esp-mosaico --config mosaico.local.yaml
python3 tools/build.py macos
```

请勿公开 `build/fw-esp-mosaico/agora_bridge_esp_mosaico.bin`。在新版 Mac 应用导入 `build/private/esp-mosaico/mac.agorapair`，不要用 v1.3.0。首次保存 Mosaico 配对时，设置文件会升级到 v3 并增加独立的第三个槽位，保留 CoreS3 和 AD35-S3 / 自定义配置。旧版不能读取 v3，请先备份 Mac 设置。建议各板使用独立频道。续期用 `--refresh --config mosaico.local.yaml`，再编译设备固件并重新导入配对。

## 写入前检查

1. 核对实物、版本、ROM 端口、Flash 容量、引导、安全状态和真实布局。[MyBot 的 CDC 固件](https://github.com/junlon2006/mybot-esp32s31/blob/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/docs/esp-mosaico-v1.2.zh-CN.md)等应用需要关机后按住 BOOT 开机再松开。下载端口与应用串口不同。
2. 保留两份一致的完整 NOR 私有备份。工程参考 MyBot **双 OTA** 布局，两个槽位各 5 MiB。[参考分区表](../firmware/boards/esp-mosaico/partitions.csv)不能当成实板结果。仅在已知分区表位于 0x8000 时，将实板的 3072 字节分区表副本与编译结果比较：

```sh
python3 tools/check_layout.py esp-mosaico build/live-table.bin
# 自检版改用：
python3 tools/check_layout.py esp-mosaico build/live-table.bin --self-test
```

3. 离线检查不判断当前活动槽。必须独立核实启动选择与应用镜像。槽位不明、布局不符、启用安全启动或 Flash 加密时停止。不要使用 S3 的 factory 地址、通用 `app-flash`、全量烧录或擦除命令。保留引导、分区表、OTA 选择数据、另一应用、资源、NVS 和 eFuse。写后先读回核验再启动。
4. RTC 版使用[触屏配网](firmware.zh-CN.md#4-wi-fi-和更换网络)，不导入 MyBot 的网络凭据。检查 `WAIT MAC` → `HOLD TO TALK`、测试图显示与更新、松开停发，详见[验收清单](testing.zh-CN.md)。
