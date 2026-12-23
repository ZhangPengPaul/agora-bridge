# ESP-Mosaico (ESP32-S31)

[Agora Bridge](../README.md) · **English** · [简体中文](mosaico.zh-CN.md)

This is an experimental target, not part of the v1.3.0 source archive. Use the Mac app from the same checkout for the new pairing format. Do **not** follow the ESP32-S3 flash commands for this board.

## Hardware

- 480 × 480 CO5300 AMOLED over QSPI, CST9220 touch, ES8311 microphone. The JPEG preview fits a 480 × 416 box at 3 fps by default. The bottom 64 pixels stay available for push-to-talk. A landscape desktop will normally use less than 416 pixels of height.
- The board reads the low 16 bits of eFuse USER_DATA before selecting revision-specific pins. [V1.0](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide_v1.0.html) uses SDA/SCL 0/1, LCD clock/reset 44/42, and a separate GPIO56 codec power gate. [V1.2](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide.html) uses 56/3 and 42/44 respectively. V1.1 follows the V1.2 map as in [Espressif's BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/tree/587a20eaa284deee6db8bbdae1317638aaeecaf6). A read failure, zero, or an unknown revision stops initialization. Never burn eFuses to work around this check.
- I²S receives 16 kHz, 16-bit samples on MCU GPIO40 (codec DOUT), slot 0. The amplifier stays off. USB is a CDC log port only, not a UAC sound card or automatic downloader. Remove expansion modules before testing the power and pin mapping.

## Build

Use a separate [ESP-IDF v6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1) installation for target `esp32s31`. Keep 5.4.1 for the two Xtensa boards. Run these commands at the repository root. They **do not flash** a board.

```sh
. "$HOME/esp/esp-idf-v6.1.1/export.sh"
idf.py --version
python3 tools/build.py mosaico-self-test
```

This optional offline test needs no account or pairing. Its image is `build/fw-esp-mosaico-self-test/agora_bridge_mosaico_self_test.bin`. Expect red, green, and blue blocks. Hold **HOLD TO TEST MIC** and speak: the button should turn red and the level bar should move. Release to stop. No audio is transmitted or saved. This image does not test RTC or Wi-Fi.

For the actual bridge, first review [third-party terms](../THIRD_PARTY_NOTICES.md) and [token setup](rtc.md). The tool fetches only the pinned [S31 RTSA and AOSL components](https://github.com/junlon2006/mybot-esp32s31/tree/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/components/mybot_stack) into `build/mosaico-sdk` and verifies their combined SHA-256 digest. It does not use the S3 library or the MyBot app. For a local checkout, use `python3 tools/mosaico_sdk.py --local /path/to/mybot-esp32s31/components/mybot_stack` instead of the first command below.

```sh
python3 tools/mosaico_sdk.py
# Select esp-mosaico. Skip --init if you already have the private file.
python3 tools/setup.py --init --config mosaico.local.yaml
python3 tools/build.py firmware --board esp-mosaico --config mosaico.local.yaml
python3 tools/build.py macos
```

Keep `build/fw-esp-mosaico/agora_bridge_esp_mosaico.bin` private. Import `build/private/esp-mosaico/mac.agorapair` into the new Mac app, not into v1.3.0. The first saved Mosaico pairing adds an independent third slot to the settings file (v3). Back up your original Mac settings before upgrading; the old app cannot read v3. CoreS3 and the AD35-S3/custom slot are retained. Use a distinct channel for each board. For token renewal, use `--refresh --config mosaico.local.yaml`, then rebuild the firmware and reimport the pairing.

## Before any write

1. Confirm the physical board, revision, ROM port, flash capacity, bootloader, security state and actual layout. Some applications including [MyBot's CDC firmware](https://github.com/junlon2006/mybot-esp32s31/blob/81b34709d3a3fe2e1e9cbb0aef0e1c799326e1bb/docs/esp-mosaico-v1.2.zh-CN.md) require powering up with BOOT held, then releasing BOOT. The ROM port differs from the running app port.
2. Preserve two matching private full NOR backups. This profile expects MyBot's **dual OTA** layout with two 5 MiB slots. The [reference CSV](../firmware/boards/esp-mosaico/partitions.csv) is **not** a verified map of your board. If the table offset is confirmed as 0x8000, compare a private 3072-byte copy of the live table with the build:

```sh
python3 tools/check_layout.py esp-mosaico build/live-table.bin
# For the local test image instead:
python3 tools/check_layout.py esp-mosaico build/live-table.bin --self-test
```

3. This offline check cannot select the bootable slot. Verify the boot selection and application independently. Stop on unknown slots, mismatches, secure boot or flash encryption. Do not use the S3 factory offset, a generic `app-flash`, full flash, or erase command. Preserve the bootloader, partition table, OTA selection, other app, assets, NVS and eFuses. Verify by readback before reboot.
4. On the RTC build, use [touchscreen Wi-Fi setup](firmware.md#4-connect-to-wi-fi-or-change-networks). The app does not import MyBot credentials. Check that the board progresses from `WAIT MAC` to `HOLD TO TALK`, that a test pattern fits and updates, and that audio stops on release. See [acceptance tests](testing.md).
