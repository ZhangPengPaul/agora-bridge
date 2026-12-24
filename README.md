# Agora Bridge

**English** · [简体中文](README.zh-CN.md)

Use an ESP32-S3 or ESP32-S31 as a wireless microphone for a Mac, even across different networks. Tap the bottom bar once to talk to a voice app on the Mac, then tap again to mute. Optional screen sharing shows the result on the board.

## Demo

**I built a walkie-talkie for my AI.**

I speak into an ESP-Mosaico and ask Skydive to edit a PowerPoint slide on my Mac. Agora RTC carries my voice to the Mac and streams the screen back to the board.

*48.5 s · English and Chinese subtitles · Unmute to hear the commands in Mandarin.*

https://github.com/user-attachments/assets/fb989baf-5f05-40fc-9f8f-74d0760477be

## How it works

```text
Board microphone → Agora RTSA (G.722) → RTC → Agora Bridge → BlackHole 2ch → Voice app
Board display    ← Agora RTSA (JPEG)  ← RTC ← Agora Bridge ← ScreenCaptureKit
```

Agora Bridge routes audio and video. Your voice app handles speech recognition and any desktop actions. You start and authorize that app (for example, Skydive or Freefall) separately. Bridge itself needs neither ConvoAI nor a model API key. It does not send the Mac's speaker audio back to the board.

> **The mic stays live after you lift your finger.** There is no 30-second cutoff. Tap the red bar to mute. To stop screen sharing, pause or quit Bridge.

**[New in v1.4.2](CHANGELOG.md):** Tap the green `TAP TO TALK` bar to start, then tap `ON AIR - TAP TO STOP` to mute. If you see `HOLD TO TALK`, the board is still running the older firmware.

**Upgrading from v1.4.1?** Keep your Mac app and valid pairing. Rebuild the firmware with the same private YAML file and update only the verified application partition. See the [ESP-Mosaico](docs/mosaico.md) or [CoreS3 / AD35-S3](docs/firmware.md) guide. A Mac update alone does not change the button.

| Board | Configuration value | Chip / tested ESP-IDF | Display | Max preview | Talk button |
|---|---|---|---|---|---|
| [Espressif ESP-Mosaico](docs/mosaico.md) | `esp-mosaico` | ESP32-S31 / 6.1.1 | 480 × 480 | 480 × 416 | 64 px |
| [M5Stack CoreS3](docs/firmware.md) | `cores3` | ESP32-S3 / 5.4.1 | 320 × 240 | 320 × 208 | 32 px |
| [Wireless-Tag AD35-S3 V1.1](docs/firmware.md) | `ad35-s3` | ESP32-S3 / 5.4.1 | 480 × 320 | 480 × 288 | 32 px |

Build the Mac app and firmware from source. No Mac installer or pre-paired image is included. The repository includes the ESP32-S3 RTSA headers and library. The ESP32-S31 build fetches its own RISC-V SDK separately.

Read the [third-party notices](THIRD_PARTY_NOTICES.md) before deploying. In particular, the AOSL dependency has additional restrictions on end-user devices. Confirm that your intended use and distribution are authorized.

## Quick start

You need macOS 14.2 or later, Xcode Command Line Tools, Git, and PyYAML in your board's ESP-IDF Python environment. Both endpoints need internet access. Use **one** of the two build paths below. Do not mix the S3 and S31 toolchains.

```sh
git clone --branch v1.4.2 https://github.com/ZhangPengPaul/agora-bridge.git
cd agora-bridge
```

Run the remaining commands from the repository root.

### 1. Install the virtual microphone

