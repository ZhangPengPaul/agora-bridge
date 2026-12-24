# 从源码构建 ESP32-S3 固件

[Agora Bridge](../README.zh-CN.md) · [English](firmware.md) · **简体中文**

> ESP32-S31 请改用 [ESP-Mosaico 指南](mosaico.zh-CN.md)。以下步骤只适用于 ESP32-S3。

## 1. 准备依赖

使用 [ESP-IDF 5.4.1](https://docs.espressif.com/projects/esp-idf/zh_CN/v5.4.1/esp32s3/get-started/index.html)，目标为 esp32s3，安装 Git 和 Python 3.9+。从根目录执行：

```sh
. "$HOME/esp/esp-idf-v5.4.1/export.sh"  # 改成你的 ESP-IDF 路径
idf.py --version
python3 -c 'import yaml'               # 如缺失，安装 PyYAML
python3 tools/setup_sdk.py
```

RTSA Lite 1.10.1 build 1270872 的头文件和静态库已包含在 `firmware/components/agora_rtc`。AOSL 有单独条款，详见[第三方说明](../THIRD_PARTY_NOTICES.zh-CN.md)。脚本只取配套源文件，核对提交、目录对象和内容 SHA-256；不构建上游应用。缓存位于 `build/aosl-source`，没有安装到系统目录。

如网络受限，可从[匹配的源目录](https://github.com/junlon2006/mybot-esp32/tree/a5f5393b664125579a202e0d567a240fc0288dfd/components/mybot_stack/aosl) 拿到完整未修改的副本，保留其 LICENSE，然后执行：

```sh
python3 tools/setup_sdk.py --local /path/to/mybot-esp32/components/mybot_stack/aosl
```

脚本会拒绝不匹配的内容。不能把其他版本 RTSA 头文件和库拼在一起。ESP-IDF Component Manager 根据 `firmware/main/idf_component.yml` 和 `firmware/dependencies.lock` 准备 BSP、LCD、触摸、音频、LVGL 和 JPEG 依赖。首次构建需联网或事先准备缓存。

## 2. 分板配置和构建

**升级到 v1.4.2：** 沿用该板的私有 YAML 文件，跳过 `--init`。完成第 3 节检查后只更新应用分区，保留 NVS 中的 Wi-Fi 配置。连接 Mac 后，新固件显示 `TAP TO TALK`，不再显示 `HOLD TO TALK`。开麦后松手不会停发，请再点一次静音。

如果已按主页生成 `config.local.yaml`，只需 `python3 tools/build.py firmware`。若要维护两块板，可以分开操作：

```sh
python3 tools/setup.py --init --config cores3.local.yaml      # 选择 cores3
python3 tools/build.py firmware --board cores3 --config cores3.local.yaml

python3 tools/setup.py --init --config ad35.local.yaml        # 选择 ad35-s3
python3 tools/build.py firmware --board ad35-s3 --config ad35.local.yaml
```

`--board` 是防止选错板的可选检查，不会覆盖 YAML。不要复用另一块板的 sdkconfig 或构建目录。生成的 `mac.agorapair` 对应同板型最近一次配置。开发者只应在自己的设备上使用本地配对镜像；不要上传 `build/`、SDK 缓存、NVS、全片备份或日志。

| 板型 | 工程预设 | 应用镜像 | 单个 factory 上限 |
|---|---|---|---|
| CoreS3 | 16 MiB Flash，Quad PSRAM | `build/fw-cores3/agora_bridge_cores3.bin` | 8 MiB |
| AD35-S3 V1.1 | 16 MiB Flash，Octal PSRAM | `build/fw-ad35-s3/agora_bridge_ad35_s3.bin` | 1500 KiB |

## 3. 先确认设备，再决定如何写入

**工具不会自动刷机。** 预设是项目支持的两种特定分区布局，不代表所有出厂设备。操作前按[分区表说明](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-guides/partition-tables.html)和 [esptool 4.x 文档](https://docs.espressif.com/projects/esptool/en/release-v4/esp32s3/esptool/basic-commands.html)确认板型、Flash 容量、安全启动、加密、分区表偏移及引导方式。不要跳过硬件检查或强制刷写。

**全新空白开发板**：只有确认空白、允许初始化且硬件和预设完全一致时，才可用与构建相同的参数执行 ESP-IDF 的 `flash` 目标，写入引导、分区表和应用。以下命令不用于已有固件的设备。

```sh
# 仅限已确认的空白板；board 和 port 替换成对应值
board=cores3
port=/dev/cu.YOUR_PORT
idf.py -C firmware -B "$PWD/build/fw-$board" -DBRIDGE_BOARD="$board" -p "$port" flash
```

**已有系统的开发板**：不要运行全片 flash / erase。保留原始固件及分区表，私下做两次完整备份并核对一致。对已经确认是默认分区表偏移 0x8000、无加密且只有一个 factory 槽的设备，可进一步检查：

```sh
umask 077
board=ad35-s3
port=/dev/cu.YOUR_PORT
python -m esptool --chip esp32s3 --port "$port" read_flash 0x8000 0xc00 build/live-table.bin
python3 tools/check_layout.py "$board" build/live-table.bin
```

若不匹配，请停止。此只读检查仅核对表和镜像占用，不会识别设备、备份或验证引导。对已完成独立检查、可以覆盖的相同 factory 应用槽，用相同 board、port 和新构建目录更新 **app 分区**，例如：

```sh
idf.py -C firmware -B "$PWD/build/fw-$board" -DBRIDGE_BOARD="$board" -p "$port" app-flash
```

更新后读回应用单独比较，并核对 NVS、分区表和其它非目标区域未变。切勿将示例用于未知板、不同启动槽或不同布局的 Flash。只有应用镜像并不能启动一块空白板。

## 4. Wi-Fi 和更换网络

- 两块板共用触屏键盘。使用 2.4 GHz WPA2/WPA3 个人热点，当前键盘面向英文字符，SSID 1–32 字节，密码 8–63 字节。
- **Save + join**：先在 RAM 尝试连接，成功取得 IP 后才写入一套网络配置。键盘的完成键也走保存流程。**Use once** 只供本次连接，不覆盖既有网络。输入错误或约 20 秒没拿到 IP，回到配网页。
- 已保存网络时开机等待 5 秒，可点 **Change Wi-Fi**。运行中按住屏幕顶部 44 像素区域 3 秒，会重启并直接进入配网，中断当前语音和画面。不想更换时松手取消长按。若新网络失败，重启仍可使用上次保存的配置。
- 优先使用已有 `bridge_cfg` NVS 分区；没有时使用标准 `nvs` 分区，始终只写 `agora_bridge/profile`。CoreS3 仅在自己的配置不存在时兼容读取旧 `desk_wifi/profile`，不写旧键。没有可用的存储就只显示临时连接；写入失败会提示未保存。不会自动擦除或重建分区。
- 当前预设未启用 [NVS 加密](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/storage/nvs_encryption.html)。有物理访问权限的人可能读取网络凭据。敏感网络请使用临时模式；部署前单独设计存储保护。

硬件细节、调试开关和扩展板型见[设备端开发指南](../firmware/README.zh-CN.md)。
