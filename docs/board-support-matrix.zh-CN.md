# Base 与 App 板卡支持矩阵

板卡身份使用锁定上游的精确 `build.name`。同目录的不同屏幕、硬件修订和容量变体分别构建。

## 范围与完成度

| 项目 | 数量 | 说明 |
| --- | ---: | --- |
| 上游 board 家族 / 精确变体 | 165 / 200 | 锁定 commit 的目录与构建身份 |
| 锁定 IDF 6.1 可选变体 | 200 | SDK资格不等于已编译 |
| 具备显示、输入、网络条件的候选 | 189 | 已逐项审阅，三个 S31 已进入6.1移植验证 |
| 用户硬件本地变体 | 1 | S3 N16R8、ST7735 80×160、ICS43434、MAX98357A |
| Core 有实际适配源码 | 190 | 上游189＋本地1；均为已实现的软件端口 |
| 历史6.0.2完整构建及恢复记录 | 186 | 不能作为6.1全板证据 |
| 仍需移植的 6.0.x 候选 | 0 | 当前锁定上游中其余硬件候选均已有源码端口 |
| 6.1迁移中的S31 | 3 | 真实构建和包验证见SDK迁移记录 |
| 无可用显示的正式排除变体 | 11 | 证据记录在候选审阅清单，非 SDK 阻塞 |
| 已完成实机验收 | 0 | 没有伪造硬件证据 |

范围审计来自 `catalog/base-board-candidates.json`，由
`scripts/analyze_base_eligibility.py --upstream-root <checkout>` 生成。
它是源码信号审计，不能证明屏幕已点亮或交互已达标。无屏/输入不足的正式排除需要手册、
原理图或实物证据；缺失移植、电源驱动或网络驱动属于待完成工作，不是硬件排除条件。

构建记录在对应的 `build/idf-6.1/<variant>/<flash>mb/base-build.json`。实机验收按目标板和构建版本记录。

每个已登记端口都通过 `scripts/validate_base_board_matrix.py` 的统一契约检查：`screen`
精确记录宽高和方向，`controls` 记录触摸、键盘或按键形态及 App 退出 GPIO/原生触摸或 ADC 退出，`network`
固定使用 `xiaoke_net/nvs` 交接，`power` 记录上电输出，`base_ui_flow` 覆盖商店、筛选排序、
详情、安装、卸载、配网、Base 更新、factory 恢复和 App 返回。缺少这些信息的板卡不会因为
“能编译”而进入 Base 目录。

官方 v6.0.3 仍不包含 ESP32-S31 目标，核对依据与解除条件见[SDK 阻塞记录](sdk-target-gaps.zh-CN.md)。

## 新增本地端口验证

`bread-compact-wifi-lcd-st7735-80x160`为本地用户硬件，不修改锁定上游200变体统计。
[接线与烧录](first-device-acceptance.zh-CN.md)列出接线和首次点亮时要核对的项目。

## 集合关系

```text
H = 硬件能承载 Base 完整业务的候选
C = Core 已有真实适配源码的集合
B = C ∩ 锁定 IDF 6.1 构建通过 ∩ Base 全业务实机验收通过
A_app = B ∩ 本 App 能完成资源、业务、网络交接和退出验收
A_app ⊆ B ⊆ H
```

候选资格不要求小智音频硬件，也不依赖小智聊天业务能否运行。一个板可以支持 Base 和其它
App，但不能支持小智。SDK 需要较新版本的硬件候选仍保留在范围中，Base 当前构建 SDK 已同步锁定的 release/v6.1。

Core 的 `catalog/base-boards.json` 是实现矩阵，不是正式发布认证表。`status=implemented`
表示有源码；不能解释为完成全业务或硬件可刷。App 构建从 Core 导出矩阵继承同一 Flash/退出键，
发布时还需满足 `A_app` 条件。Hub 按实际发布的 Base/App artifact 匹配对应板卡与版本，
不增加固定“三块板”或其它型号限制。

## 当前实际适配源码

屏幕总线/参数、触摸方向、供电和本板输入留在各自目录。共用传输和正式业务菜单不会携带
聊天/录音/合集调度器。交互和验收规则见[板级体验](board-experience.zh-CN.md)。

