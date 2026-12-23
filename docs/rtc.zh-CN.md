# RTC 项目、配对和 Token

[Agora Bridge](../README.zh-CN.md) · [English](rtc.md) · **简体中文**

Mac 和设备使用相同的 App ID 和频道，但必须分配**不同的 UID**。先确定频道和两端 UID，再签发 Token。两端各自只需要自己的 RTC Token。

## 选择鉴权方式

- **`token`（默认，推荐）**：在 [Agora Console](https://console.agora.io/) 创建项目，选择 **App ID + Token**。已有项目启用 App Certificate 后，仍可能允许仅凭 App ID 加入。请先升级两端，再到[项目设置](https://docs.agora.io/en/introduction/projects)中要求使用 Token。
- **`app_id_only`**：仅限明确允许免 Token 加入的隔离测试项目，两个 Token 字段必须留空。随机频道名和 UID 检查不能代替身份验证。Token 鉴权失败后，Bridge 不会改用空 Token 重试。

## 生成配对

在仓库根目录打开交互式终端。下例默认使用 `config.local.yaml`。按 [Mosaico 指南](mosaico.zh-CN.md)操作时改用 `python3 tools/setup.py --init --config mosaico.local.yaml`。已有配置不要重复运行 `--init`。

```sh
python3 tools/setup.py --init
```

1. 选择板型，填写 App ID 和鉴权方式。每块板建议使用独立的随机频道，频道名限 1–63 个 ASCII 字母、数字、点、下划线或短横线。留空可随机生成。已有 Token 时，请输入签发时使用的频道。
2. 在 Token 模式下，向导会显示频道和两个 UID。保持向导打开。UID 必须是两个不同的非零 32 位无符号整数。需要自定义 UID 时，请按[快速开始](../README.zh-CN.md)复制并编辑私有配置。手工 YAML 的 `channel: auto` 仅供免 Token 模式使用，工具会在首次运行时写回生成的频道。
3. 用以下任一方式获取 Token，按提示分别粘贴。配置对应关系为 `mac_uid → mac_token` 和 `device_uid → device_token`。

**不要把 App Certificate、REST 密钥或 Wi-Fi 密码填入配对文件或 Token 输入框。** 工具只检查 Token 格式（前缀 `006` 或 `007`，32–512 字节）。签名、身份、频道和有效期由 RTC 服务校验。

### 测试用临时 Token

1. 在 [Agora Console](https://console.agora.io/) 首页找到 App ID 对应的项目，选择 **Manage credentials → Generate Temp Token**。
2. 输入向导显示的频道名和 **Mac UID**，生成 Token，粘贴到 Mac Token 输入框。
3. 使用**同一频道**和 **Device UID** 再生成一个 Token，粘贴到设备 Token 输入框。

有效期以控制台显示为准。绑定了 UID 的 Token 不能给另一端用。明确不绑定 UID 的 Token 无法区分两端身份。详见 [Agora 临时 Token 生成指南](https://docs.agora.io/en/introduction/account)。

### 用可信服务端分别签发 Token

服务端先认证用户或设备，再根据已授权的配对确定频道和 UID。不要允许调用者任意指定频道和 UID。App Certificate 只保存在服务端。

为两个 UID 分别签发短期 AccessToken2，例如为每个 UID 各调用一次 `build_token_with_uid`。按需要授予发布权限：设备发布麦克风音频，Mac 可发布屏幕视频。只收流角色无法发流。每端只应收到自己的 Token。

- [Agora：部署 Token Server 和选择生成器](https://docs.agora.io/en/realtime-media/rtc/build/authenticate-users/deploy-token-server)
- [官方 Python 3 RtcTokenBuilder2 示例](https://github.com/AgoraIO/Tools/blob/master/DynamicKey/AgoraDynamicKey/python3/sample/RtcTokenBuilder2Sample.py)
- [ESP32-S3 的 Agora RTSA Lite API 头文件](../firmware/components/agora_rtc/include/agora_rtc_api.h)（`agora_rtc_join_channel`、`agora_rtc_renew_token`）

## 更新与切换

本版会提示 Token 即将到期，但不包含签发服务或自动续期。出现 `109`、`110` 或 `115` 时，核对项目、频道、UID、Token 和有效期。不要把真实凭据粘贴到日志或 Issue。

```sh
# 保留原来的频道、UID、板型和画面参数，只换 Token
python3 tools/setup.py --refresh
python3 tools/build.py firmware
```

如果使用的是 `mosaico.local.yaml`，请在 ESP-IDF 6.1.1 环境中**改用**以下命令：

```sh
python3 tools/setup.py --refresh --config mosaico.local.yaml
python3 tools/build.py firmware --board esp-mosaico --config mosaico.local.yaml
```

按 [ESP-Mosaico 双 OTA 指南](mosaico.zh-CN.md#写入前检查)或 [CoreS3 / AD35-S3 指南](firmware.zh-CN.md)更新应用分区，在 Mac 重新导入新的 `mac.agorapair`。只换 Mac Token 不能修复设备 Token 到期。

多个板型可分别使用 `--config cores3.local.yaml`、`--config ad35.local.yaml` 和 `--config mosaico.local.yaml`。在 `--init`、`--refresh`、`tools/build.py firmware` 中使用对应参数。相同板型的最新一次生成会覆盖该板型的本地构建输入。Mac 分别保存 CoreS3、AD35-S3 / 自定义、[ESP-Mosaico](mosaico.zh-CN.md) 配置，旧版 CoreS3 配对只读兼容。

## 需要保密的文件

| 私有文件 | 数据 |
|---|---|
| `*.local.yaml` | 两端凭据，权限 0600 |
| `build/private/<board>/mic_local.h` | 公共参数及设备端 Token |
| `build/private/<board>/mac.agorapair` | 配对参数、画面预设及 Mac Token，明文导入文件 |
| Mac 用户设置 | 保存 Keychain 引用，Mac Token 存在钥匙串，读取失败时停止 |
| `build/fw-*/` | 固件及中间文件含设备凭据，严禁发布 |

不要提交或上传这些文件、全片备份、原始串口日志或含真实凭据的截图。
