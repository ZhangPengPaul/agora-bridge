# ESP-Mosaico (ESP32-S31)

[Agora Bridge](../README.md) · **English** · [简体中文](mosaico.zh-CN.md)

Tap the bottom bar to talk to a Mac voice app while viewing the active display. Tap again to mute. For a new pairing, build both endpoints from the same checkout. ESP-Mosaico support starts with Mac v1.4.0. The new tap-to-toggle control requires a [board firmware update](#before-any-write), not a Mac app update.

| What was tested | Result |
|---|---|
| CoreBoard V1.2, v1.4.2 firmware | Tap-to-talk and tap-to-mute confirmed on hardware with the existing pairing and saved Wi-Fi. The test used an isolated App ID-only project. Use token authentication for regular use. |
| CoreBoard V1.0 and V1.1 | Pin selection covered by host tests only. Not verified on physical boards for this release. |
| Firmware | RTC and offline self-test images built with ESP-IDF 6.1.1. A token-mode build is not a live token-authentication test. |

> **Do not use ESP32-S3 flash commands.** This project targets the ESP32-S31 and a specific dual-OTA layout. [Check the device before writing.](#before-any-write)

## Hardware

- 480 × 480 CO5300 AMOLED over QSPI, CST9220 touch, ES8311 microphone. The JPEG preview fits a 480 × 416 box at 3 fps by default. The bottom 64 pixels contain the microphone toggle. A landscape desktop will normally use less than 416 pixels of height.
- The board reads the low 16 bits of eFuse USER_DATA before selecting revision-specific pins. [V1.0](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide_v1.0.html) uses SDA/SCL 0/1, LCD clock/reset 44/42, and a separate GPIO56 codec power gate. [V1.2](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) uses 56/3 and 42/44 respectively. V1.1 follows the V1.2 map as in [Espressif's BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/tree/587a20eaa284deee6db8bbdae1317638aaeecaf6). A read failure, zero, or an unknown revision stops initialization. Never burn eFuses to work around this check.
- I²S receives 16 kHz, 16-bit samples on MCU GPIO40 (codec DOUT), slot 0. The amplifier stays off. USB is a CDC log port only, not a UAC sound card or automatic downloader. Remove expansion modules before testing the power and pin mapping.

## Build

Use a separate [ESP-IDF v6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1) installation for target `esp32s31`. Keep 5.4.1 for the two Xtensa boards. Start in a fresh terminal at the repository root. Adjust the path below. The build commands **do not flash** a board.

```sh
. "$HOME/esp/esp-idf-v6.1.1/export.sh"
idf.py --version
python3 -c 'import yaml'
```

### Optional offline test

```sh
python3 tools/build.py mosaico-self-test
```

This optional offline test needs no account or pairing. Its image is `build/fw-esp-mosaico-self-test/agora_bridge_mosaico_self_test.bin`. Expect red, green, and blue blocks. Tap **TAP TO TEST MIC** and speak with your finger off the screen. The level bar should move. Tap the red **MIC ON - TAP TO STOP** button to stop. No audio is transmitted or saved. This image does not test RTC or Wi-Fi.

### RTC firmware and Mac app

**Upgrading the board to v1.4.2?** With a valid pairing, use your existing private YAML file and run only the firmware build command below in the ESP-IDF 6.1.1 environment. Skip `--init` and the Mac build. Read [Before any write](#before-any-write) before updating the active application slot. Leave NVS and OTA selection data untouched.

Review the [third-party terms](../THIRD_PARTY_NOTICES.md) and [token setup](rtc.md). The tool fetches the pinned [S31 RTSA Lite 1.10.1 (build 1366494) and AOSL components](https://github.com/junlon2006/mybot-esp32s31/tree/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/components/mybot_stack) into `build/mosaico-sdk` and verifies their combined SHA-256 digest. It does not use the S3 library or the MyBot app. For a local checkout of that revision, use `python3 tools/mosaico_sdk.py --local /path/to/mybot-esp32s31/components/mybot_stack` instead of the first command below.

```sh
python3 tools/mosaico_sdk.py
# Select esp-mosaico. Skip --init if you already have the private file.
python3 tools/setup.py --init --config mosaico.local.yaml
python3 tools/build.py firmware --board esp-mosaico --config mosaico.local.yaml
python3 tools/build.py macos
```

The wizard shows the channel and both UIDs before prompting for tokens. Choose a distinct channel for each board. Keep `mosaico.local.yaml`, `build/fw-esp-mosaico/agora_bridge_esp_mosaico.bin`, and `build/private/esp-mosaico/mac.agorapair` private. For [token renewal](rtc.md#renew-a-pairing), rebuild and update the board as well as the Mac pairing.

## Upgrade the Mac app

The Mac upgrade is optional for existing v1.4.1 users. To get the updated menu hint, run `python3 tools/build.py macos` from the v1.4.2 source and follow steps 1–2. If you already have a working profile, select it and start Bridge without reimporting. macOS may ask for screen recording permission again after a local rebuild.

1. Quit the old app. Back up `~/Library/Application Support/Agora Bridge/settings.conf` if present and keep your original private pairing files. The settings file holds Keychain references, not a backup of the tokens themselves.
2. Move `build/Agora Bridge.app` to `~/Applications`. To avoid accidentally launching an older copy, keep any rollback app in a ZIP archive. Start the installed app paused:

```sh
open -a "$HOME/Applications/Agora Bridge.app" --args --paused
```

3. Open **Device and bridge settings** (`设备与桥接设置…`) → **Import pairing file** (`导入配对文件…`). Select `build/private/esp-mosaico/mac.agorapair`. Check that **ESP-Mosaico** is selected, then save. If it is missing from the device menu, check that you opened the new app (**1.4.2, build 9**) before changing credentials or file permissions.
4. The first save with an ESP-Mosaico profile upgrades the settings file to **v3**, retaining CoreS3 and AD35-S3/custom pairings and unchanged Keychain references. **v1.3.0 cannot read v3.** To downgrade, quit Bridge and restore your earlier app and settings together. Saving only S3 profiles still uses v2.

## Before any write

1. Confirm the physical board, revision, ROM port, flash capacity, bootloader, security state and actual layout. Some applications including [MyBot's CDC firmware](https://github.com/junlon2006/mybot-esp32s31/blob/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/docs/esp-mosaico-v1.2.zh-CN.md) require powering up with BOOT held, then releasing BOOT. The ROM port differs from the running app port.
2. Preserve two matching private full NOR backups. This profile expects MyBot's **dual OTA** layout with two 5 MiB slots. The [reference CSV](../firmware/boards/esp-mosaico/partitions.csv) is **not** a verified map of your board. If the table offset is confirmed as 0x8000, compare a private 3072-byte copy of the live table with the build:

```sh
python3 tools/check_layout.py esp-mosaico build/live-table.bin
# For the local test image instead:
python3 tools/check_layout.py esp-mosaico build/live-table.bin --self-test
```

3. This offline check cannot select the bootable slot. Verify the boot selection and application independently. Stop on unknown slots, mismatches, secure boot or flash encryption. Do not use the S3 factory offset, a generic `app-flash`, full flash, or erase command. Preserve the bootloader, partition table, OTA selection, other app, assets, NVS and eFuses. Verify by readback before reboot.

## First connection

Use [touchscreen Wi-Fi setup](firmware.md#4-connect-to-wi-fi-or-change-networks) on the RTC build. It does not import MyBot credentials. At `WAIT MAC`, hide sensitive content and start Bridge. When the board shows `TAP TO TALK`, enable listening in the voice app. Tap once, wait for `ON AIR - TAP TO STOP`, then speak. Tap again to mute. **The preview continues until you pause or quit Bridge.** See the [acceptance tests](testing.md).
