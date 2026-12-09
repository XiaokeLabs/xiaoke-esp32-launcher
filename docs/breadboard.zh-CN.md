# 上游 bread-compact-wifi 的 Base 接线

对应固定上游 commit 的 `main/boards/bread-compact-wifi/config.h`，不使用旧的自定义 breadboard profile。
Base 只初始化 SSD1306 屏幕和菜单按键，小智 App 保留上游麦克风、扬声器和灯的配置。

| Base 功能 | GPIO / 接线 |
| --- | --- |
| SSD1306 SDA / SCL | 41 / 42，I2C 地址 0x3c |
| 上 / 下 | 40 / 39，低电平有效 |
| OK（原触摸模块数字输出） | 47，低电平有效 |
| 返回/系统菜单 | 0，按住三秒 |
| OLED 分辨率 | bread-compact-wifi 为 128×32；bread-compact-wifi-128x64 为 128×64 |

当前 Base 默认构建使用 ESP32-S3、16 MiB Flash、八线 PSRAM。
必须核对实际模块规格和上游接线；其他屏幕控制器及 4G 板卡不是该驱动的别名。
两种变体均已用 IDF 6.0.2 完成编译。菜单为英文，中文错误见串口日志。屏幕、按键和网络效果取决于具体模块。

首次刷写：`./scripts/flash_base.sh <串口> <精确variant> 16`。
Base 配网后保存共享网络配置；小智 App 启动后读取配置并自行建立连接。
共享的是配置而非存活连接，切换固件需要重新初始化网络驱动。
