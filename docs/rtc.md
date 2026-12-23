# RTC pairing and token authentication

[Agora Bridge](../README.md) · **English** · [简体中文](rtc.zh-CN.md)

Use the same App ID and channel on both endpoints, but assign a **different UID to each**. Choose the channel and both UIDs before issuing any tokens. The Mac and the board each need only their own RTC token.

## Choose an authentication mode

- **`token` (default, recommended):** Create a project with **App ID + Token** in [Agora Console](https://console.agora.io/) or [Shengwang Console](https://console.shengwang.cn/). Enabling a certificate does not by itself guarantee that App ID-only joins have been disabled. For an existing project, upgrade both endpoints before tightening the [project settings](https://docs.agora.io/en/introduction/projects). See also [Shengwang authentication settings (Chinese)](https://docs.shengwang.cn/introduction/user-guides/manage-authentication).
- **`app_id_only`:** Use only in an isolated test project that explicitly allows joins without a token. Leave both token fields empty. A random channel and a UID check are not authentication. Bridge does not retry a failed token login with an empty token.

## Generate a matching pair

Run this in an interactive terminal at the repository root. The examples use `config.local.yaml` by default. For the [Mosaico workflow](mosaico.md), use `python3 tools/setup.py --init --config mosaico.local.yaml` instead. Do not repeat `--init` for an existing file.

```sh
python3 tools/setup.py --init
```

1. Select the board and enter the App ID and authentication mode. Use a separate random channel for each board. A channel name must contain 1–63 ASCII letters, digits, periods, underscores, or hyphens. Leave the prompt blank to generate one. If you already have tokens, enter the channel they were issued for.
2. In token mode, leave the wizard open when it displays the channel and the two UIDs. Both UIDs must be distinct nonzero unsigned 32-bit integers. To use custom UIDs, edit a private copy of [config.example.yaml](../config.example.yaml) as described in the [quick start](../README.md). In a manually edited file, `channel: auto` works only in App ID-only mode. The tool writes the generated name back to the file on the first run.
3. Obtain the tokens using one of the methods below. Paste the Mac token at the Mac prompt and the device token at the device prompt. In YAML the mapping is `mac_uid → mac_token` and `device_uid → device_token`.

**Never enter an App Certificate, REST secret, or Wi-Fi password into the pairing file or either token prompt.** The tool checks RTC token format only (prefix `006` or `007`, 32–512 bytes). The RTC service checks the signature, identity, channel, and expiration.

### Temporary tokens for a bench test

- In [Agora Console](https://docs.agora.io/en/introduction/account), open the project's **Manage credentials → Generate Temp Token** dialog. If it requests a channel and RTC UID, generate one token per UID using the same channel.
- In [Shengwang Console (Chinese)](https://docs.shengwang.cn/realtime-media/rtc/build/setup-and-access/enable-service), choose **Overview → Temporary token generator → Add product → RTC**. Enter the same channel. The temporary token in this flow is valid for 24 hours.

Only reuse a temporary token on both endpoints if you have confirmed that it is **not bound to a UID**. Such a token cannot distinguish the two endpoints. Check the expiration shown by your console.

### Separate tokens from a trusted server

Authenticate the user or device on your server. Resolve the channel and UIDs from an authorized pairing instead of accepting arbitrary values from the caller. Keep the App Certificate on the server.

Issue two short-lived AccessToken2 tokens, for example by calling `build_token_with_uid` once per UID. Grant the permissions each side needs: the board publishes microphone audio and the Mac can publish video. A subscriber-only role cannot publish. Return each token only to its intended endpoint.

- [Deploy a token server and choose a token builder](https://docs.agora.io/en/realtime-media/rtc/build/authenticate-users/deploy-token-server)
- [Official Python 3 RtcTokenBuilder2 sample](https://github.com/AgoraIO/Tools/blob/master/DynamicKey/AgoraDynamicKey/python3/sample/RtcTokenBuilder2Sample.py)
- [Token authentication and language examples (Chinese)](https://docs.shengwang.cn/realtime-media/rtc/build/setup-and-access/token-authentication)
- [RTSA Lite join and renewal APIs (Chinese)](https://docs.shengwang.cn/api-reference/rtsa/c/agora-rtc-api-8h)

## Renew a pairing

This version warns about expiring tokens but does not include a token server or automatic renewal. For errors `109`, `110`, or `115`, check the project, channel, UIDs, tokens, and expiration. Do not paste live credentials into logs or issues.

```sh
# Keep the channel, UIDs, board, and video settings. Replace just the tokens.
python3 tools/setup.py --refresh
python3 tools/build.py firmware
```

If you used `mosaico.local.yaml`, run these commands **instead** in the ESP-IDF 6.1.1 environment:

```sh
python3 tools/setup.py --refresh --config mosaico.local.yaml
python3 tools/build.py firmware --board esp-mosaico --config mosaico.local.yaml
```

Follow the [ESP-Mosaico dual-OTA guide](mosaico.md#before-any-write) or the [CoreS3 / AD35-S3 guide](firmware.md) to update the application partition, then reimport the new `mac.agorapair` on the Mac. Replacing only the Mac token does not fix an expired device token.

For multiple boards, use separate files such as `--config cores3.local.yaml`, `--config ad35.local.yaml`, and `--config mosaico.local.yaml`. Pass the matching option to `tools/setup.py --init`, `tools/setup.py --refresh`, and `tools/build.py firmware`. Generating another pairing for the same board type replaces that type's local build inputs. The Mac stores separate CoreS3, AD35-S3/custom, and [ESP-Mosaico](mosaico.md) profiles. Legacy CoreS3 pairings are read-only.

## Files to keep private

| Location | Contents |
|---|---|
| `*.local.yaml` | Credentials for both endpoints. Restrict access to the owner (`chmod 600`). |
| `build/private/<board>/mic_local.h` | Shared settings and the device's token. |
| `build/private/<board>/mac.agorapair` | Plaintext import file with pairing settings, video preset, and Mac token. |
| Mac user settings | A reference to the Mac token in Keychain. If the app cannot read it, the connection stops. |
| `build/fw-*/` | Firmware and intermediate files that contain device credentials. |

Do not commit or upload these files, full flash backups, raw serial logs, or screenshots containing credentials.