| 精确 variant | 显示 | 输入 | Flash / PSRAM |
| --- | --- | --- | --- |
| `ai-passport` | st7789-240x320 | adc-three-key | 8MB / none |
| `aipi-lite` | st7789-128x128 | ok-and-back-buttons | 16MB / oct |
| `atk-dnesp32s3` | st7789-320x240 | single-button-gesture | 16MB / oct |
| `atk-dnesp32s3-box` | st7789-i80-320x240 | single-button-gesture | 16MB / oct |
| `atk-dnesp32s3-box0` | st7789-240x240 | three-button | 16MB / oct |
| `atk-dnesp32s3-box2-4g` | st7789-i80-240x320 | expander-and-gpio-buttons | 16MB / oct |
| `atk-dnesp32s3-box2-wifi` | st7789-i80-240x320 | expander-and-gpio-buttons | 16MB / oct |
| `atk-dnesp32s3-box3` | st7789-320x240 | expander-and-gpio-buttons | 16MB / oct |
| `atoms3-echo-base` | gc9a01-128x128 | single-button-gesture | 8MB / none |
| `atoms3r-echo-base` | gc9a01-128x128 | single-button-gesture | 8MB / oct |
| `atoms3r-echo-pyramid` | gc9a01-128x128 | single-button-gesture | 8MB / oct |
| `bread-compact-esp32` | ssd1306-128x64 | buttons | 4MB / none |
| `bread-compact-esp32-128x32` | ssd1306-128x32 | buttons | 4MB / none |
| `bread-compact-esp32-lcd` | st7789-240x240 | three-button | 4MB / none |
| `bread-compact-ml307` | ssd1306-128x32 | buttons | 16MB / oct |
| `bread-compact-ml307-128x64` | ssd1306-128x64 | buttons | 16MB / oct |
| `bread-compact-nt26` | ssd1306-128x32 | four-button | 16MB / oct |
| `bread-compact-wifi` | ssd1306-128x32 | four-button | 16MB / oct |
| `bread-compact-wifi-128x64` | ssd1306-128x64 | four-button | 16MB / oct |
| `bread-compact-wifi-lcd` | st7789-240x320 | single-button-gesture | 16MB / oct |
| `bread-compact-wifi-s3cam` | st7789-240x320 | single-button-gesture | 16MB / oct |
| `chd-esp32s3-box` | st7789-320x240 | ok-and-back-buttons | 16MB / oct |
| `chd-esp32s3-box-lcd35` | st7796-480x320 | ok-and-back-buttons | 16MB / oct |
| `chd-esp32s3-eye` | st7789-240x240 | single-button-gesture | 16MB / oct |
| `cyber-vocat-v2.0` | st77916-360x360 | touch-and-button | 16MB / oct |
| `cyber-vocat-v2.1` | st77916-360x360 | touch-and-head-sensor | 16MB / oct |
| `df-k10` | ili9341-240x320 | expander-two-key | 16MB / oct |
| `du-chatx` | st7789-128x160 | single-button-gesture | 16MB / oct |
| `eda-robot-pro` | ssd1306-128x64 | buttons | 16MB / oct |
| `eda-tv-pro` | st7789-240x240 | three-button | 16MB / oct |
| `electron-bot` | gc9a01-240x240 | single-button-gesture | 16MB / oct |
| `esp-box` | ili9341-320x240 | single-button-gesture | 16MB / oct |
| `esp-box-3` | ili9341-320x240 | single-button-gesture | 16MB / oct |
| `esp-box-lite` | ili9341-320x240 | adc-keypad-and-button | 16MB / oct |
| `esp-hi` | st7735-via-ili9341-160x80 | single-button-gesture | 4MB / none |
| `esp-s3-lcd-ev-board-1p4` | gc9503-480x480 | single-button-gesture | 16MB / oct |
| `esp-s3-lcd-ev-board-1p5` | gc9503-480x480 | single-button-gesture | 16MB / oct |
| `esp-s3-lcd-ev-board-2` | gc9503-800x480 | single-button-gesture | 16MB / oct |
| `esp-sensairshuttle` | ili9341-284x240 | touch-and-buttons | 16MB / quad |
| `esp-sparkbot` | st7789-240x240 | single-button-gesture | 16MB / oct |
| `esp-vocat` | st77916-360x360 | touch-and-button | 16MB / oct |
| `esp32-c5-touch-lcd-1.69` | st7789-240x280 | touch-and-button | 16MB / quad |
| `esp32-c5-touch-lcd-2.8` | st7789-240x320 | touch-and-button | 16MB / quad |
| `esp32-c5-touch-lcd-3.5` | st7796-320x480 | touch-and-button | 16MB / quad |
| `esp32-c6-epaper-1.54` | ssd1681-200x200 | single-button-gesture | 16MB / none |
| `esp32-c6-lcd-0.85` | st7789-128x128 | two-button | 8MB / none |
| `esp32-c6-lcd-1.69` | st7789-240x280 | two-button | 16MB / none |
| `esp32-c6-touch-amoled-1.32` | sh8601-466x466 | ok-and-back-buttons | 16MB / none |
| `esp32-c6-touch-amoled-1.43` | sh8601-466x466 | touch-and-button | 16MB / none |
| `esp32-c6-touch-amoled-1.8` | sh8601-368x448 | touch-and-button | 16MB / none |
| `esp32-c6-touch-amoled-1.8-v2` | co5300-368x448 | touch-and-button | 16MB / none |
| `esp32-c6-touch-amoled-2.06` | sh8601-410x502 | single-button-gesture | 16MB / none |
| `esp32-c6-touch-amoled-2.16` | sh8601-480x480 | touch-and-button | 16MB / none |
| `esp32-c6-touch-lcd-1.54` | st7789-240x240 | touch-and-button | 16MB / none |
| `esp32-c6-touch-lcd-1.83` | st7789-240x284 | touch-and-button | 16MB / none |
| `esp32-c6-touch-lcd-2.8` | st7789-240x320 | touch-and-button | 16MB / none |
| `esp32-cgc` | st7789-128x128 | two-button | 4MB / none |
| `esp32-cgc-144` | st7789-128x128 | two-button | 4MB / none |
| `esp32-p4-function-ev-board` | ek79007-1024x600 | touch-and-button | 16MB / hex |
| `esp32-p4-nano-10.1-a` | jd9365-800x1280 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-10.1` | jd9365-800x1280 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-3.4c` | jd9365-800x800 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-3.5` | st7796-320x480 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-4.3` | st7701-480x800 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-4b` | st7703-720x720 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-4c` | jd9365-720x720 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-5` | hx8394-720x1280 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-7` | ili9881c-720x1280 | touch-and-button | 16MB / hex |
| `esp32-p4-wifi6-touch-lcd-7b` | ek79007-1024x600 | touch-and-button | 32MB / hex |
| `esp32-p4-wifi6-touch-lcd-8` | jd9365-800x1280 | touch-and-button | 16MB / hex |
| `esp32-p4x-function-ev-board` | ek79007-1024x600 | touch-and-button | 16MB / hex |
| `esp32-p4x-nano-10.1-a` | jd9365-800x1280 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-10.1` | jd9365-800x1280 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-3.4c` | jd9365-800x800 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-3.5` | st7796-320x480 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-4.3` | st7701-480x800 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-4b` | st7703-720x720 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-4c` | jd9365-720x720 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-5` | hx8394-720x1280 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-7` | ili9881c-720x1280 | touch-and-button | 16MB / hex |
| `esp32-p4x-wifi6-touch-lcd-7b` | ek79007-1024x600 | touch-and-button | 32MB / hex |
| `esp32-p4x-wifi6-touch-lcd-8` | jd9365-800x1280 | touch-and-button | 16MB / hex |
| `esp32-s3-audio-board` | jd9853-320x172 | single-button-gesture | 16MB / oct |
| `esp32-s3-cam-1.83` | st7789-240x284 | single-button-gesture | 16MB / oct |
| `esp32-s3-cam-2` | st7789-240x320 | single-button-gesture | 16MB / oct |
| `esp32-s3-cam-2.8` | st7789-240x320 | single-button-gesture | 16MB / oct |
| `esp32-s3-cam-3.5` | st7796-320x480 | single-button-gesture | 16MB / oct |
| `esp32-s3-epaper-1.54-v1` | ssd1681-200x200 | single-button-gesture | 4MB / quad |
| `esp32-s3-epaper-1.54-v2` | ssd1681-200x200 | single-button-gesture | 8MB / oct |
| `esp32-s3-epaper-3.97` | epaper-800x480 | single-button-gesture | 16MB / oct |
| `esp32-s3-lcd-0.85` | st7789-128x128 | three-button | 8MB / oct |
| `esp32-s3-qspi-3.5` | st77922-320x480 | touch-and-button | 16MB / oct |
| `esp32-s3-rgb-matrix` | hub75-64x64 | single-button-gesture | 16MB / oct |
| `esp32-s3-rlcd-4.2` | rlcd-400x300 | single-button-gesture | 16MB / oct |
| `esp32-s3-spi-4.0` | st7796-320x480 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-amoled-1.32` | sh8601-466x466 | ok-and-back-buttons | 8MB / oct |
| `esp32-s3-touch-amoled-1.43c` | sh8601-466x466 | single-button-gesture | 8MB / oct |
| `esp32-s3-touch-amoled-1.75` | co5300-466x466 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-amoled-1.75c` | co5300-466x466 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-amoled-1.8` | sh8601-368x448 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-amoled-1.8-v2` | co5300-368x448 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-amoled-2.06` | sh8601-410x502 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-amoled-2.16` | co5300-480x480 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-lcd-1.46` | spd2010-412x412 | single-button-gesture | 16MB / oct |
| `esp32-s3-touch-lcd-1.54` | st7789-240x240 | touch-and-buttons | 16MB / oct |
| `esp32-s3-touch-lcd-1.83` | st7789-240x284 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-lcd-1.85` | st77916-360x360 | single-button-gesture | 16MB / oct |
| `esp32-s3-touch-lcd-1.85b` | st77916-360x360 | single-button-gesture | 16MB / oct |
| `esp32-s3-touch-lcd-1.85c` | st77916-360x360 | single-button-gesture | 16MB / oct |
| `esp32-s3-touch-lcd-3.49` | axs15231b-172x640 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-lcd-3.49-v2` | axs15231b-172x640 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-lcd-3.5` | st7789-480x320 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-lcd-3.5b` | axs15231b-480x320 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-lcd-4.3c` | rgb565-800x480 | touch | 16MB / oct |
| `esp32-s3-touch-lcd-4b` | st7701-480x480 | touch-and-button | 16MB / oct |
| `esp32-s3-touch-lcd-7c` | rgb565-800x480 | touch | 32MB / oct |
| `esp32-touch-lcd-3.5` | st7789-480x320 | touch-and-button | 4MB / none |
| `esp32s3-korvo2-v3` | st7789-280x240 | adc-six-key | 16MB / oct |
| `esp32s3-korvo2-v3-rndis` | st7789-280x240 | adc-six-key | 16MB / oct |
| `freenove-esp32s3-display-2.8-lcd` | ili9341-320x240 | touch-and-button | 16MB / oct |
| `genjutech-s3-1.54tft` | st7789-240x240 | button-gesture | 16MB / oct |
| `guition-jc4827w543` | nv3041a-480x272 | touch-and-button | 4MB / oct |
| `guition-jc4827w543-ext-amp` | nv3041a-480x272 | touch-and-button | 4MB / oct |
| `hu-087` | ssd1306-128x64 | single-button-gesture | 16MB / oct |
| `jiuchuan-s3` | gc9309na-240x296 | three-button | 16MB / oct |
| `kevin-box-2` | ssd1306-128x64 | buttons | 16MB / oct |
| `kevin-sp-v4-dev` | st7789-240x280 | single-button-gesture | 16MB / oct |
| `kevin-yuying-313lcd` | gc9503-960x376 | single-button-gesture | 16MB / oct |
| `labplus-ledong-v2` | st7789-320x172 | single-button-gesture | 16MB / oct |
| `labplus-mpython-v3` | st7789-320x172 | single-button-gesture | 16MB / oct |
| `lc-s3-wifi-1.54tft` | st7789-240x240 | button-gesture | 16MB / oct |
| `lcdwiki-es3c35p` | st77922-320x480 | touch-and-button | 16MB / oct |
| `lichuang-c3-dev` | st7789-320x240 | single-button-gesture | 8MB / none |
| `lichuang-dev` | st7789-320x240 | touch-and-button | 16MB / oct |
| `lilygo-t-cameraplus-s3` | st7789-240x240 | touch-and-buttons | 16MB / quad |
| `lilygo-t-cameraplus-s3-v1.2` | st7789-240x240 | touch-and-buttons | 16MB / quad |
| `lilygo-t-circle-s3` | gc9d01n-160x160 | rotary-touch-and-button | 16MB / oct |
| `lilygo-t-circle-s3-v11` | gc9d01n-160x160 | rotary-touch-and-button | 16MB / oct |
| `lilygo-t-display-s3-pro-mvsrlora` | st7796-222x480 | touch-and-button | 16MB / oct |
| `m5stack-cardputer` | st7789-240x135 | keyboard-and-button | 8MB / none |
| `m5stack-cardputer-adv` | st7789-240x135 | keyboard-and-button | 8MB / none |
| `m5stack-core-s3` | ili9342-320x240 | touch-and-button | 16MB / quad |
| `m5stack-corep4x` | st7102-480x480 | single-button-gesture | 16MB / hex |
| `m5stack-stick-s3` | st7789-135x240 | two-button | 8MB / oct |
| `m5stack-stopwatch` | co5300-466x466 | two-button | 16MB / oct |
| `m5stack-tab5` | ili9881c-st712x-720x1280 | touch-and-button | 16MB / hex |
| `m5stack-tab5-p4x` | ili9881c-st712x-720x1280 | touch-and-button | 16MB / hex |
| `magiclick-2p4` | nv3023-128x128 | three-button | 16MB / oct |
| `magiclick-2p5` | gc9107-or-st7735-128x128 | three-button | 16MB / oct |
| `magiclick-c3` | nv3023-128x128 | single-button-gesture | 16MB / none |
| `magiclick-c3-v2` | gc9107-128x128 | single-button-gesture | 16MB / none |
| `maza-ai-esp32-s3` | epaper-296x128 | three-button | 16MB / oct |
| `minsi-k08-dual` | st7789-240x240 | button-gesture | 16MB / oct |
| `mixgo-nova` | st7789-128x160 | single-button-gesture | 8MB / quad |
| `movecall-cuican-esp32s3` | gc9a01-240x240 | single-button-gesture | 8MB / oct |
| `movecall-moji-esp32s3` | gc9a01-240x240 | single-button-gesture | 16MB / oct |
| `movecall-moji2-esp32c5` | st77916-360x360 | single-button-gesture | 16MB / quad |
| `nulllab-ai-vox-v3` | st7789-240x240 | button-gesture | 16MB / oct |
| `otto-robot` | st7789-240x240 | single-button-gesture | 16MB / oct |
| `quandong-s3-dev` | ili9341-320x240 | single-button-gesture | 16MB / oct |
| `rymcu-bigsmart` | st7789-320x240 | touch-and-button | 16MB / oct |
| `sensecap-watcher` | spd2010-412x412 | rotary-and-expander-button | 32MB / oct |
| `sp-esp32-s3-1.28-box` | gc9a01-240x240 | touch-and-button | 16MB / oct |
| `sp-esp32-s3-1.54-muma` | st7789-240x240 | touch-and-button | 16MB / oct |
| `stackchan` | ili9342-320x240 | touch-and-button | 16MB / quad |
| `surfer-c3-1.14tft` | st7789-240x135 | single-button-gesture | 16MB / none |
| `taiji-pi-s3` | st77916-360x360 | touch-only | 16MB / oct |
| `taiji-pi-s3-pdm` | st77916-360x360 | touch-only | 16MB / oct |
| `wk-esp32s3-dev` | ssd1306-128x32 | three-button | 16MB / oct |
| `xingzhi-abs-2.0` | st7789-240x240 | button-gesture | 16MB / oct |
| `xingzhi-cube-0.85tft-ml307` | nv3023-128x128 | single-button-gesture | 16MB / oct |
| `xingzhi-cube-0.85tft-wifi` | nv3023-128x128 | single-button-gesture | 16MB / oct |
| `xingzhi-cube-0.96oled-ml307` | ssd1306-128x64 | buttons | 16MB / oct |
| `xingzhi-cube-0.96oled-wifi` | ssd1306-128x64 | buttons | 16MB / oct |
| `xingzhi-cube-1.54tft-ml307` | st7789-240x240 | button-gesture | 16MB / oct |
| `xingzhi-cube-1.54tft-wifi` | st7789-240x240 | button-gesture | 16MB / oct |
| `xingzhi-metal-1.54-wifi` | st7789-240x240 | touch-and-button | 16MB / oct |
| `xmini-c3` | ssd1306-128x64 | single-button-gesture | 16MB / none |
| `xmini-c3-4g` | ssd1306-128x64 | single-button-gesture | 8MB / none |
| `xmini-c3-v3` | ssd1306-128x64 | single-button-gesture | 16MB / none |
| `yunliao-s3` | st7789-320x240 | single-button-gesture | 16MB / oct |
| `zectrix-s3-epaper-4.2` | epaper-400x300 | three-button | 16MB / oct |
| `zhengchen-1.54tft-ml307` | st7789-240x240 | button-gesture | 16MB / oct |
| `zhengchen-1.54tft-wifi` | st7789-240x240 | button-gesture | 16MB / oct |
| `zhengchen-cam` | st7789-320x240 | three-button | 16MB / oct |
| `zhengchen-cam-ml307` | st7789-320x240 | three-button | 16MB / oct |

