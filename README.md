# Agora Bridge

**English** · [简体中文](README.zh-CN.md)

Use an ESP32-S3 or ESP32-S31 board as a push-to-talk microphone for a Mac, even when they're on different networks. Hold the button to talk to a voice app on the Mac. If you enable screen sharing, you can watch the result on the board.

```text
Board microphone → Agora RTSA (G.722) → RTC → Agora Bridge → BlackHole 2ch → Voice app
Board display    ← Agora RTSA (JPEG)  ← RTC ← Agora Bridge ← ScreenCaptureKit
```

Agora Bridge routes audio and video. Your voice app handles speech recognition and any desktop actions. You start and authorize that app (for example, Skydive or Freefall) separately. Bridge itself needs neither ConvoAI nor a model API key. It does not send the Mac's speaker audio back to the board.

> **Releasing the button stops the microphone, not screen sharing.** Pause or quit Bridge to stop sharing. An active RTC session continues to use RTC resources.

| Board | Configuration value | Display | Max preview | Talk button height |
|---|---|---|---|---|
| M5Stack CoreS3 | `cores3` | 320 × 240 | 320 × 208 | 32 px |
| Wireless-Tag AD35-S3 V1.1 | `ad35-s3` | 480 × 320 | 480 × 288 | 32 px |
| [Espressif ESP-Mosaico](docs/mosaico.md) (experimental) | `esp-mosaico` | 480 × 480 | 480 × 416 | 64 px |

> **ESP-Mosaico:** Use the [S31 setup and partition guide](docs/mosaico.md) instead of the S3 commands below. This target uses ESP-IDF 6.1.x, a separate RISC-V SDK, and an updated Mac app. It is not in v1.3.0.

The [first public release (v1.3.0)](CHANGELOG.md) is for developers building from source. It includes the Mac app and firmware sources, pairing tools, and the RTSA headers and prebuilt library for ESP32-S3. There is no Mac installer or pre-paired firmware.

Read the [third-party notices](THIRD_PARTY_NOTICES.md) before deploying. In particular, the AOSL dependency has additional restrictions on end-user devices. Confirm that your intended use and distribution are authorized.

## Quick start

You need macOS 14.2 or later, Xcode Command Line Tools, Git, Python 3.9 or later, [ESP-IDF 5.4.1 for ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/get-started/index.html), and PyYAML in the ESP-IDF Python environment. Both endpoints need internet access.

```sh
git clone https://github.com/ZhangPengPaul/agora-bridge.git
cd agora-bridge
```

Run the remaining commands from the repository root.

### 1. Install the virtual microphone

