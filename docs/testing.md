# Testing Agora Bridge

[Agora Bridge](../README.md) · **English** · [简体中文](testing.zh-CN.md)

Run the commands from the repository root with the ESP-IDF Python environment active. Use synthetic credentials for offline tests. Keep local binaries, pairing files, and build output out of public CI artifacts.

## Offline checks

Cache the SDKs and build dependencies first if you need to run without network access. The tests below do not join RTC or flash a device.

```sh
sh tests/run.sh
python3 tools/build.py macos --with-tests
python3 -B tests/bundle_test.py
sh tests/test_display.sh
# After generating a pairing and building firmware for each of two S3 boards (also checks any existing S31 builds):
python3 -B tests/firmware_images.py
```

| Check | What it verifies |
|---|---|
| `tests/run.sh` | Agora branding, Console and token guide links, macOS SDK URLs and checksum format, YAML and generated files, mock Keychain and NVS operations, preview limits on all three boards, audio, microphone toggling and UI timeout, wrong UIDs, and disconnects. |
| `tests/bundle_test.py` | The app can be installed into a temporary home directory, is signed and self-contained, and does not include local pairings. |
| `tests/test_display.sh` | Offscreen AppKit menus, display switching, stale-frame isolation, and simulated audio. Requires a session with access to WindowServer. It does not capture your desktop. |
| `tests/firmware_images.py` | Target board, credential separation, partition capacity, Wi-Fi components, LVGL keyboard, and PSRAM type. It does not print credentials. |

**Separate, online test:** `tests/test_screen_rtc.py` runs a legacy two-process Mac color-chart test. It joins RTC and may incur charges. Use only an isolated App ID-only test project. Do not pass a token-mode pairing file. This is not a substitute for an end-to-end hardware test.

## Hardware acceptance checklist

Use a test project and follow the pre-flash checks for [ESP-Mosaico](mosaico.md#before-any-write) or [CoreS3 and AD35-S3](firmware.md). The following steps are a checklist, not a claim that every case has passed on every board.

For **v1.4.0**, the physical Mosaico test covered CoreBoard V1.2 with App ID-only authentication. The V1.0/V1.1 checks cover pin selection in software. To reproduce the hardware checks, verify the active OTA slot without modifying the other slot, then check the touch orientation and mic level. A release must mute the mic even while the preview is updating. On the Mac, switch among all three saved profiles and verify that changing one preserves the other two.

1. **First boot:** Test a clean CoreS3 and AD35-S3 separately. Record where you backed up the original firmware and partition table. The Wi-Fi form should fit each screen. Passwords should be masked and absent from serial output.
2. **Saved Wi-Fi:** Use **Save + join** on network A. Power-cycle the board and check that it reconnects after the five-second startup window. At the next boot, tap **Change Wi-Fi** and enter an incorrect password. The form should return after about 20 seconds. Restart and verify that A still works.
3. **Temporary and replacement networks:** Join B with **Use once**. On reboot the board should still connect to A. Hold the top of the screen for three seconds, then save B. Verify that it reconnects to B on reboot, that a disconnect closes the mic, and that factory network keys remain unchanged.
4. **Authentication:** Use a token-required project and issue separate tokens for two UIDs in one channel. Invalid tokens, expired tokens, a different channel, or swapped UID-bound tokens must not produce a working session. [Refresh the tokens](rtc.md) and confirm recovery. Test App ID only in a separate project that explicitly allows it.
5. **Pairing and preview:** Import and save the pairing on the Mac. Quit and reopen Bridge to check Keychain access and board selection. Voice-only mode must not capture the screen. With the preview enabled, look for `WAIT MAC` → `TAP TO TALK` and serial messages containing `JPEG displayed`. The `rejected` counter should not increase.
6. **Two displays:** Hide private content on both screens. Allow the second display, enable Smart follow (`智能跟屏`), then move the foreground window from the built-in display to the external one and back. Moving only the pointer should not switch screens. Tap to start and switch displays hands-free. After more than 30 seconds, ask the voice app to repeat a few digits. Verify that they match, tap again to mute and check that the preview continues. Disconnect while live and verify that reconnecting does not reopen the mic. Stop the voice app and quit Bridge. Check that the previous default input is restored.