## 剩余公共驱动栈批次

当前没有剩余的 IDF 6.0.x 源码移植候选。各端口按公共能力拆分，在板级目录组合，
不在商店或 Hub 中增加型号分支。分组来自锁定源码的总线/网络信号，不能替代硬件核对。

| 批次 | 候选变体数 | 需要补齐的公共能力 |
| --- | ---: | --- |
| SPI/QSPI 与板级输入/电源 | 0 | ML307 4G 原生安全联网 |
| P4 显示及远程网络 | 0 | DSI/SPI、触控、协处理器 Wi-Fi 与恢复路径 |
| 电子纸 / RLCD | 0 | 已覆盖锁定清单中的候选，全部仍需实机验证刷新与交互 |

另外 3 个上游 SDK 阻塞候选仍纳入适配范围。RGB Matrix 的 BOOT 键使用 GPIO0，构建采用上游的 16 MB Flash 配置。11 个无可用文字显示屏的配置已逐项审阅，证据与原因记录在 `catalog/base-board-reviews.json`，审计脚本校验其提交及文件 SHA-256。
Hub 清单同步与 NES/Arcade 后续业务仍按项目顺序继续，不能把本文件的 186 个实现条目解释为
整个项目已完成。实际发布只使用通过构建与硬件验收的产物。


