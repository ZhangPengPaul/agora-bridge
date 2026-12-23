# RTC 项目、配对和 Token

[Agora Bridge](../README.zh-CN.md) · [English](rtc.md) · **简体中文**

- **token（推荐，默认）**：在[声网控制台](https://console.shengwang.cn/)建立安全模式项目。启用证书与禁用「仅 App ID 加入」并不相同。迁移旧项目应先完成两端升级，再[调整项目鉴权](https://docs.shengwang.cn/introduction/user-guides/manage-authentication)。
- **app_id_only**：仅限明确允许免 Token 加入的隔离测试项目，要求两个 Token 字段为空。随机频道名和 UID 检查不能代替身份验证。鉴权失败不回退到空 Token。

## 如何生成 Token

在仓库根目录打开交互式终端。下例默认使用 `config.local.yaml`。按 [Mosaico 指南](mosaico.zh-CN.md)操作时改用 `python3 tools/setup.py --init --config mosaico.local.yaml`。已有配置不要重复运行 `--init`。

```sh
python3 tools/setup.py --init
```

1. 先确定频道和两端 UID。两端同 App ID、同频道，UID 为两个不同的非零 uint32。频道仅支持 1–63 个 ASCII 字母、数字、点、下划线、短横线。每块板建议单独的随机频道。已有 Token 时必须输入签发时的频道，不能再生成新频道。手工 YAML 的 `channel: auto` 仅供免 Token 模式，首次运行写回已生成的频道。需要自定义 UID 时，请按[快速开始](../README.zh-CN.md)创建私有配置。
2. 体验：按[声网开通服务指南](https://docs.shengwang.cn/realtime-media/rtc/build/setup-and-access/enable-service)，在总览 → 临时 Token 生成器 → 添加产品 → RTC，输入相同频道。该流程的临时 Token 有效期为 24 小时。使用 [Agora 国际控制台](https://docs.agora.io/en/introduction/account)时，在项目的 **Manage credentials → Generate Temp Token** 中操作。如果要求输入 RTC UID，请在同一频道下为两个 UID 分别生成 Token。以控制台显示的有效期为准。只有确认不绑定 UID 的测试 Token 才可以在两端重复输入，该方式不能区分两端身份。
3. 推荐：在可信服务端为两个 UID 分别签发 AccessToken2。服务端先认证用户或设备，根据已授权的配对选择频道和 UID。按 Mac UID 和 Device UID 各调用一次官方生成器（如 `build_token_with_uid`），设置相符的权限和有限有效期。只把各自的短期 Token 交给对应端。两端均可能发流，别把需要发流的客户端配置成只收流。不要对外暴露允许任意人指定 UID 和频道的签发接口。
   - [声网：使用 Token 鉴权及各语言示例](https://docs.shengwang.cn/realtime-media/rtc/build/setup-and-access/token-authentication)
   - [Agora：如何部署 Token Server](https://docs.agora.io/en/realtime-media/rtc/build/authenticate-users/deploy-token-server)
   - [官方 Python3 RtcTokenBuilder2 示例](https://github.com/AgoraIO/Tools/blob/master/DynamicKey/AgoraDynamicKey/python3/sample/RtcTokenBuilder2Sample.py)
   - [RTSA Lite 入会和续期接口](https://docs.shengwang.cn/api-reference/rtsa/c/agora-rtc-api-8h)
4. `mac_uid → mac_token`、`device_uid → device_token`。只填 RTC Token，绝不把 App Certificate、REST 密钥写入任一客户端。工具只验证格式（006/007、32–512 字节）；身份、频道、签名和有效期由服务端校验。
5. 本版是开发示例，没有部署签发服务或自动续期。接近过期会有提示。出现 109 / 110 / 115 时，核对项目、频道、UID、Token 和过期时间，不要把真实凭据粘贴到日志或 Issue。

## 更新与切换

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

| 私有文件 | 数据 |
|---|---|
| `*.local.yaml` | 两端凭据，权限 0600 |
| `build/private/<board>/mic_local.h` | 公共参数及设备端 Token |
| `build/private/<board>/mac.agorapair` | 配对参数、画面预设及 Mac Token，明文导入文件 |
| Mac 用户设置 | 保存 Keychain 引用，Mac Token 存在钥匙串，读取失败时停止 |
| `build/fw-*/` | 固件及中间文件含设备凭据，严禁发布 |

不要提交或上传这些文件、全片备份、原始串口日志或含真实凭据的截图。
