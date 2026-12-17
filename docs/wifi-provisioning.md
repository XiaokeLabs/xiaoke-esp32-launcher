# Wi-Fi setup and launcher language

[简体中文](wifi-provisioning.zh-CN.md)

## Set up Wi-Fi from a phone

1. The launcher shows setup instructions when it has no saved networks. To change networks, select **System information → Change Wi-Fi**. In one-page mode, look at the end of the installed firmware list.
2. Join the open hotspot shown on the device. If the setup page does not open automatically, visit `http://192.168.4.1/`. Select the Wi-Fi network you want to use and enter its password.
3. Wait for the success page on your phone. If the connection or save fails, retry on the same form. Select **Back** on the device to use it offline while the phone continues setup on the same hotspot.

Once connected, the launcher checks registration. Registered devices receive the [launcher update](core-update.md) result in the same response.

## Reconnect at startup

The launcher ignores buttons and touch input during startup checks. RST still resets the device. If all saved networks fail, you can open installed firmware offline. The launcher waits five seconds after each failure before retrying in the background. Opening the setup hotspot pauses those attempts.

- With one saved network, the launcher tries the last successful channel first. It can scan other channels if the router changes channels.
- With multiple networks, it scans once and tries them in saved priority order.
- Only an expired authentication exchange triggers an immediate retry at startup, up to five retries on that network. If the access point is missing or rejects authentication, the launcher moves to the next network.

## Save and share network settings

The launcher stores up to ten networks in `wifi/profiles`. Changes to the order and deletions persist across restarts. Advanced settings control transmit power, BSSID retention and power saving.

After a successful connection, the launcher saves the settings and updates the `xiaoke_net` handoff. The hotspot closes after the success page calls `/exit`. The launcher uses software AES-GCM to encrypt saved profiles and the Wi-Fi password in the handoff. The key derives from a firmware seed and the device's factory MAC address. Once you approve sharing, firmware receives the fields requested by its install configuration.

## Choose a language and build

Each launcher build uses one display language. The setup page defaults to that language. You can change the page language independently on your phone. The first command lists available board, language and theme combinations.

```sh
python3 scripts/build_board.py --list-combinations
python3 scripts/build_board.py bread-compact-wifi-lcd-st7735-80x160-3key --language zh-CN --theme light
```

Use the launcher flash package `factory/full.bin` for initial installation and full recovery. Use the launcher update package `base.bin` for online updates. Match the language and theme to the file in Hub. See the [publishing guide](https://xiaoke.click/docs/develop.html#base-files).

## Portal sources and verification

The portal is based on [78/esp-wifi-connect 3.3.1](https://github.com/78/esp-wifi-connect/tree/cc103899ea8199b0fbf18c9b6e65152d9a92091e), the component pinned by XiaoZhi. Local changes render saved SSIDs as plain text and align light and dark surfaces and control sizes with Hub. The device serves the language selector, network lists, advanced settings, connection progress and success page offline. `main/network/wifi_portal/SOURCE.json` records the source, changes and file hashes.

After editing the pages, run `python3 scripts/compress_wifi_portal.py`, then use `python3 scripts/compress_wifi_portal.py --check` to verify the embedded gzip files. The device serves them with `Content-Encoding: gzip`.

Install the development dependencies in [host_test/wifi_portal](../host_test/wifi_portal) and run `npm test`. The browser tests exercise the launcher's request handlers and storage code with simulated radio and NVS operations. They cover failed connections, retries, saving settings and exiting in each language. On hardware, set up Wi-Fi with a phone and restart the device to check reconnection and registration.
