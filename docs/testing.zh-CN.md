# 验证清单

[Agora Bridge](../README.zh-CN.md) · [English](testing.md) · **简体中文**

在仓库根目录，激活 ESP-IDF 的 Python 环境。所有测试只用合成凭据或本机构建物；不要把带凭据的二进制、配对文件及构建输出作为 CI 公开产物。

## 离线回归

```sh
sh tests/run.sh
python3 tools/build.py macos --with-tests
python3 -B tests/bundle_test.py
sh tests/test_display.sh
# 完成两块 S3 的配对与构建后（同时检查已构建的 S31 镜像）：
python3 -B tests/firmware_images.py
```

- `tests/run.sh`：Agora 品牌、控制台和 Token 文档链接、macOS SDK 下载地址及校验值格式、YAML 和生成文件、模拟钥匙串、NVS 驱动替身、三板预览边界、音频、点击开关麦克风和界面超时保护、错误 UID 和断连行为。
- `tests/bundle_test.py`：在临时用户目录中验证应用安装、签名、依赖完整性和配对文件隔离。
- `tests/test_display.sh`：AppKit 离屏菜单、跨屏选屏、旧帧隔离、模拟音频。需要能访问本机 WindowServer 的会话，不采集桌面。
- `tests/firmware_images.py`：检查目标板、配对隔离、分区容量、Wi-Fi 组件、LVGL 键盘及 PSRAM 类型，不打印凭据。
- `tests/test_screen_rtc.py` 是旧的 Mac 双进程 **联网、可计费** 彩色测试图工具，不属于离线回归。只支持独立的免 Token 测试项目，不要传 Token 模式文件。不会代替 Mac 与真板端到端试验。

## 需要设备和测试项目的验收

请使用测试项目，先完成 [ESP-Mosaico](mosaico.zh-CN.md#写入前检查)或 [CoreS3 / AD35-S3](firmware.zh-CN.md) 的写入前检查。下文是验收清单，不表示每款板都已通过每项测试。

**v1.4.0** 的 Mosaico 真机联调使用 CoreBoard V1.2 和仅 App ID 模式。V1.0 和 V1.1 只验证了引脚选择逻辑。复测时先核对当前 OTA 槽，不要写入另一槽，再检查触摸方向和麦克风电平。画面更新期间再次点击也应停发语音。在 Mac 端切换三种已保存的配对，修改一份后确认另外两份不变。

1. 在干净的 CoreS3 和 AD35-S3 分别测试。记录原分区与固件备份位置；遵守[写入前检查](firmware.zh-CN.md)。配网表单在两种分辨率都应可用，密码不可见、无串口回显。
2. 网络 A 选择 Save + join 后断电再上电，确认 5 秒后自动连接。点击 Change Wi-Fi，尝试错误密码，约 20 秒后回到表单；重新启动还应能使用 A。
3. 网络 B 选择 Use once，重新上电仍连 A；屏幕顶部按住 3 秒，进入配网并将 B 保存。重新上电自动连接 B，断网时麦克风关闭。确认原厂网络键未被覆盖。
4. 开启证书的项目：签发同频道、不同 UID 的两端 Token；错误 Token、过期 Token、错频道和交换 UID 均不能获取有效会话。按文档手工刷新并验证恢复。仅在允许免 Token 的隔离项目验证另一种模式。
5. Mac 导入后保存、退出并再打开，验证钥匙串读取和板型选择。纯语音模式不采集屏幕。语音 + 屏幕时，板端应从 WAIT MAC 进入 TAP TO TALK，串口出现 JPEG displayed 且 rejected 不增长。
6. 先收好两屏敏感内容，勾选允许共享的屏幕后打开智能跟屏。让前台窗口内屏 → 外屏 → 内屏，单纯移动鼠标不切屏。轻点开麦，松手后重复切屏，超过 30 秒再说一组数字，确认复述正常；再点静音并确认画面继续。开麦时断开连接，重连后应保持静音。最后停止语音并退出应用，检查默认输入恢复。
