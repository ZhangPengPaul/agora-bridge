# ESP32-S3 与 ESP32-S31 设备端

[Agora Bridge](../README.zh-CN.md) · [English](README.md) · **简体中文**

[CoreS3 / AD35-S3 指南](../docs/firmware.zh-CN.md) · [ESP-Mosaico 指南](../docs/mosaico.zh-CN.md) · [配对和鉴权](../docs/rtc.zh-CN.md)

构建工具读取配对配置中的 `device.board`，自动选择对应的 ESP-IDF 工程。[S3 工程](CMakeLists.txt)使用 IDF 5.4.1，[S31 工程](boards/esp-mosaico/CMakeLists.txt)使用 IDF 6.1.1 和独立的依赖锁。两者共用 Wi-Fi、点击开关麦克风、音频和 JPEG 处理代码，不混用 RTC 库。

| 板型 | 显示 | 麦克风 | PSRAM |
|---|---|---|---|
| cores3 | 320×240，预览 320×208 | CoreS3 BSP，四通道取槽位 1 | Quad |
| ad35-s3 | 480×320，预览 480×288 | ES7210，双通道取槽位 0 | Octal |
| [esp-mosaico](../docs/mosaico.zh-CN.md) | 480×480，预览 480×416 | ES8311，双通道取槽位 0 | Octal |

ESP-Mosaico 在启动屏幕和麦克风前通过 [revision.h](boards/esp-mosaico/revision.h) 选择引脚。[touch.h](boards/esp-mosaico/touch.h) 将 CST9220 报告映射到屏幕坐标，遇到无效数据或多点触摸时取消本次按压。[离线自检](boards/esp-mosaico/self_test.c)使用相同的板级驱动，不链接 RTSA。

- 硬件基线为 Wireless-Tag ESP32 Agent Dev Kit **AD35-S3 V1.1**：[厂商主板图](https://github.com/wireless-tag-com/GTM/blob/ec97e56b1c3b842b0d8fe0d69800cf4f589d444a/doc/Schematic/Esp32AgentDevKit_Motherboard_Schematic_Diagram.pdf)、[厂商板级示例](https://github.com/wireless-tag-com/GTM/tree/ec97e56b1c3b842b0d8fe0d69800cf4f589d444a/doc/Schematic/examples/Esp32AgentDevKit/components/QM-Y1091-4832)。按主板图及示例使用 ST7796U 8 位 I80（不是 RGB 光栅）、FT6336U、AW9523，I²C SDA=5/SCL=4，I²S MCLK/BCLK/WS/DIN=47/14/13/21。未启用扬声器。启动检查扩展器 ID 与触控应答；若不匹配先核实 PCB 版本，不盲试另一组引脚。

## 结构

- `sender.c` / `mic_button.h` / `gate.h`：RTC 入会、仅允许配对 UID。轻点完成时开麦，再次按下即静音。断线或界面心跳超时（1 秒）自动关麦，恢复后需要重新点击。`rtc_credentials.h` 从本机生成的私有头文件获取设备端凭据。
- `network.c` / `wifi_setup.c` / `wifi_store.c`：各板共用 LVGL 表单、取得 IP 后提交新配置、重新配网、存储故障降级。Wi-Fi 驱动使用 RAM；显式选择持久化的配置由 Bridge 管理。
- `viewer.c` / `preview.h`：最新帧优先，独立解码任务，RGB565 双缓冲，JPEG 容量 128 KiB。断连和陈旧画面不继续显示。
- `board.h` / `codec_input.c`：屏幕、触摸及麦克风接口。新增板型在 `boards/` 下增加板级实现、预设、分区表、`board.cmake` 和 `board_profile.h`；同步维护 `firmware/CMakeLists.txt`、`tools/setup.py`、`tools/build.py`、`tools/check_layout.py`、Mac 配对解析及测试。不同芯片还需要对应架构的 RTSA 和 AOSL。

## 可选触摸诊断

AD35-S3 构建时可追加 `--touch-diag`，普通构建默认关闭。串口 115200，配网完成后才打开诊断，不记录键盘输入、密码或音频内容。诊断版在两次点击之间仍会发送实时语音。

- 看到 `ptt_diag: ready after Wi-Fi setup` 后，轻点绿色按钮，松手等 5 秒，再轻点红色按钮。用 `t`（设备毫秒）、`s`（最近的采样序号）对齐采样、LVGL 事件及麦克风状态，不以串口打印顺序判断先后。
- `BAR` / `OUT` 表示有效单点位于按钮内 / 外；`EMPTY`、`MULTI`、`UP`、`EVENT`、`RANGE`、`I2C` 区分无点、多点、抬起、无效事件、越界和读失败。`dt` 为采样间隔（毫秒），`us` 为本次读取及判定耗时（微秒）。空闲采样只保留接触结束、长间隔及周期心跳，序号跳跃不一定是丢日志；队列溢出看 `dropped`。
- 对照 `PRESSED`、`PRESS_LOST` / `RELEASED`、`SHORT_CLICKED` 和 `MIC_OPEN`、`MIC_READY`、`FIRST_SENT`、`MIC_CLOSE`，按 `epoch` 和 `mic` 区分各次开麦。首帧发送成功只代表本机 SDK 接受，不能证明 Mac 已播放。
