# XiaoKe Launcher

English · [简体中文](README.zh-CN.md)

XiaoKe Launcher is an open-source ESP32 launcher. Install and update firmware, and switch between builds on one board. Register the device with [XiaoKe Hub](https://xiaoke.click/) to browse and install firmware for its exact board.

## Board support

The source includes ports for **193 board variants** across ESP32, ESP32-C3, ESP32-C5, ESP32-C6, ESP32-S3, ESP32-S31, and ESP32-P4. This includes 189 variants with matching board codes in upstream Xiaozhi ESP32, three XiaoKe variants, and the local `esp-vocat-v1.0` variant. [Xiaozhi ESP32 on GitHub · 78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32)

Before flashing, use the exact board code to check the display, hardware revision, and flash capacity. The Hub web flasher lists available firmware. [Full board list and controls](docs/device-ui/boards.en.md) · [Hub web flasher](https://xiaoke.click/tools/web-flasher/)

## Sources and acknowledgments

- **Xiaozhi ESP32 (`78/xiaozhi-esp32`)**. Thanks to the Xiaozhi contributors for publishing their board implementations. XiaoKe Launcher incorporates board pin configurations, display initialization parameters, selected drivers, and device registration digit recordings from this project. The source revision and license details are in [NOTICE](NOTICE). [Xiaozhi ESP32](https://github.com/78/xiaozhi-esp32)
- **`bmorcelli/Launcher`**. Thanks to bmorcelli and the Launcher contributors. We consulted this project while researching ESP32 firmware switching, online firmware catalogs, and software encryption of saved Wi-Fi passwords. [Launcher](https://github.com/bmorcelli/Launcher)

## Install and use

1. Open the [web flasher](https://xiaoke.click/tools/web-flasher/) and select the exact board model, launcher, language, and theme.
2. Connect the board over USB and write the launcher flash package. Full flashing erases existing firmware and settings.
3. Join the displayed hotspot with your phone. Scan the Wi-Fi QR code if shown. If the setup page does not appear, open `http://192.168.4.1/`. Once online, scan the registration QR code if shown, or sign in to XiaoKe Hub and enter the six-digit code under **My devices → Register device**. Check the account and code before confirming.
4. Browse and install firmware from the device. For on-device controls and local installation, see the [user guide](https://xiaoke.click/docs/).

### Restarting and changing networks

At startup, the launcher connects to the network and checks registration and available updates. It ignores button presses and touch input during these checks. If the connection fails, you can still open installed firmware. To switch networks, select **System information → Change Wi-Fi**. In one-page mode, look at the end of the installed firmware list. [Wi-Fi setup](docs/wifi-provisioning.md)

When an update is available, select **Update Launcher** or **Back**. Choosing **Back** prevents automatic installation of that version until the next restart. You can still install it manually. [Launcher updates](docs/core-update.md)

## Build from source

Install and activate the ESP-IDF revision in [the SDK lock](contracts/sdk-lock.json). Use the board code shown by `--list`.

```sh
python3 scripts/build_board.py --list
python3 scripts/build_board.py bread-compact-wifi --language en --theme mono --release-version 1.3.46
./host_test/run.sh
python3 scripts/validate_base_board_matrix.py
```

Use `--list-combinations` to see board, language, and theme combinations. `factory/full.bin` is for initial flashing and recovery. `base.bin` is the launcher update package. For Hub publication, use the launcher code associated with your release and follow the [publishing guide](https://xiaoke.click/docs/develop.html#base-files).

## Develop

- [Board controls](docs/device-ui/index.en.md)
- [Board porting](docs/board-porting.zh-CN.md)
- [Firmware installation protocol](docs/install-protocol.zh-CN.md)
- [Contributing](CONTRIBUTING.md)

The launcher is licensed under the [MIT License](LICENSE). See [NOTICE](NOTICE) for third-party components and assets.