## 本轮原生网络与显示修复

- P4/P4X 的 27 个变体均已重建完整恢复包，包含公共 DSI 生命周期及 ESP-Hosted RPC 边界修复；编译通过不代表实机验收。
- Korvo Wi-Fi/RNDIS 共享 `espressif/korvo-common` 中的屏幕、电源与 ADC 六键；RNDIS 单独选择 USB CDC、Ethernet 和 DHCP，不用 Wi-Fi 冒充 USB 网络。
- USB RNDIS 接收完整验证消息长度、数据偏移、载荷范围，支持分片/填充/合并帧；异常输入在分配前拒绝，不由 USB 数据触发 assert。
- ESP-VoCat 两种 PCB 的硬件版本通过 `xiaoke_hw/esp_vocat_rev` 在独立 Base/App 之间交接；仅共享板型事实，不共享运行中句柄。
- 小智 P4 App 的 LVGL 2.9.0 使用 IDF 6.0 的 `on_refresh_done`；修复位于 App 自有依赖并保留原始来源及校验值。

- ML307 原生 UART/TCP 使用 ESP32 本地 Mbed TLS 验证证书链、有效期和域名；串口溢出、模组复位和 TCP 丢包终止当前连接，拒绝复用失步 AT 响应。
- 64/128 像素小屏按完整 UTF-8 字符翻页展示密码、绑定地址、应用名和导航提示；菜单及配网页定时刷新。所有实际屏幕规格的 RGB565/紧凑缓冲渲染预览已生成并比较一致。
