# 240×240 ST7789 面包板测试板

使用 GOOUUU ESP32-S3-CAM N16R8 和无触屏的 240×240 ST7789。下表列出 OV2640 摄像头与板载 TF 卡共用时的接线。

## 实物接线

按 GOOUUU ESP32-S3-CAM N16R8 原理图和小智上游引脚复核。摄像头排线和 TF 卡座使用板载连接。果云的拍摄教程在同款板上使用 1-bit SDMMC 将照片保存到 TF。

| 模块 | 接线 |
| --- | --- |
| ST7789 | SCL GPIO19，SDA GPIO20，RES GPIO21，DC GPIO47，CS GPIO45，BLK 接 3V3 常亮。 |
| INMP441 | SCK GPIO2，WS GPIO1，SD GPIO42，L/R 接 GND。 |
| MAX98357A | BCLK GPIO2，LRC GPIO1，DIN GPIO41，SD/SD_MODE 接 3V3，GAIN 接 GND。 |
| 外接常开触点开关 | 上键 GPIO3，下键 GPIO46，BOOT 副键 GPIO14。各开关另一端接 GND。 |
| 板载 BOOT 与 RST | BOOT GPIO0，RST 为芯片复位。 |
| OV2640 | SIOD/SIOC 为 GPIO4/5，VSYNC/HREF/XCLK/PCLK 为 GPIO6/7/15/13，D0 至 D7 为 GPIO11/9/8/10/12/18/17/16。 |
| TF 卡座 | 1-bit SDMMC。CMD GPIO38，CLK GPIO39，DAT0 GPIO40。 |
| 供电 | 屏幕、麦克风、功放使用 3V3，所有 GND 共地。 |

GPIO46 只接按下通地的开关，内部上拉在固件启动后开启。串口刷机使用板上标记 **TTL** 的 USB-C 口。GPIO19/20 接屏幕并与 OTG 口共用。板载 BOOT 和 GPIO14 在 Core 与小智中使用同一套操作。

麦克风与功放共用 GPIO2/1 的 BCLK/WS，Core 和小智使用 16 kHz 标准 I²S 全双工，每帧为两个 32 位时隙。从正面看，显示比上一版顺时针转过 90°，与面板原始方向相差 180°。构建目标使用 16 MiB Flash 和八线 PSRAM。

### 屏幕方向与地址窗口

| 阶段 | X/Y 交换 | X 镜像 | Y 镜像 | 绘制偏移（X, Y） |
| --- | --- | --- | --- | --- |
| 历史正常配置（Core `c290534`、`7caa3ae`，小智 `8cfe536`） | 开 | 开 | 关 | (0, 0) |
| 上次旋转后出现裁切的配置 | 关 | 开 | 开 | (0, 0) |
| 顺时针 90°，补齐地址窗口 | 关 | 开 | 开 | (0, 80) |

ST7789 的显存是 240×320，面板实际显示 240×240。关闭 X/Y 交换并打开 Y 镜像后，可见窗口使用行地址 80–319。Core 和 App 在 LCD 驱动层统一设置这一偏移，应用继续以 240×240 原生坐标绘制。小智的 LVGL 坐标偏移保持为零。

小智的 OV2640 使用 10 MHz XCLK，采集 320×240 RGB565 图像供屏上预览。TF 以 1-bit SDMMC 挂载到 `/sdcard`。挂载失败时继续启动，关闭自动格式化。旧接线的固件占用 TF 引脚，刷机时选用新接线版本。

联调时检查 OV2640 预览、I²S 录放音、TF 卡读取、按键按下与松开事件，以及离线返回启动器。

屏幕显示异常时，断电后检查 LCD 的 SDA 到 GPIO20 的连通性及 BLK 供电。恢复供电后观察实际画面，SPI 发送成功只能确认发送端完成传输。

[果云同款板拍摄与 TF 教程](https://blog.csdn.net/m0_60853221/article/details/148496362) · [ST7789 模块背光引脚说明](https://www.icbanq.com/icdownload/V2_DATA/ICBShop/Board/202111/65d36bf92e23475d8582fc798ea4310f.pdf) · [ESP-IDF I²S 全双工](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/i2s.html#full-duplex) · [INMP441 数据手册](https://invensense.tdk.com/wp-content/uploads/2015/02/INMP441.pdf) · [MAX98357A 数据手册](https://www.analog.com/media/en/technical-documentation/data-sheets/MAX98357A-MAX98357B.pdf) · [ESP-IDF SDMMC 上拉要求](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/sd_pullup_requirements.html)

[小智上游 S3-CAM 引脚定义](https://github.com/78/xiaozhi-esp32/blob/main/main/boards/bread-compact-wifi-s3cam/config.h) · [ESP32-S3 串口下载模式](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html#gpio46)
