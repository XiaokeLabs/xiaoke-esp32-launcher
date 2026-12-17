# Launcher screen interactions and exact-board index

Ordered by screen type. Business menus are shared; presentation and inputs belong to each board. These are current menus, not a proposed new home screen.

| Screen family | Board count |
|---|---:|
| Small monochrome screen: one focused line | 5 |
| Monochrome screen: title and summary | 11 |
| LED matrix: focused item | 1 |
| Small color screen: one item with title and summary | 3 |
| Color screen: scrollable list | 68 |
| Touchscreen: tap items, swipe to browse | 68 |
| Round screen: content stays within the visible area | 29 |
| E-paper: static text, complete wrapped instructions | 7 |
| Reflective screen: scrollable text | 1 |

## One-page mode

- Startup checks the network and registration. Choose whether to install a launcher update if available.
  - XiaoKe → Change Wi-Fi · If a Wi-Fi QR code appears, scan it with your phone. You can also join the displayed hotspot manually without a password. If setup does not open, go to http://192.168.4.1/. Choose your home Wi-Fi, enter its password and connect.
  - Once online, scan the registration QR code if shown. Sign in, check the account and six-digit code, then confirm. For manual registration, open My devices → Register device, enter the six digits on the screen and confirm.
  - Offline → open installed firmware; online features wait
  - XiaoKe — installed firmware; available offline
  - Install or update → confirm the firmware. One installation can run at a time.
    - XiaoKe → View installation · Back hides progress. To stop an installation, choose Cancel installation when available. Wait for removal or restart to finish.
    - Not enough space → choose firmware to remove, confirm, then retry
- Voice requires a connection and registration. Wait for installation or removal to finish before starting a conversation.
  - You can keep talking after releasing the control. The conversation ends after 30 seconds of silence.
  - Search installed firmware and the available market by name. Ask to refine the results.
  - Save/unsave only by voice or touch; show success only after the server confirms
- XiaoKe → Launcher update · A dot indicates an update. Finish or cancel the current installation first. Updates also run when idle. Use the website for USB recovery.
- Restart the device to return to the launcher.

## Six-page mode

- Startup checks the network and registration. Choose whether to install a launcher update if available.
  - System information → Change Wi-Fi · If a Wi-Fi QR code appears, scan it with your phone. You can also join the displayed hotspot manually without a password. If setup does not open, go to http://192.168.4.1/. Choose your home Wi-Fi, enter its password and connect.
  - Once online, scan the registration QR code if shown. Sign in, check the account and six-digit code, then confirm. For manual registration, open My devices → Register device, enter the six digits on the screen and confirm.
  - Offline → open installed firmware; online features wait
- Columns, in order
  - XiaoKe — installed firmware; available offline
  - Mine — saved and private firmware, without duplicates
  - Latest — most recently released
  - Community picks — selected by the community team
  - Downloads — all-time downloads
  - Device information — version, network, space and registration
- Browse firmware. More entries load automatically. The top right shows your position.
  - Choose → open if installed, otherwise install; read the full description
  - Install or update → confirm the firmware. One installation can run at a time.
    - System information → View installation · Back hides progress. To stop an installation, choose Cancel installation when available. Wait for removal or restart to finish.
    - Not enough space → choose firmware to remove, confirm, then retry
- Voice requires a connection and registration. Wait for installation or removal to finish before starting a conversation.
  - You can keep talking after releasing the control. The conversation ends after 30 seconds of silence.
  - Search installed firmware and the available market by name. Ask to refine the results.
  - Ask for details by number in the current results. Switching columns or leaving results clears the list.
  - Save/unsave only by voice or touch; show success only after the server confirms
- System information → Launcher update · A dot indicates an update. Finish or cancel the current installation first. Updates also run when idle. Use the website for USB recovery.
- Restart the device to return to the launcher.

## Board mapping

