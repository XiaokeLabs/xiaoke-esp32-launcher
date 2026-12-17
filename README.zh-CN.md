# 小壳启动器

简体中文 · [English](README.md)

小壳启动器可在同一块 ESP32 板上安装、切换和更新固件，源码开放。将设备登记到[小壳 Hub](https://xiaoke.click/) 后，可以浏览并安装适配该板型的固件。

## 板型支持

源码已适配 **193 个板型变体**，覆盖 ESP32、ESP32-C3、ESP32-C5、ESP32-C6、ESP32-S3、ESP32-S31 和 ESP32-P4。其中 189 个对应虾哥小智的上游板型，另有 3 个小壳版和本地变体 `esp-vocat-v1.0`。 [虾哥小智 GitHub · 78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32)

刷机前请按完整板型 code 核对屏幕、硬件版本和 Flash 容量。已发布固件以 Hub 刷机页为准。 [完整板型清单与操作说明](docs/device-ui/boards.zh-CN.md) · [Hub 刷机页](https://xiaoke.click/tools/web-flasher/)

## 来源与致谢

- **虾哥小智 · `78/xiaozhi-esp32`**。感谢虾哥小智及其贡献者公开板级实现。小壳启动器从该项目移植了部分板型的引脚配置、屏幕初始化参数和驱动，并使用了设备登记数字语音。具体来源、提交和许可证见 [NOTICE](NOTICE)。 [虾哥小智项目](https://github.com/78/xiaozhi-esp32)
- **`bmorcelli/Launcher`**。感谢 bmorcelli 和 Launcher 的贡献者。我们在调研 ESP32 固件切换、在线固件目录和 Wi-Fi 密码落盘前的软件加密时参考了这个项目。 [Launcher 项目](https://github.com/bmorcelli/Launcher)

## 安装和使用

1. 打开[刷机页](https://xiaoke.click/tools/web-flasher/)，选择与实物匹配的板卡型号、启动器、语言和主题。
2. 用 USB 连接设备，刷入启动器刷机包。全量刷机会清除设备上已有的固件和设置。
3. 用手机加入屏幕显示的热点。如有配网二维码，可直接扫码。若配网页没有弹出，打开 `http://192.168.4.1/`。连上 Wi-Fi 后，如有登记二维码，可扫码登记。也可登录小壳 Hub，在「我的设备 → 登记设备」手动输入六位登记码。核对账号和登记码后确认。
4. 在设备上浏览并安装固件。按键操作和局域网安装见[使用教程](https://xiaoke.click/docs/)。

### 再次启动与更换网络

启动器会先联网，检查登记状态和可用更新。检查期间按键和触控无效。若连接失败，仍可打开已安装的固件。要更换网络，在「系统信息」中选择「重配 Wi-Fi」。一页模式下，这个入口在本机列表末尾。[Wi-Fi 配网说明](docs/wifi-provisioning.zh-CN.md)

有新版时，选择「更新启动器」或「返回」。返回后，本次开机不会自动安装该版本，仍可手动更新。[启动器更新说明](docs/core-update.zh-CN.md)

## 从源码构建

安装并激活 [SDK 锁定文件](contracts/sdk-lock.json)指定的 ESP-IDF 版本。构建时使用 `--list` 列出的完整板型 code。

```sh
python3 scripts/build_board.py --list
python3 scripts/build_board.py bread-compact-wifi --language zh-CN --theme mono --release-version 1.3.46
./host_test/run.sh
python3 scripts/validate_base_board_matrix.py
```

用 `--list-combinations` 查看板卡型号、语言和主题组合。启动器刷机包 `factory/full.bin` 用于首次安装和全量恢复，启动器更新包 `base.bin` 用于在线更新。发布到 Hub 时，使用该发布对象的启动器 code 构建，具体操作见[发布教程](https://xiaoke.click/docs/develop.html#base-files)。

## 参与开发

- [逐板操作说明](docs/device-ui/index.zh-CN.md)
- [板型移植指南](docs/board-porting.zh-CN.md)
- [固件安装协议](docs/install-protocol.zh-CN.md)
- [贡献指南](CONTRIBUTING.zh-CN.md)

启动器按 [MIT 许可证](LICENSE)发布。第三方组件和素材的许可证见 [NOTICE](NOTICE)。
