# ST7735 80×160 面包板：接线与烧录

精确板型是 `bread-compact-wifi-lcd-st7735-80x160`。
这是按这块硬件新增的本地变体，不是把原来的 240×320 面包板包改名。
Core 和小智的软件包已经完成编译和安装合同校验。屏幕、音频和联网效果取决于实际接线和模块。`hardware_verified` 保持 false。

## 1. 硬件与接线

开发板为 44 针、双 Type-C 的 ESP32-S3 N16R8（16 MiB Flash、8 MiB PSRAM）。
麦克风 ICS43434，功放 MAX98357A，屏幕为 0.96 寸、80×160、ST7735、8 针 SPI IPS TFT。
资料中的 “7PIN”“OLED” 与 8 针定义冲突，不据此改用 OLED 驱动。
屏幕模块外形约 30×24 mm，显示区域约 10.8×21.696 mm；尺寸不决定控制器 RAM 偏移。

**断电接线；下表数字是芯片 GPIO 号，不是排针顺序。** 所有模块共地。

| 模块 | 标注引脚 | 开发板连接 |
|---|---|---|
| 屏幕 | GND / VCC | GND / 3V3 |
| 屏幕 | SCL / SDA | GPIO21 / GPIO47（SPI SCK/MOSI，非 I²C） |
| 屏幕 | RES / DC / CS / BLK | GPIO45 / GPIO40 / GPIO41 / GPIO42 |
| ICS43434 | GND / VDD | GND / 3V3 |
| ICS43434 | SCK / WS / SD | GPIO5 / GPIO4 / GPIO6 |
| ICS43434 | L/R | GND，选择左声道 |
| MAX98357A | GND / VIN | GND / 合适的 5V 供电，按模块规格 |
| MAX98357A | BCLK / LRC / DIN | GPIO15 / GPIO16 / GPIO7 |
| MAX98357A | GAIN / SD | 使用该模块默认配置；确认 SD 未被拉低关机 |
| 扬声器 | 两根线 | 功放输出 “+”“−”；不能把 “−” 接 GND |
| 开发板 | BOOT | GPIO0，Core 单击选下一项、双击执行、长按开关语音；App 连续按住 3 秒退出 |

ICS43434 不能供 5V，信号均用 3.3V 逻辑。不要同时把外部 5V 与 USB 电源直接并联。
扬声器从低音量开始，供电必须能承受功放峰值电流。保留 USB GPIO19/20 不作上述外设连接。

固件使用横屏逻辑 160×80、SPI 20 MHz、BLK 高电平亮。初始旋转后偏移 (1,26)、BGR、反色开启。
供应商资料未给出 RAM 原点、扫描方向和色序，这三个参数要在首次点亮时核对。
若画面偏移、红蓝颠倒或反色，保留照片和完整启动日志，再同步修改 Core 与 App 自己的板级配置并重新构建。
不能只把网页上报的 board 名字改掉。

## 2. 构建

在本仓库激活锁定的 ESP-IDF 后执行 `python3 scripts/build_board.py <board-id> --release-version <version>`。工厂完整包在 `dist/<board>/<flash>mb/factory/`，更新包在同板目录。`dist/` 不进入版本库。不要把构建机绝对路径写进文档或提交。

小智、NES 和街机各自在自己的仓库里构建。用 `shasum -a 256` 核对刚刚生成的文件。完整恢复镜像从地址 0 写入并覆盖整片 Flash；它不是只写 factory 的 OTA 镜像。安装器按实际池分配 App 和资源，不能把下载包大小当成安装后占用，也不能把 App 包当成整片首装固件烧录。

## 3. 设备访问的服务地址

当前 Core 编译默认服务地址为 `https://xiaoke.click`，来自 `CONFIG_OTA_BASE_URL`。
若设备要访问其它域名，先改这个配置并重新构建。把文件上传到另一个站点不会改变已经写进固件的地址。
服务器需要可信的 HTTPS/WSS 证书、设备配对和 `/api/v1/device/voice`，以及可用的 ASR/LLM/TTS 配置。
设备只保存配对令牌，不保存云供应商密钥。

小智 App 的聊天配置服务是另一项配置：`CONFIG_XIAOZHI_CONFIG_URL` 当前为
`https://api.tenclass.net/xiaozhi/ota/`，用于读取激活和聊天协议配置。
它不代表 App 自行升级固件或资源。上传 App 到 xiaoke.click 不等于把小智聊天服务迁到同一台主机。
若使用自建小智服务，需另外确认配置地址、激活和聊天协议。

## 4. 烧录与安装

首次验收自建基座时，先在「基座 Full BIN」上传 `factory/full.bin`，再到[刷机页](https://xiaoke.click/tools/web-flasher/)选中已发布的对应镜像。烧录从地址 0 写入，会清除已安装的应用和设置。

要在保留应用的情况下验收升级，在「基座 OTA BIN」上传更高版本的合并包 `base.bin`，登记版本须与 BIN 内嵌版本一致。已登记设备按板型、基座、语言和主题获取更新。应用包的上传步骤写在每个应用仓库的 README。

1. 用桌面 Chrome 打开上面的烧录页，选择精确板型 `bread-compact-wifi-lcd-st7735-80x160`。不要改选 240×320 或 C3 板。
2. 用数据线连接开发板。关闭其它占用串口的程序，在浏览器的设备选择框里授权实际端口。
3. 双 USB 口可能分别是原生 USB 和串口桥。先在系统里确认实际设备，再安装对应驱动。
4. 若无法进入下载模式，按住 BOOT，点按 RESET/EN，再松开 BOOT，然后重新选择串口。
5. 等待写入和校验结束，再按页面提示重启。中断后用同一份完整包恢复。
6. 关闭网页串口后，再打开终端串口日志。记录芯片、Flash/PSRAM、board、版本、错误和重启原因。

浏览器权限框需要用户手势和设备授权。[Chrome Web Serial 说明](https://developer.chrome.com/docs/capabilities/serial)。
下载模式参考 [Espressif 串口文档](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/establish-serial-connection.html)。

## 5. 第一次上电要核对的行为

1. 核对 16 MiB Flash、8 MiB PSRAM 和精确 board。画面不亮时先检查供电、BLK、RESET 和 SPI 接线。
2. 检查文字、选中行和列表滚动。160×80 的「小壳」内单击选下一项、末项后回到首项，双击执行当前项。选中「返回」后双击退出当前流程。
3. 按屏幕指引连接 `XiaoKe-XXXX` 开放热点，无需热点密码。打开 `192.168.4.1`，配置 2.4 GHz Wi-Fi。
4. 在网页账户绑定设备，完成配对后再安装本板的小智包，并完成小智聊天服务自己的激活。
5. 小智运行时按住 BOOT 三秒，应回到 Core。网络、配对和安装记录应保留。
6. 登记后在「小壳」长按 BOOT 开启连续语音。听到就绪提示后说话，再次长按 BOOT 结束语音。
7. 一份软件包通过构建，不表示后续更高版本的升级已经在这块板上完成。升级包必须是同一板型，并且版本高于当前基座。