| Board | Screen and presentation | Input | Full guide |
|---|---|---|---|
| bread-compact-wifi | 128×32 · Small monochrome screen: one focused line | up button/down button: choose; BOOT / auxiliary button: execute; double: back | [bread-compact-wifi](boards.en.md#board-bread-compact-wifi) |
| bread-compact-esp32-128x32 | 128×32 · Small monochrome screen: one focused line | up button/down button: choose; BOOT: execute; double: back | [bread-compact-esp32-128x32](boards.en.md#board-bread-compact-esp32-128x32) |
| bread-compact-ml307 | 128×32 · Small monochrome screen: one focused line | up button/down button: choose; BOOT / auxiliary button: execute; double: back | [bread-compact-ml307](boards.en.md#board-bread-compact-ml307) |
| bread-compact-nt26 | 128×32 · Small monochrome screen: one focused line | up button/down button: choose; BOOT / auxiliary button: execute; double: back | [bread-compact-nt26](boards.en.md#board-bread-compact-nt26) |
| wk-esp32s3-dev | 128×32 · Small monochrome screen: one focused line | up button/down button: choose; BOOT: execute; double: back | [wk-esp32s3-dev](boards.en.md#board-wk-esp32s3-dev) |
| bread-compact-wifi-128x64 | 128×64 · Monochrome screen: title and summary | up button/down button: choose; BOOT / auxiliary button: execute; double: back | [bread-compact-wifi-128x64](boards.en.md#board-bread-compact-wifi-128x64) |
| bread-compact-esp32 | 128×64 · Monochrome screen: title and summary | up button/down button: choose; BOOT: execute; double: back | [bread-compact-esp32](boards.en.md#board-bread-compact-esp32) |
| bread-compact-ml307-128x64 | 128×64 · Monochrome screen: title and summary | up button/down button: choose; BOOT / auxiliary button: execute; double: back | [bread-compact-ml307-128x64](boards.en.md#board-bread-compact-ml307-128x64) |
| hu-087 | 128×64 · Monochrome screen: title and summary | confirm button: next; double: execute | [hu-087](boards.en.md#board-hu-087) |
| kevin-box-2 | 128×64 · Monochrome screen: title and summary | up button/down button: choose; BOOT: execute; double: back | [kevin-box-2](boards.en.md#board-kevin-box-2) |
| eda-robot-pro | 128×64 · Monochrome screen: title and summary | down button: choose; BOOT: execute; double: back | [eda-robot-pro](boards.en.md#board-eda-robot-pro) |
| xingzhi-cube-0.96oled-wifi | 128×64 · Monochrome screen: title and summary | up button/down button: choose; BOOT: execute; double: back | [xingzhi-cube-0.96oled-wifi](boards.en.md#board-xingzhi-cube-0.96oled-wifi) |
| xingzhi-cube-0.96oled-ml307 | 128×64 · Monochrome screen: title and summary | up button/down button: choose; BOOT: execute; double: back | [xingzhi-cube-0.96oled-ml307](boards.en.md#board-xingzhi-cube-0.96oled-ml307) |
| xmini-c3 | 128×64 · Monochrome screen: title and summary | BOOT: next; double: execute | [xmini-c3](boards.en.md#board-xmini-c3) |
| xmini-c3-v3 | 128×64 · Monochrome screen: title and summary | BOOT: next; double: execute | [xmini-c3-v3](boards.en.md#board-xmini-c3-v3) |
| xmini-c3-4g | 128×64 · Monochrome screen: title and summary | BOOT: next; double: execute | [xmini-c3-4g](boards.en.md#board-xmini-c3-4g) |
| esp32-s3-rgb-matrix | 64×64 · LED matrix: focused item | BOOT: next; double: execute | [esp32-s3-rgb-matrix](boards.en.md#board-esp32-s3-rgb-matrix) |
| esp-hi | 160×80 · Small color screen: one item with title and summary | BOOT: next; double: execute | [esp-hi](boards.en.md#board-esp-hi) |
| bread-compact-wifi-lcd-st7735-80x160 | 160×80 · Small color screen: one item with title and summary | BOOT: next; double: execute | [bread-compact-wifi-lcd-st7735-80x160](boards.en.md#board-bread-compact-wifi-lcd-st7735-80x160) |
| bread-compact-wifi-lcd-st7735-80x160-3key | 160×80 · Small color screen: one item with title and summary | up button/down button: choose; BOOT: execute; double: back | [bread-compact-wifi-lcd-st7735-80x160-3key](boards.en.md#board-bread-compact-wifi-lcd-st7735-80x160-3key) |
| bread-compact-wifi-lcd | 240×320 · Color screen: scrollable list | BOOT: next; double: execute | [bread-compact-wifi-lcd](boards.en.md#board-bread-compact-wifi-lcd) |
| bread-compact-esp32-lcd | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [bread-compact-esp32-lcd](boards.en.md#board-bread-compact-esp32-lcd) |
| bread-compact-wifi-s3cam | 240×320 · Color screen: scrollable list | BOOT: next; double: execute | [bread-compact-wifi-s3cam](boards.en.md#board-bread-compact-wifi-s3cam) |
| chd-esp32s3-eye | 240×240 · Color screen: scrollable list | BOOT: next; double: execute | [chd-esp32s3-eye](boards.en.md#board-chd-esp32s3-eye) |
| du-chatx | 128×160 · Color screen: scrollable list | BOOT: next; double: execute | [du-chatx](boards.en.md#board-du-chatx) |
| esp-sparkbot | 240×240 · Color screen: scrollable list | BOOT: next; double: execute | [esp-sparkbot](boards.en.md#board-esp-sparkbot) |
| esp-box | 320×240 · Color screen: scrollable list | BOOT: next; double: execute | [esp-box](boards.en.md#board-esp-box) |
| esp-box-3 | 320×240 · Color screen: scrollable list | BOOT: next; double: execute | [esp-box-3](boards.en.md#board-esp-box-3) |
| esp-box-lite | 320×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [esp-box-lite](boards.en.md#board-esp-box-lite) |
| genjutech-s3-1.54tft | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [genjutech-s3-1.54tft](boards.en.md#board-genjutech-s3-1.54tft) |
| kevin-sp-v4-dev | 240×280 · Color screen: scrollable list | BOOT: next; double: execute | [kevin-sp-v4-dev](boards.en.md#board-kevin-sp-v4-dev) |
| labplus-ledong-v2 | 320×172 · Color screen: scrollable list | BOOT: next; double: execute | [labplus-ledong-v2](boards.en.md#board-labplus-ledong-v2) |
| labplus-mpython-v3 | 320×172 · Color screen: scrollable list | BOOT: next; double: execute | [labplus-mpython-v3](boards.en.md#board-labplus-mpython-v3) |
| lc-s3-wifi-1.54tft | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [lc-s3-wifi-1.54tft](boards.en.md#board-lc-s3-wifi-1.54tft) |
| eda-tv-pro | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [eda-tv-pro](boards.en.md#board-eda-tv-pro) |
| lichuang-c3-dev | 320×240 · Color screen: scrollable list | BOOT: next; double: execute | [lichuang-c3-dev](boards.en.md#board-lichuang-c3-dev) |
| minsi-k08-dual | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [minsi-k08-dual](boards.en.md#board-minsi-k08-dual) |
| mixgo-nova | 128×160 · Color screen: scrollable list | BOOT: next; double: execute | [mixgo-nova](boards.en.md#board-mixgo-nova) |
| xingzhi-abs-2.0 | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [xingzhi-abs-2.0](boards.en.md#board-xingzhi-abs-2.0) |
| xingzhi-cube-1.54tft-ml307 | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [xingzhi-cube-1.54tft-ml307](boards.en.md#board-xingzhi-cube-1.54tft-ml307) |
| xingzhi-cube-1.54tft-wifi | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [xingzhi-cube-1.54tft-wifi](boards.en.md#board-xingzhi-cube-1.54tft-wifi) |
| nulllab-ai-vox-v3 | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [nulllab-ai-vox-v3](boards.en.md#board-nulllab-ai-vox-v3) |
| quandong-s3-dev | 320×240 · Color screen: scrollable list | BOOT: next; double: execute | [quandong-s3-dev](boards.en.md#board-quandong-s3-dev) |
| surfer-c3-1.14tft | 240×135 · Color screen: scrollable list | BOOT: next; double: execute | [surfer-c3-1.14tft](boards.en.md#board-surfer-c3-1.14tft) |
| esp32-c6-lcd-0.85 | 128×128 · Color screen: scrollable list | down button: choose; BOOT: execute; double: back | [esp32-c6-lcd-0.85](boards.en.md#board-esp32-c6-lcd-0.85) |
| esp32-c6-lcd-1.69 | 240×280 · Color screen: scrollable list | down button: choose; BOOT: execute; double: back | [esp32-c6-lcd-1.69](boards.en.md#board-esp32-c6-lcd-1.69) |
| esp32-cgc | 128×128 · Color screen: scrollable list | down button: choose; BOOT: execute; double: back | [esp32-cgc](boards.en.md#board-esp32-cgc) |
| esp32-cgc-144 | 128×128 · Color screen: scrollable list | down button: choose; BOOT: execute; double: back | [esp32-cgc-144](boards.en.md#board-esp32-cgc-144) |
| zhengchen-1.54tft-ml307 | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [zhengchen-1.54tft-ml307](boards.en.md#board-zhengchen-1.54tft-ml307) |
| zhengchen-1.54tft-wifi | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [zhengchen-1.54tft-wifi](boards.en.md#board-zhengchen-1.54tft-wifi) |
| m5stack-cardputer | 240×135 · Color screen: scrollable list | ;/.: choose; Enter: open; Delete: return · Enter ×2 ↩ | [m5stack-cardputer](boards.en.md#board-m5stack-cardputer) |
| m5stack-cardputer-adv | 240×135 · Color screen: scrollable list | ;/.: choose; Enter: open; Delete: return · Enter ×2 ↩ | [m5stack-cardputer-adv](boards.en.md#board-m5stack-cardputer-adv) |
| magiclick-c3-v2 | 128×128 · Color screen: scrollable list | BOOT: next; double: execute | [magiclick-c3-v2](boards.en.md#board-magiclick-c3-v2) |
| esp32-s3-lcd-0.85 | 128×128 · Color screen: scrollable list | up button/down button: choose; confirm button: execute; double: back | [esp32-s3-lcd-0.85](boards.en.md#board-esp32-s3-lcd-0.85) |
| atk-dnesp32s3 | 320×240 · Color screen: scrollable list | BOOT: next; double: execute | [atk-dnesp32s3](boards.en.md#board-atk-dnesp32s3) |
| atoms3-echo-base | 128×128 · Color screen: scrollable list | BOOT: next; double: execute | [atoms3-echo-base](boards.en.md#board-atoms3-echo-base) |
| atoms3r-echo-base | 128×128 · Color screen: scrollable list | BOOT: next; double: execute | [atoms3r-echo-base](boards.en.md#board-atoms3r-echo-base) |
| atoms3r-echo-pyramid | 128×128 · Color screen: scrollable list | BOOT: next; double: execute | [atoms3r-echo-pyramid](boards.en.md#board-atoms3r-echo-pyramid) |
| zhengchen-cam | 320×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [zhengchen-cam](boards.en.md#board-zhengchen-cam) |
| zhengchen-cam-ml307 | 320×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [zhengchen-cam-ml307](boards.en.md#board-zhengchen-cam-ml307) |
| m5stack-stick-s3 | 135×240 · Color screen: scrollable list | down button: choose; BOOT: execute; double: back | [m5stack-stick-s3](boards.en.md#board-m5stack-stick-s3) |
| yunliao-s3 | 320×240 · Color screen: scrollable list | BOOT: next; double: execute | [yunliao-s3](boards.en.md#board-yunliao-s3) |
| magiclick-2p4 | 128×128 · Color screen: scrollable list | up button/down button: choose; confirm button: execute; double: back | [magiclick-2p4](boards.en.md#board-magiclick-2p4) |
| magiclick-c3 | 128×128 · Color screen: scrollable list | BOOT: next; double: execute | [magiclick-c3](boards.en.md#board-magiclick-c3) |
| xingzhi-cube-0.85tft-wifi | 128×128 · Color screen: scrollable list | BOOT: next; double: execute | [xingzhi-cube-0.85tft-wifi](boards.en.md#board-xingzhi-cube-0.85tft-wifi) |
| xingzhi-cube-0.85tft-ml307 | 128×128 · Color screen: scrollable list | BOOT: next; double: execute | [xingzhi-cube-0.85tft-ml307](boards.en.md#board-xingzhi-cube-0.85tft-ml307) |
| aipi-lite | 128×128 · Color screen: scrollable list | selection button: choose; BOOT: execute; double: back | [aipi-lite](boards.en.md#board-aipi-lite) |
| atk-dnesp32s3-box0 | 240×240 · Color screen: scrollable list | up button/down button: choose; confirm button: execute; double: back | [atk-dnesp32s3-box0](boards.en.md#board-atk-dnesp32s3-box0) |
| esp32-s3-cam-1.83 | 240×284 · Color screen: scrollable list | BOOT: next; double: execute | [esp32-s3-cam-1.83](boards.en.md#board-esp32-s3-cam-1.83) |
| esp32-s3-cam-2 | 240×320 · Color screen: scrollable list | BOOT: next; double: execute | [esp32-s3-cam-2](boards.en.md#board-esp32-s3-cam-2) |
| esp32-s3-cam-2.8 | 240×320 · Color screen: scrollable list | BOOT: next; double: execute | [esp32-s3-cam-2.8](boards.en.md#board-esp32-s3-cam-2.8) |
| esp32-s3-cam-3.5 | 320×480 · Color screen: scrollable list | BOOT: next; double: execute | [esp32-s3-cam-3.5](boards.en.md#board-esp32-s3-cam-3.5) |
| jiuchuan-s3 | 240×296 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [jiuchuan-s3](boards.en.md#board-jiuchuan-s3) |
| atk-dnesp32s3-box | 320×240 · Color screen: scrollable list | BOOT: next; double: execute | [atk-dnesp32s3-box](boards.en.md#board-atk-dnesp32s3-box) |
| atk-dnesp32s3-box2-wifi | 240×320 · Color screen: scrollable list | up button/down button: choose; confirm button: execute; double: back | [atk-dnesp32s3-box2-wifi](boards.en.md#board-atk-dnesp32s3-box2-wifi) |
| atk-dnesp32s3-box2-4g | 240×320 · Color screen: scrollable list | up button/down button: choose; confirm button: execute; double: back | [atk-dnesp32s3-box2-4g](boards.en.md#board-atk-dnesp32s3-box2-4g) |
| otto-robot | 240×240 · Color screen: scrollable list | BOOT: next; double: execute | [otto-robot](boards.en.md#board-otto-robot) |
| magiclick-2p5 | 128×128 · Color screen: scrollable list | up button/down button: choose; confirm button: execute; double: back | [magiclick-2p5](boards.en.md#board-magiclick-2p5) |
| ai-passport | 240×320 · Color screen: scrollable list | up button/down button: choose; confirm button: execute; double: back | [ai-passport](boards.en.md#board-ai-passport) |
| esp-s3-lcd-ev-board-1p4 | 480×480 · Color screen: scrollable list | BOOT: next; double: execute | [esp-s3-lcd-ev-board-1p4](boards.en.md#board-esp-s3-lcd-ev-board-1p4) |
| esp-s3-lcd-ev-board-1p5 | 480×480 · Color screen: scrollable list | BOOT: next; double: execute | [esp-s3-lcd-ev-board-1p5](boards.en.md#board-esp-s3-lcd-ev-board-1p5) |
| df-k10 | 240×320 · Color screen: scrollable list | A: choose; B: execute; double: back | [df-k10](boards.en.md#board-df-k10) |
| kevin-yuying-313lcd | 960×376 · Color screen: scrollable list | BOOT: next; double: execute | [kevin-yuying-313lcd](boards.en.md#board-kevin-yuying-313lcd) |
| esp32-s3-audio-board | 320×172 · Color screen: scrollable list | BOOT: next; double: execute | [esp32-s3-audio-board](boards.en.md#board-esp32-s3-audio-board) |
| esp32s3-korvo2-v3 | 280×240 · Color screen: scrollable list | up button/down button: choose; confirm button: open; confirm button: return · confirm button ×2 ↩ | [esp32s3-korvo2-v3](boards.en.md#board-esp32s3-korvo2-v3) |
| atk-dnesp32s3-box3 | 320×240 · Color screen: scrollable list | up button/down button: choose; BOOT: execute; double: back | [atk-dnesp32s3-box3](boards.en.md#board-atk-dnesp32s3-box3) |
| esp32s3-korvo2-v3-rndis | 280×240 · Color screen: scrollable list | up button/down button: choose; confirm button: open; confirm button: return · confirm button ×2 ↩ | [esp32s3-korvo2-v3-rndis](boards.en.md#board-esp32s3-korvo2-v3-rndis) |
| bread-compact-wifi-s3cam-st7789-240x240-4key | 240×240 · Color screen: scrollable list | up button/down button: choose; BOOT / auxiliary button: execute; double: back | [bread-compact-wifi-s3cam-st7789-240x240-4key](boards.en.md#board-bread-compact-wifi-s3cam-st7789-240x240-4key) |
| chd-esp32s3-box | 320×240 · Touchscreen: tap items, swipe to browse | up button/down button: choose; BOOT: open; confirm button: return · BOOT ×2 ↩ | [chd-esp32s3-box](boards.en.md#board-chd-esp32s3-box) |
| freenove-esp32s3-display-2.8-lcd | 320×240 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [freenove-esp32s3-display-2.8-lcd](boards.en.md#board-freenove-esp32s3-display-2.8-lcd) |
| lichuang-dev | 320×240 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [lichuang-dev](boards.en.md#board-lichuang-dev) |
| xingzhi-metal-1.54-wifi | 240×240 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [xingzhi-metal-1.54-wifi](boards.en.md#board-xingzhi-metal-1.54-wifi) |
| rymcu-bigsmart | 320×240 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [rymcu-bigsmart](boards.en.md#board-rymcu-bigsmart) |
| sp-esp32-s3-1.54-muma | 240×240 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [sp-esp32-s3-1.54-muma](boards.en.md#board-sp-esp32-s3-1.54-muma) |
| esp32-c5-touch-lcd-1.69 | 240×280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c5-touch-lcd-1.69](boards.en.md#board-esp32-c5-touch-lcd-1.69) |
| esp32-c6-touch-lcd-1.54 | 240×240 · Touchscreen: tap items, swipe to browse | down button: choose; BOOT: execute; double: back | [esp32-c6-touch-lcd-1.54](boards.en.md#board-esp32-c6-touch-lcd-1.54) |
| esp32-c6-touch-lcd-1.83 | 240×284 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c6-touch-lcd-1.83](boards.en.md#board-esp32-c6-touch-lcd-1.83) |
| esp32-s3-touch-lcd-1.83 | 240×284 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-lcd-1.83](boards.en.md#board-esp32-s3-touch-lcd-1.83) |
| esp32-s3-touch-lcd-3.5 | 480×320 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-lcd-3.5](boards.en.md#board-esp32-s3-touch-lcd-3.5) |
| esp32-touch-lcd-3.5 | 480×320 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-touch-lcd-3.5](boards.en.md#board-esp32-touch-lcd-3.5) |
| esp32-s3-touch-lcd-1.54 | 240×240 · Touchscreen: tap items, swipe to browse | up button/down button: choose; confirm button: execute; double: back | [esp32-s3-touch-lcd-1.54](boards.en.md#board-esp32-s3-touch-lcd-1.54) |
| esp-sensairshuttle | 284×240 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp-sensairshuttle](boards.en.md#board-esp-sensairshuttle) |
| lilygo-t-cameraplus-s3 | 240×240 · Touchscreen: tap items, swipe to browse | down button: choose; BOOT: execute; double: back | [lilygo-t-cameraplus-s3](boards.en.md#board-lilygo-t-cameraplus-s3) |
| lilygo-t-cameraplus-s3-v1.2 | 240×240 · Touchscreen: tap items, swipe to browse | down button: choose; BOOT: execute; double: back | [lilygo-t-cameraplus-s3-v1.2](boards.en.md#board-lilygo-t-cameraplus-s3-v1.2) |
| esp32-s3-spi-4.0 | 320×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-spi-4.0](boards.en.md#board-esp32-s3-spi-4.0) |
| esp32-c6-touch-amoled-1.8 | 368×448 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c6-touch-amoled-1.8](boards.en.md#board-esp32-c6-touch-amoled-1.8) |
| esp32-s3-touch-amoled-1.8 | 368×448 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-amoled-1.8](boards.en.md#board-esp32-s3-touch-amoled-1.8) |
| esp32-s3-touch-amoled-2.06 | 410×502 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-amoled-2.06](boards.en.md#board-esp32-s3-touch-amoled-2.06) |
| esp32-c6-touch-amoled-2.06 | 410×502 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c6-touch-amoled-2.06](boards.en.md#board-esp32-c6-touch-amoled-2.06) |
| esp32-c6-touch-amoled-2.16 | 480×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c6-touch-amoled-2.16](boards.en.md#board-esp32-c6-touch-amoled-2.16) |
| esp32-c6-touch-amoled-1.8-v2 | 368×448 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c6-touch-amoled-1.8-v2](boards.en.md#board-esp32-c6-touch-amoled-1.8-v2) |
| esp32-s3-touch-amoled-1.8-v2 | 368×448 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-amoled-1.8-v2](boards.en.md#board-esp32-s3-touch-amoled-1.8-v2) |
| esp32-s3-touch-amoled-2.16 | 480×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-amoled-2.16](boards.en.md#board-esp32-s3-touch-amoled-2.16) |
| lcdwiki-es3c35p | 320×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [lcdwiki-es3c35p](boards.en.md#board-lcdwiki-es3c35p) |
| esp32-s3-qspi-3.5 | 320×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-qspi-3.5](boards.en.md#board-esp32-s3-qspi-3.5) |
| guition-jc4827w543 | 480×272 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [guition-jc4827w543](boards.en.md#board-guition-jc4827w543) |
| guition-jc4827w543-ext-amp | 480×272 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [guition-jc4827w543-ext-amp](boards.en.md#board-guition-jc4827w543-ext-amp) |
| esp32-c5-touch-lcd-2.8 | 240×320 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c5-touch-lcd-2.8](boards.en.md#board-esp32-c5-touch-lcd-2.8) |
| esp32-c6-touch-lcd-2.8 | 240×320 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c6-touch-lcd-2.8](boards.en.md#board-esp32-c6-touch-lcd-2.8) |
| esp32-s3-touch-lcd-3.49 | 172×640 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-lcd-3.49](boards.en.md#board-esp32-s3-touch-lcd-3.49) |
| esp32-s3-touch-lcd-3.49-v2 | 172×640 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-lcd-3.49-v2](boards.en.md#board-esp32-s3-touch-lcd-3.49-v2) |
| chd-esp32s3-box-lcd35 | 480×320 · Touchscreen: tap items, swipe to browse | up button/down button: choose; BOOT: open; confirm button: return · BOOT ×2 ↩ | [chd-esp32s3-box-lcd35](boards.en.md#board-chd-esp32s3-box-lcd35) |
| m5stack-core-s3 | 320×240 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [m5stack-core-s3](boards.en.md#board-m5stack-core-s3) |
| stackchan | 320×240 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [stackchan](boards.en.md#board-stackchan) |
| esp32-s3-touch-lcd-4.3c | 800×480 · Touchscreen: tap items, swipe to browse | Tap a firmware entry to open it. Swipe to browse or go back. On a section page, swipe left for the next page or right for the previous page. On a list, tap the voice button once to start and again to end the conversation. | [esp32-s3-touch-lcd-4.3c](boards.en.md#board-esp32-s3-touch-lcd-4.3c) |
| esp32-s3-touch-lcd-7c | 800×480 · Touchscreen: tap items, swipe to browse | Tap a firmware entry to open it. Swipe to browse or go back. On a section page, swipe left for the next page or right for the previous page. On a list, tap the voice button once to start and again to end the conversation. | [esp32-s3-touch-lcd-7c](boards.en.md#board-esp32-s3-touch-lcd-7c) |
| esp-s3-lcd-ev-board-2 | 800×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp-s3-lcd-ev-board-2](boards.en.md#board-esp-s3-lcd-ev-board-2) |
| esp32-s3-touch-lcd-4b | 480×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-lcd-4b](boards.en.md#board-esp32-s3-touch-lcd-4b) |
| esp32-c5-touch-lcd-3.5 | 320×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-c5-touch-lcd-3.5](boards.en.md#board-esp32-c5-touch-lcd-3.5) |
| esp32-s3-touch-lcd-3.5b | 480×320 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s3-touch-lcd-3.5b](boards.en.md#board-esp32-s3-touch-lcd-3.5b) |
| lilygo-t-display-s3-pro-mvsrlora | 222×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [lilygo-t-display-s3-pro-mvsrlora](boards.en.md#board-lilygo-t-display-s3-pro-mvsrlora) |
| esp32-p4-function-ev-board | 1024×600 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-function-ev-board](boards.en.md#board-esp32-p4-function-ev-board) |
| esp32-p4x-function-ev-board | 1024×600 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-function-ev-board](boards.en.md#board-esp32-p4x-function-ev-board) |
| esp32-p4-wifi6-touch-lcd-3.5 | 320×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-3.5](boards.en.md#board-esp32-p4-wifi6-touch-lcd-3.5) |
| esp32-p4x-wifi6-touch-lcd-3.5 | 320×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-3.5](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-3.5) |
| esp32-p4-nano-10.1-a | 800×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-nano-10.1-a](boards.en.md#board-esp32-p4-nano-10.1-a) |
| esp32-p4x-nano-10.1-a | 800×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-nano-10.1-a](boards.en.md#board-esp32-p4x-nano-10.1-a) |
| esp32-p4-wifi6-touch-lcd-7b | 1024×600 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-7b](boards.en.md#board-esp32-p4-wifi6-touch-lcd-7b) |
| esp32-p4x-wifi6-touch-lcd-7b | 1024×600 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-7b](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-7b) |
| esp32-p4-wifi6-touch-lcd-8 | 800×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-8](boards.en.md#board-esp32-p4-wifi6-touch-lcd-8) |
| esp32-p4x-wifi6-touch-lcd-8 | 800×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-8](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-8) |
| esp32-p4-wifi6-touch-lcd-10.1 | 800×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-10.1](boards.en.md#board-esp32-p4-wifi6-touch-lcd-10.1) |
| esp32-p4x-wifi6-touch-lcd-10.1 | 800×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-10.1](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-10.1) |
| esp32-p4-wifi6-touch-lcd-4b | 720×720 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-4b](boards.en.md#board-esp32-p4-wifi6-touch-lcd-4b) |
| esp32-p4x-wifi6-touch-lcd-4b | 720×720 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-4b](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-4b) |
| esp32-p4-wifi6-touch-lcd-4.3 | 480×800 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-4.3](boards.en.md#board-esp32-p4-wifi6-touch-lcd-4.3) |
| esp32-p4x-wifi6-touch-lcd-4.3 | 480×800 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-4.3](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-4.3) |
| esp32-p4-wifi6-touch-lcd-5 | 720×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-5](boards.en.md#board-esp32-p4-wifi6-touch-lcd-5) |
| esp32-p4x-wifi6-touch-lcd-5 | 720×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-5](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-5) |
| esp32-p4-wifi6-touch-lcd-7 | 720×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-7](boards.en.md#board-esp32-p4-wifi6-touch-lcd-7) |
| esp32-p4x-wifi6-touch-lcd-7 | 720×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-7](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-7) |
| m5stack-corep4x | 480×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [m5stack-corep4x](boards.en.md#board-m5stack-corep4x) |
| m5stack-tab5 | 720×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [m5stack-tab5](boards.en.md#board-m5stack-tab5) |
| m5stack-tab5-p4x | 720×1280 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [m5stack-tab5-p4x](boards.en.md#board-m5stack-tab5-p4x) |
| esp32-s31-korvo-1 | 800×480 · Touchscreen: tap items, swipe to browse | BOOT: next; double: execute | [esp32-s31-korvo-1](boards.en.md#board-esp32-s31-korvo-1) |
| esp-mosaico | 480×480 · Touchscreen: tap items, swipe to browse | confirm button: next; double: execute | [esp-mosaico](boards.en.md#board-esp-mosaico) |
| movecall-cuican-esp32s3 | 240×240 · Round screen: content stays within the visible area | BOOT: next; double: execute | [movecall-cuican-esp32s3](boards.en.md#board-movecall-cuican-esp32s3) |
| movecall-moji-esp32s3 | 240×240 · Round screen: content stays within the visible area | BOOT: next; double: execute | [movecall-moji-esp32s3](boards.en.md#board-movecall-moji-esp32s3) |
| electron-bot | 240×240 · Round screen: content stays within the visible area | BOOT: next; double: execute | [electron-bot](boards.en.md#board-electron-bot) |
| sp-esp32-s3-1.28-box | 240×240 · Round screen: content stays within the visible area | BOOT: next; double: execute | [sp-esp32-s3-1.28-box](boards.en.md#board-sp-esp32-s3-1.28-box) |
| esp32-c6-touch-amoled-1.43 | 466×466 · Round screen: content stays within the visible area | up button/down button: choose; BOOT: open; back button: return · BOOT ×2 ↩ | [esp32-c6-touch-amoled-1.43](boards.en.md#board-esp32-c6-touch-amoled-1.43) |
| esp32-c6-touch-amoled-1.32 | 466×466 · Round screen: content stays within the visible area | PWR: choose; BOOT: execute; double: back | [esp32-c6-touch-amoled-1.32](boards.en.md#board-esp32-c6-touch-amoled-1.32) |
| esp32-s3-touch-amoled-1.32 | 466×466 · Round screen: content stays within the visible area | PWR: choose; BOOT: execute; double: back | [esp32-s3-touch-amoled-1.32](boards.en.md#board-esp32-s3-touch-amoled-1.32) |
| esp32-s3-touch-amoled-1.43c | 466×466 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-s3-touch-amoled-1.43c](boards.en.md#board-esp32-s3-touch-amoled-1.43c) |
| movecall-moji2-esp32c5 | 360×360 · Round screen: content stays within the visible area | BOOT: next; double: execute | [movecall-moji2-esp32c5](boards.en.md#board-movecall-moji2-esp32c5) |
| esp32-s3-touch-amoled-1.75 | 466×466 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-s3-touch-amoled-1.75](boards.en.md#board-esp32-s3-touch-amoled-1.75) |
| esp32-s3-touch-amoled-1.75c | 466×466 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-s3-touch-amoled-1.75c](boards.en.md#board-esp32-s3-touch-amoled-1.75c) |
| lilygo-t-circle-s3 | 160×160 · Round screen: content stays within the visible area | Turn: choose; BOOT: execute; double: back | [lilygo-t-circle-s3](boards.en.md#board-lilygo-t-circle-s3) |
| lilygo-t-circle-s3-v11 | 160×160 · Round screen: content stays within the visible area | Turn: choose; BOOT: execute; double: back | [lilygo-t-circle-s3-v11](boards.en.md#board-lilygo-t-circle-s3-v11) |
| esp32-s3-touch-lcd-1.46 | 412×412 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-s3-touch-lcd-1.46](boards.en.md#board-esp32-s3-touch-lcd-1.46) |
| esp32-s3-touch-lcd-1.85 | 360×360 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-s3-touch-lcd-1.85](boards.en.md#board-esp32-s3-touch-lcd-1.85) |
| esp32-s3-touch-lcd-1.85b | 360×360 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-s3-touch-lcd-1.85b](boards.en.md#board-esp32-s3-touch-lcd-1.85b) |
| esp32-s3-touch-lcd-1.85c | 360×360 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-s3-touch-lcd-1.85c](boards.en.md#board-esp32-s3-touch-lcd-1.85c) |
| cyber-vocat-v2.0 | 360×360 · Round screen: content stays within the visible area | BOOT: next; double: execute | [cyber-vocat-v2.0](boards.en.md#board-cyber-vocat-v2.0) |
| taiji-pi-s3 | 360×360 · Round screen: content stays within the visible area | Tap a firmware entry to open it. Swipe to browse or go back. On a section page, swipe left for the next page or right for the previous page. On a list, tap the voice button once to start and again to end the conversation. | [taiji-pi-s3](boards.en.md#board-taiji-pi-s3) |
| taiji-pi-s3-pdm | 360×360 · Round screen: content stays within the visible area | Tap a firmware entry to open it. Swipe to browse or go back. On a section page, swipe left for the next page or right for the previous page. On a list, tap the voice button once to start and again to end the conversation. | [taiji-pi-s3-pdm](boards.en.md#board-taiji-pi-s3-pdm) |
| cyber-vocat-v2.1 | 360×360 · Round screen: content stays within the visible area | Tap a firmware entry to open it. Swipe to browse or go back. On a section page, swipe left for the next page or right for the previous page. On a list, tap the voice button once to start and again to end the conversation. | [cyber-vocat-v2.1](boards.en.md#board-cyber-vocat-v2.1) |
| m5stack-stopwatch | 466×466 · Round screen: content stays within the visible area | down button: choose; confirm button: execute; double: back | [m5stack-stopwatch](boards.en.md#board-m5stack-stopwatch) |
| sensecap-watcher | 412×412 · Round screen: content stays within the visible area | Turn: choose; knob: execute; double: back | [sensecap-watcher](boards.en.md#board-sensecap-watcher) |
| esp32-p4-wifi6-touch-lcd-3.4c | 800×800 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-3.4c](boards.en.md#board-esp32-p4-wifi6-touch-lcd-3.4c) |
| esp32-p4x-wifi6-touch-lcd-3.4c | 800×800 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-3.4c](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-3.4c) |
| esp32-p4-wifi6-touch-lcd-4c | 720×720 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-p4-wifi6-touch-lcd-4c](boards.en.md#board-esp32-p4-wifi6-touch-lcd-4c) |
| esp32-p4x-wifi6-touch-lcd-4c | 720×720 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp32-p4x-wifi6-touch-lcd-4c](boards.en.md#board-esp32-p4x-wifi6-touch-lcd-4c) |
| esp-vocat | 360×360 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp-vocat](boards.en.md#board-esp-vocat) |
| esp-vocat-v1.0 | 360×360 · Round screen: content stays within the visible area | BOOT: next; double: execute | [esp-vocat-v1.0](boards.en.md#board-esp-vocat-v1.0) |
| esp32-s3-epaper-1.54-v1 | 200×200 · E-paper: static text, complete wrapped instructions | BOOT: next; double: execute | [esp32-s3-epaper-1.54-v1](boards.en.md#board-esp32-s3-epaper-1.54-v1) |
| esp32-s3-epaper-1.54-v2 | 200×200 · E-paper: static text, complete wrapped instructions | BOOT: next; double: execute | [esp32-s3-epaper-1.54-v2](boards.en.md#board-esp32-s3-epaper-1.54-v2) |
| esp32-c6-epaper-1.54 | 200×200 · E-paper: static text, complete wrapped instructions | BOOT: next; double: execute | [esp32-c6-epaper-1.54](boards.en.md#board-esp32-c6-epaper-1.54) |
| maza-ai-esp32-s3 | 296×128 · E-paper: static text, complete wrapped instructions | up button/down button: choose; BOOT: execute; double: back | [maza-ai-esp32-s3](boards.en.md#board-maza-ai-esp32-s3) |
| esp32-s3-epaper-3.97 | 800×480 · E-paper: static text, complete wrapped instructions | BOOT: next; double: execute | [esp32-s3-epaper-3.97](boards.en.md#board-esp32-s3-epaper-3.97) |
| zectrix-s3-epaper-4.2 | 400×300 · E-paper: static text, complete wrapped instructions | up button/down button: choose; BOOT: execute; double: back | [zectrix-s3-epaper-4.2](boards.en.md#board-zectrix-s3-epaper-4.2) |
| maza-ai-esp32-s31 | 296×128 · E-paper: static text, complete wrapped instructions | up button/down button: choose; BOOT: execute; double: back | [maza-ai-esp32-s31](boards.en.md#board-maza-ai-esp32-s31) |
| esp32-s3-rlcd-4.2 | 400×300 · Reflective screen: scrollable text | BOOT: next; double: execute | [esp32-s3-rlcd-4.2](boards.en.md#board-esp32-s3-rlcd-4.2) |
