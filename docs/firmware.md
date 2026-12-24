# Build and flash ESP32-S3 firmware

[Agora Bridge](../README.md) · **English** · [简体中文](firmware.zh-CN.md)

This guide covers the M5Stack CoreS3 and Wireless-Tag AD35-S3 V1.1. The build tools do not flash the board. **Check the actual device before choosing a flash command.** The two supported partition layouts are not universal factory defaults.

> For ESP32-S31, use the [ESP-Mosaico guide](mosaico.md) instead. The commands below are for ESP32-S3 only.

## 1. Prepare the dependencies

Install [ESP-IDF 5.4.1 for ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/get-started/index.html), Git, and Python 3.9 or later. From the repository root:

```sh
. "$HOME/esp/esp-idf-v5.4.1/export.sh"  # Adjust to your installation.
idf.py --version
python3 -c 'import yaml'               # Install PyYAML if missing.
python3 tools/setup_sdk.py
```

`firmware/components/agora_rtc` contains the headers and static library for RTSA Lite 1.10.1, build 1270872. Do not mix headers and libraries from different releases.

AOSL has [separate terms](../THIRD_PARTY_NOTICES.md). The setup script fetches the matching sources, verifies the commit, Git tree, and SHA-256 digest, and caches the files in `build/aosl-source`. It does not build the upstream application or install anything system-wide.

For an offline setup, obtain an unmodified copy of the [matching AOSL directory](https://github.com/junlon2006/mybot-esp32/tree/a5f5393b664125579a202e0d567a240fc0288dfd/components/mybot_stack/aosl), including its LICENSE, then run:

```sh
python3 tools/setup_sdk.py --local /path/to/mybot-esp32/components/mybot_stack/aosl
```

The script rejects mismatched contents. The ESP-IDF Component Manager uses [idf_component.yml](../firmware/main/idf_component.yml) and [dependencies.lock](../firmware/dependencies.lock) for the board support package, LCD, touch, audio, LVGL, and JPEG dependencies. The first build needs network access or a populated cache.

## 2. Build for the selected board

**Upgrading to v1.4.2:** Reuse the board's private YAML file and skip `--init`. Update only the application after the checks in section 3. Leave NVS intact to keep saved Wi-Fi. Once connected to the Mac, the new firmware shows `TAP TO TALK` instead of `HOLD TO TALK`. Tap again to mute; lifting your finger no longer stops audio.

If you already created `config.local.yaml` in the [quick start](../README.md), run `python3 tools/build.py firmware`. To maintain both boards, use separate [pairing configurations](rtc.md):

```sh
python3 tools/setup.py --init --config cores3.local.yaml      # Choose cores3.
python3 tools/build.py firmware --board cores3 --config cores3.local.yaml

python3 tools/setup.py --init --config ad35.local.yaml        # Choose ad35-s3.
python3 tools/build.py firmware --board ad35-s3 --config ad35.local.yaml
```

The optional `--board` flag checks the selection against the YAML file. It does not override it. Never reuse the other board's `sdkconfig` or build directory. The generated `mac.agorapair` corresponds to the most recent configuration for that board type.

| Board | Hardware preset | Application image | Factory partition size |
|---|---|---|---|
| CoreS3 | 16 MiB flash, Quad PSRAM | `build/fw-cores3/agora_bridge_cores3.bin` | 8 MiB |
| AD35-S3 V1.1 | 16 MiB flash, Octal PSRAM | `build/fw-ad35-s3/agora_bridge_ad35_s3.bin` | 1500 KiB |

The image contains private pairing data. Use it only on your own board. Do not upload `build/`, SDK caches, NVS data, flash backups, or logs.

## 3. Verify the board and choose one flash procedure

Confirm the board revision, flash capacity, secure boot and encryption status, partition table offset, and boot layout. Read the [ESP-IDF partition table guide](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-guides/partition-tables.html) and [esptool 4.x commands](https://docs.espressif.com/projects/esptool/en/release-v4/esp32s3/esptool/basic-commands.html). Do not force a write or guess when a check fails.

### Existing firmware: preserve the bootloader, partitions, and NVS

**Do not run a full flash or erase.** Keep the original firmware and partition table. Make two private full-flash backups and verify that they match before continuing.

The following example is only for a verified, unencrypted board with a single factory app slot and the partition table at `0x8000`. Set `board` and `port` to match your device and build.

```sh
umask 077
board=ad35-s3
port=/dev/cu.YOUR_PORT
python -m esptool --chip esp32s3 --port "$port" read_flash 0x8000 0xc00 build/live-table.bin
python3 tools/check_layout.py "$board" build/live-table.bin
```

**Stop on any mismatch.** The read-only check compares the table with the build and checks whether the image fits. It does not identify the device, verify the bootloader or security settings, or back up the flash.

Only after all checks pass and you are ready to replace the existing application, use the same `board`, `port`, and build directory to write **only the app partition**:

```sh
idf.py -C firmware -B "$PWD/build/fw-$board" -DBRIDGE_BOARD="$board" -p "$port" app-flash
```

Read the application back and compare it with the built image. Verify that the partition table, NVS, and all other regions outside the write range are unchanged. Do not use this procedure for an unknown device, a different boot slot, or a different partition layout.

### Confirmed blank board: initialize the full layout

A blank device cannot boot from an application image alone. Only if the flash is blank, you intend to initialize it, and the hardware exactly matches the preset, use ESP-IDF's `flash` target with the same settings used for the build. It writes the bootloader, partition table, and application. **Do not use this command on a board with existing firmware.**

```sh
# Confirmed blank board only. Substitute the actual board and serial port.
board=cores3
port=/dev/cu.YOUR_PORT
idf.py -C firmware -B "$PWD/build/fw-$board" -DBRIDGE_BOARD="$board" -p "$port" flash
```

## 4. Connect to Wi-Fi or change networks

Both boards use the same touchscreen keyboard. Use a 2.4 GHz WPA2/WPA3 Personal network. The keyboard is designed for English characters. The SSID must be 1–32 bytes and the password 8–63 bytes.

| Action | Result |
|---|---|
| **Save + join** | Tries the connection in RAM. Only after the board gets an IP address does it save a single network. The keyboard's Done key uses the same flow. |
| **Use once** | Connects for this session without replacing the saved network. |
| **Change Wi-Fi** | Opens setup during the five-second startup window when a network is saved. |
| **Hold the top 44 pixels for three seconds** | Restarts directly into setup, interrupting audio and video. Release early to cancel. |

If the credentials are wrong or the board gets no IP address in about 20 seconds, the form returns. If a new network fails, reboot to use the last saved profile.

Bridge uses the `bridge_cfg` NVS partition if present, otherwise `nvs`. It writes only `agora_bridge/profile`. On CoreS3, if that profile is absent in standard NVS, Bridge can read the legacy `desk_wifi/profile` without writing to it. If storage is unavailable, only temporary connections are offered. A failed write displays a warning. Bridge never erases or recreates a partition to recover from a storage error.

**The supplied presets do not enable [NVS encryption](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/storage/nvs_encryption.html).** Someone with physical access may be able to read saved credentials. Use **Use once** on sensitive networks and plan storage protection before deployment.

For driver details, touch diagnostics, or another board, see the [firmware developer guide](../firmware/README.md).
