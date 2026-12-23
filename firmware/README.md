# ESP32-S3 and ESP32-S31 firmware internals

[Agora Bridge](../README.md) · **English** · [简体中文](README.zh-CN.md)

[CoreS3 / AD35-S3 guide](../docs/firmware.md) · [ESP-Mosaico guide](../docs/mosaico.md) · [RTC pairing and authentication](../docs/rtc.md)

The build tool reads `device.board` from your pairing configuration and selects one of two ESP-IDF projects. The [S3 project](CMakeLists.txt) uses IDF 5.4.1. The [S31 project](boards/esp-mosaico/CMakeLists.txt) uses IDF 6.1.1 and its own dependency lock. They share the Wi-Fi, microphone toggle, audio, and JPEG code, but never link each other's RTC libraries.

## Board support

| Board | Display and preview | Microphone | PSRAM |
|---|---|---|---|
| `cores3` | 320 × 240, preview 320 × 208 | CoreS3 BSP, slot 1 of four channels | Quad |
| `ad35-s3` | 480 × 320, preview 480 × 288 | ES7210, slot 0 of two channels | Octal |
| [`esp-mosaico`](../docs/mosaico.md) | 480 × 480, preview 480 × 416 | ES8311, slot 0 of two channels | Octal |

On ESP-Mosaico, [revision.h](boards/esp-mosaico/revision.h) selects pins before the display and microphone start. [touch.h](boards/esp-mosaico/touch.h) maps the CST9220 reports to screen coordinates and cancels the current press on invalid or multiple touches. The [offline test](boards/esp-mosaico/self_test.c) exercises the same board drivers without linking RTSA.

The Wireless-Tag ESP32 Agent Dev Kit target is **AD35-S3 V1.1**. Its pin map follows the [manufacturer's motherboard schematic](https://github.com/wireless-tag-com/GTM/blob/ec97e56b1c3b842b0d8fe0d69800cf4f589d444a/doc/Schematic/Esp32AgentDevKit_Motherboard_Schematic_Diagram.pdf) and [board example](https://github.com/wireless-tag-com/GTM/tree/ec97e56b1c3b842b0d8fe0d69800cf4f589d444a/doc/Schematic/examples/Esp32AgentDevKit/components/QM-Y1091-4832).

- Display: ST7796U on an 8-bit I80 bus, not an RGB raster interface.
- Touch controller: FT6336U. I/O expander: AW9523.
- I²C: SDA 5, SCL 4. I²S: MCLK 47, BCLK 14, WS 13, DIN 21.
- The speaker is disabled. Startup checks the expander ID and the touch controller's response. If they do not match, check the PCB revision rather than trying another pin map.

## How the firmware fits together

| Files | Responsibility |
|---|---|
| [sender.c](sender.c), [mic_button.h](mic_button.h), [gate.h](gate.h), [rtc_credentials.h](rtc_credentials.h) | Read the generated private header, join RTC, accept only the paired UID, start on a completed tap and mute on the next touch-down. Link loss or a stalled UI (1 second without a UI tick) revokes the session. Only a new tap can restart it. |
| [network.c](network.c), [wifi_setup.c](wifi_setup.c), [wifi_store.c](wifi_store.c) | Share one LVGL setup form across boards, save after IP assignment, handle network changes, and allow a temporary connection when storage fails. The Wi-Fi driver uses RAM. Bridge manages persistence. |
| [viewer.c](viewer.c), [preview.h](preview.h) | Prefer the latest frame, decode JPEGs up to 128 KiB on a separate task, and double-buffer RGB565 pixels. Clear stale frames and the preview on disconnect. |
| [board.h](board.h), [codec_input.c](codec_input.c) | Provide the display, touch, and microphone interfaces. |

## Add a board

1. Under `firmware/boards/`, add a board implementation, `sdkconfig.defaults`, a partition table, `board.cmake`, and `board_profile.h`. Verify the actual hardware layout before defining a preset.
2. Update [firmware/CMakeLists.txt](CMakeLists.txt), [tools/setup.py](../tools/setup.py), [tools/build.py](../tools/build.py), and [tools/check_layout.py](../tools/check_layout.py) with the board identifier, preview limits, and expected layout.
3. Update the Mac pairing parser and the [tests](../docs/testing.md). A different chip architecture also needs compatible RTSA and AOSL builds.

## Optional AD35-S3 touch diagnostics

Add `--touch-diag` to the firmware build command for AD35-S3. This option is off by default. Use a serial monitor at **115200 baud**. Diagnostics start after Wi-Fi setup and do not log keystrokes, passwords, or audio content. **The diagnostic build still transmits live audio between the first and second taps.**

After `ptt_diag: ready after Wi-Fi setup`, tap the green bar, wait five seconds with your finger lifted, then tap the red bar. Correlate samples, LVGL events, and microphone state using `t` (device time in milliseconds) and `s` (most recent sample number), not the order in which serial lines appear.

| Field or event | Meaning |
|---|---|
| `BAR` / `OUT` | A valid single touch inside / outside the button. |
| `EMPTY`, `MULTI`, `UP` | No contact, multiple contacts, or finger lifted. |
| `EVENT`, `RANGE`, `I2C` | Invalid event, out-of-range coordinates, or read failure. |
| `dt` / `us` | Interval between samples in milliseconds / time spent reading and classifying this sample in microseconds. |
| `dropped` | Queue overflow count. Idle logging keeps only the end of a touch, long gaps, and periodic heartbeats. A gap in sequence numbers alone does not imply lost logs. |

Group events by `epoch` and `mic`. Compare `PRESSED`, `PRESS_LOST`, `RELEASED`, and `SHORT_CLICKED` with `MIC_OPEN`, `MIC_READY`, `FIRST_SENT`, and `MIC_CLOSE`. The first successful send proves that the local SDK accepted a frame, not that the Mac played it.