Install **BlackHole 2ch** separately using the [BlackHole installation guide](https://github.com/ExistentialAudio/BlackHole#installation) or Homebrew:

```sh
brew install blackhole-2ch
```

Restart if prompted. In **Audio MIDI Setup**, check that BlackHole 2ch is set to **48,000 Hz**. Keep the system audio output and alert sounds on your usual output device. Bridge does not bundle or install the driver.

### 2. Pair the Mac and board

Have your Agora App ID ready. **Choose the channel before generating tokens.** If you already have tokens, use the exact channel and UIDs they were issued for.

```sh
# Adjust the path to your ESP-IDF installation.
. "$HOME/esp/esp-idf-v5.4.1/export.sh"
python3 tools/setup_sdk.py
python3 tools/setup.py --init
```

The wizard creates a private `config.local.yaml`. Select your board, enter the App ID, and keep the recommended `token` mode. Enter a channel name or leave it blank to generate one. The wizard displays the channel and both UIDs. [Generate RTC tokens](docs/rtc.md) and enter each one at the matching prompt.

- **Keep secrets local.** Never put an App Certificate, REST credentials, or a Wi-Fi password in this configuration. Never publish the local config, pairing files, or build artifacts.
- **Isolated tests only:** select `app_id_only` only if your test project explicitly permits joining without a token. Do not use this mode for sensitive audio, screen content, or unattended sessions.
- **Manual setup:** copy [config.example.yaml](config.example.yaml) to `config.local.yaml`, run `chmod 600 config.local.yaml`, edit the copy, then run `python3 tools/setup.py`. In token mode, replace `channel: auto` with the actual channel before running the tool. Do not edit the tracked example.

### 3. Build and connect the board

```sh
python3 tools/build.py macos
python3 tools/build.py firmware
```

1. Copy `build/Agora Bridge.app` to `~/Applications`. Quit any running version before replacing it. The app bundle contains no pairing credentials.
2. Read the [firmware guide](docs/firmware.md) before flashing. Verify the hardware and partition layout and back up an existing device. The image is in `build/fw-<board>/`. **It contains the board's credentials, including its token in token mode.** Do not share it or flash an image built for a different board.
3. On first boot, enter your 2.4 GHz Wi-Fi credentials on the touchscreen. **Save + join** saves the network after the board gets an IP address. **Use once** leaves any saved network intact. To change networks, tap **Change Wi-Fi** at startup or hold the top edge of the screen for three seconds while running.

### 4. Import the pairing and try a voice command

Launch Bridge paused the first time or after an upgrade so it doesn't reconnect with an old pairing:

```sh
open -a "$HOME/Applications/Agora Bridge.app" --args --paused
```

The Mac menu is in Chinese. The labels below match the app.

1. Stop other recording apps. In the menu bar, open **Device and bridge settings** (`设备与桥接设置…`) → **Import pairing file** (`导入配对文件…`). Select `build/private/<board>/mac.agorapair`, not the firmware header. Check the board, both UIDs, authentication mode, and video settings.
2. Choose **Voice only** (`纯语音`) or **Voice + screen** (`语音 + 屏幕回传`). Voice only needs no screen recording permission. For screen sharing, hide sensitive content and allow screen recording when macOS prompts. A new local signature may require granting permission again. The preview starts only when the paired board is online.
3. Click **Save** (`保存`), then **Start bridge** (`启动桥接`). Bridge switches the Mac's default input to BlackHole 2ch. Wait for the board to change from `WAIT MAC` to `HOLD TO TALK`.
4. Select **BlackHole 2ch** in your voice app and start listening. In Skydive, choose **Session → Start Voice**. An orange dot means no app is reading BlackHole. Green means a reader is active, not that speech was recognized.
5. Hold the bottom button. Wait for `ON AIR`, then say “Repeat these four digits without doing anything else,” followed by four digits. Release to mute. Each press lasts at most 30 seconds.
6. When finished, stop the voice app first, then **Pause bridge** (`暂停桥接`) or **Quit** (`退出 Agora Bridge`). Bridge tries to restore the previous input and may ask you to wait if another app is still recording. A paired app reconnects automatically on the next normal launch.

## Sharing one of several displays

**Screen source** (`画面来源`) defaults to **Main display** (`固定主屏`). To follow the active window, select the additional displays you allow, then enable **Smart follow** (`智能跟屏`). The main display stays included. These selections last only for this run.

Bridge sends one full display at a time, preserving its aspect ratio. It defaults to 3 fps over one JPEG track (codec 20). A window must have at least 60% of its area on another allowed display for about 300 ms, or 600 ms when signals conflict. Moving the pointer alone does not switch displays. Background actions may not trigger a switch. Switching does not rejoin the RTC channel.

## Developer guides

- [RTC setup, token issuance, renewal, and credential storage](docs/rtc.md)
- [Build, flash, back up, and change Wi-Fi](docs/firmware.md)
- [Firmware architecture, board drivers, and adding a board](firmware/README.md)
- [Offline tests and hardware checks](docs/testing.md)

The menu bar app and CLI live in `macos/`, the ESP-IDF project in `firmware/`, and pairing and build tools in `tools/`.

## License

Copyright 2026 Agora Bridge contributors.

The project's own code and documentation are licensed under the [Apache License 2.0](LICENSE). This does not relicense third-party components, including the bundled RTSA headers and library or the separately obtained RTC SDK, AOSL, and BlackHole. See [third-party notices](THIRD_PARTY_NOTICES.md).
