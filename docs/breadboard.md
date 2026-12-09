# Upstream bread-compact-wifi Base wiring

Pinned upstream `main/boards/bread-compact-wifi/config.h` is authoritative.
SSD1306 SDA=41, SCL=42, address=0x3c. Up=40, Down=39, OK=47, Back=0; inputs are active low.
The two variants select 128×32 and 128×64 respectively. Default Base builds use ESP32-S3,
16 MiB flash and octal PSRAM. Audio and other original peripherals remain in the Xiaozhi App.
These adapters have been compiled with IDF 6.0.2; physical validation is still required.
Base saves shared network configuration after setup. The Xiaozhi App reads it and
initializes its own connection after reboot; a live connection is not shared.
See [中文](breadboard.zh-CN.md) and the [business tree](business-tree.zh-CN.md).