Install **BlackHole 2ch** separately using the [BlackHole installation guide](https://github.com/ExistentialAudio/BlackHole#installation) or Homebrew:

```sh
brew install blackhole-2ch
```

Restart if prompted. In **Audio MIDI Setup**, check that BlackHole 2ch is set to **48,000 Hz**. Keep the system audio output and alert sounds on your usual output device. Bridge does not bundle or install the driver.

### 2. Choose a board and generate a pairing

Copy your project's App ID from [Agora Console](https://console.agora.io/). **Choose the channel before generating tokens.** If you already have tokens, use the exact channel and UIDs they were issued for. Adjust the ESP-IDF path to your installation.

**ESP-Mosaico (ESP32-S31)** — [ESP-IDF 6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1). Choose `esp-mosaico` in the wizard.

```sh
. "$HOME/esp/esp-idf-v6.1.1/export.sh"
python3 tools/mosaico_sdk.py
python3 tools/setup.py --init --config mosaico.local.yaml
```

**CoreS3 or AD35-S3 (ESP32-S3)** — [ESP-IDF 5.4.1](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/get-started/index.html). Choose `cores3` or `ad35-s3`.

```sh
. "$HOME/esp/esp-idf-v5.4.1/export.sh"
python3 tools/setup_sdk.py
python3 tools/setup.py --init
```

The wizard creates a private YAML file. Skip `--init` if it already exists. Select your board, enter the App ID, and keep the recommended `token` mode. Enter a channel name or leave it blank to generate one. The wizard displays the channel and both UIDs. [Generate RTC tokens](docs/rtc.md) and enter each one at the matching prompt.

- **Keep secrets local.** Never put an App Certificate, REST credentials, or a Wi-Fi password in this configuration. Never publish the local config, pairing files, or build artifacts.
- **Isolated tests only:** select `app_id_only` only if your test project explicitly permits joining without a token. Do not use this mode for sensitive audio, screen content, or unattended sessions.
- **Manual setup:** copy [config.example.yaml](config.example.yaml) to `mosaico.local.yaml` or `config.local.yaml`, restrict the copy to mode `0600`, then edit it. Set `device.board` and replace `channel: auto` with the actual channel in token mode. The firmware build generates the pairing files. Do not edit the tracked example.

### 3. Build the Mac app and one firmware image

The first Mac build downloads the [Agora SDK frameworks](macos/sdk.json) from `download.agora.io`, verifies their SHA-256 checksums, and caches them in `build/rtc/agora/`. If you built an earlier version, you don't need to clear the old cache.

```sh
python3 tools/build.py macos
```

**ESP-Mosaico:**

```sh
python3 tools/build.py firmware --board esp-mosaico --config mosaico.local.yaml
```

**CoreS3 or AD35-S3:**

```sh
python3 tools/build.py firmware
```

1. Quit the previous Bridge and move `build/Agora Bridge.app` to `~/Applications`. Avoid leaving multiple runnable copies. The app bundle contains no pairing credentials. **Upgrading from v1.3.0?** Back up your settings before saving a Mosaico profile. See [Mac upgrade notes](docs/mosaico.md#upgrade-the-mac-app).
2. Check the hardware, back up the device, and follow the **[ESP-Mosaico dual-OTA guide](docs/mosaico.md#before-any-write)** or **[CoreS3 / AD35-S3 guide](docs/firmware.md)**. The build does not flash the board. **The image in `build/fw-<board>/` contains device credentials.** Do not share it or flash it on another board.
3. On first boot, enter your 2.4 GHz Wi-Fi credentials on the touchscreen. **Save + join** saves the network after the board gets an IP address. **Use once** leaves any saved network intact. To change networks, tap **Change Wi-Fi** at startup or hold the top edge of the screen for three seconds while running.

### 4. Import the pairing and try a voice command

Launch Bridge paused the first time or after an upgrade so it doesn't reconnect with an old pairing:

```sh
open -a "$HOME/Applications/Agora Bridge.app" --args --paused
```

The Mac menu is in Chinese. The labels below match the app.

1. Stop other recording apps. In the menu bar, open **Device and bridge settings** (`设备与桥接设置…`) → **Import pairing file** (`导入配对文件…`). Select `build/private/<board>/mac.agorapair`, not the firmware header. Check the board, both UIDs, authentication mode, and video settings.
2. Choose **Voice only** (`纯语音`) or **Voice + screen** (`语音 + 屏幕回传`). Voice only needs no screen recording permission. For screen sharing, hide sensitive content and allow screen recording when macOS prompts. A new local signature may require granting permission again. The preview starts only when the paired board is online.
3. Click **Save** (`保存`), then **Start bridge** (`启动桥接`). Bridge switches the Mac's default input to BlackHole 2ch. Check that the menu shows **Agora RTC** as connected (`已连接`). Wait for the board to change from `WAIT MAC` to `TAP TO TALK`.
4. Select **BlackHole 2ch** in your voice app and start listening. In Skydive, choose **Session → Start Voice**. An orange dot means no app is reading BlackHole. Green means a reader is active, not that speech was recognized.
5. Tap the green bar, lift your finger and wait for `ON AIR - TAP TO STOP`. Say “Repeat these four digits without doing anything else,” followed by four digits. Tap the red bar to mute and check it returns to green. There is no 30-second cutoff. The board starts muted and stays muted after a disconnect and reconnect.
6. When finished, stop the voice app first, then **Pause bridge** (`暂停桥接`) or **Quit** (`退出 Agora Bridge`). Bridge tries to restore the previous input and may ask you to wait if another app is still recording. A paired app reconnects automatically on the next normal launch.

## Sharing one of several displays

**Screen source** (`画面来源`) defaults to **Main display** (`固定主屏`). To follow the active window, select the additional displays you allow, then enable **Smart follow** (`智能跟屏`). The main display stays included. These selections last only for this run.

Bridge sends one full display at a time, preserving its aspect ratio. It defaults to 3 fps over one JPEG track (codec 20). A window must have at least 60% of its area on another allowed display for about 300 ms, or 600 ms when signals conflict. Moving the pointer alone does not switch displays. Background actions may not trigger a switch. Switching does not rejoin the RTC channel.

## Developer guides

- [RTC setup, token issuance, renewal, and credential storage](docs/rtc.md)
- [ESP-Mosaico: self-test, RTC build, partition checks, and Mac upgrade](docs/mosaico.md)
- [CoreS3 and AD35-S3: build, flash, back up, and change Wi-Fi](docs/firmware.md)
- [Firmware architecture, board drivers, and adding a board](firmware/README.md)
- [Offline tests and hardware checks](docs/testing.md)

The menu bar app and CLI live in `macos/`, the ESP-IDF project in `firmware/`, and pairing and build tools in `tools/`.

## License

Copyright 2026 Agora Bridge contributors.

The project's own code and documentation are licensed under the [Apache License 2.0](LICENSE). This does not relicense third-party components, including the bundled RTSA headers and library or the separately obtained RTC SDK, AOSL, and BlackHole. See [third-party notices](THIRD_PARTY_NOTICES.md).
