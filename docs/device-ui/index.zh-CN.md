# 启动器屏幕交互树与逐板索引

按屏幕类型排序。业务树共用，显示方式和输入方式按每块板生成。下列是实际菜单，不是拟议的新首页。

| 屏幕类型 | 板型数 |
|---|---:|
| 小单色屏：单行显示当前项 | 5 |
| 单色屏：标题和摘要 | 11 |
| 点阵屏：聚焦当前项 | 1 |
| 小彩屏：逐项显示标题和摘要 | 3 |
| 彩屏：列表浏览 | 68 |
| 触屏：点击打开，滑动浏览 | 68 |
| 圆屏：内容避开不可见边缘 | 29 |
| 电子纸：静态文字，完整换行说明 | 7 |
| 反射屏：支持文字滚动 | 1 |

## 一页模式

- 启动时检查网络和设备登记。有新版时可选择更新启动器或返回。
  - 小壳 → 重配 Wi-Fi · 屏幕上有配网二维码时，可用手机扫码加入热点。也可手动加入屏幕显示的免密热点。若配网页未弹出，打开 http://192.168.4.1/。选择家里的 Wi-Fi，输入密码并连接。
  - 联网后，若屏幕显示登记二维码，可扫码登记。登录后核对账号和 6 位登记码，确认登记。也可在「我的设备 → 登记设备」手动输入屏幕上的 6 位登记码，再点「确认登记」。
  - 离线：打开已安装固件；在线栏目等待联网
  - 小壳：已安装固件，离线可用
  - 安装或更新：确认具体固件；同时只进行一个安装
    - 小壳 → 查看安装任务 · 返回可收起进度。要停止安装，请在可取消时选「取消安装」。移除或重启时请等待完成。
    - 空间不足：选择已安装固件，确认移除，再重试
- 联网并登记后可使用语音。安装或移除期间，请等任务结束再开启对话。
  - 松手后可以继续对话。静默 30 秒后自动结束。
  - 按名称查找本机和市场中可用的固件，可以继续说出筛选条件。
  - 收藏／取消收藏：仅语音或触屏；服务器确认后才显示成功
- 小壳 → 启动器更新 · 圆点表示有新版。请先完成或取消当前安装。启动器也会在空闲时自动更新，无法启动时可在网站用 USB 恢复。
- 重启设备即可返回启动器。

## 六页模式

- 启动时检查网络和设备登记。有新版时可选择更新启动器或返回。
  - 系统信息 → 重配 Wi-Fi · 屏幕上有配网二维码时，可用手机扫码加入热点。也可手动加入屏幕显示的免密热点。若配网页未弹出，打开 http://192.168.4.1/。选择家里的 Wi-Fi，输入密码并连接。
  - 联网后，若屏幕显示登记二维码，可扫码登记。登录后核对账号和 6 位登记码，确认登记。也可在「我的设备 → 登记设备」手动输入屏幕上的 6 位登记码，再点「确认登记」。
  - 离线：打开已安装固件；在线栏目等待联网
- 栏目顺序
  - 小壳：已安装固件，离线可用
  - 我的：收藏与私有固件，合并去重
  - 最新：按发布时间排序
  - 社区精选：社区运营团队选出的固件
  - 下载榜：累计下载量
  - 系统信息：版本、网络、空间、登记状态
- 浏览：上一个／下一个固件，自动分批加载；右上角显示当前序号／总数
  - 选择固件：已安装则打开；未安装则安装；可读完整介绍
  - 安装或更新：确认具体固件；同时只进行一个安装
    - 系统信息 → 查看安装任务 · 返回可收起进度。要停止安装，请在可取消时选「取消安装」。移除或重启时请等待完成。
    - 空间不足：选择已安装固件，确认移除，再重试
- 联网并登记后可使用语音。安装或移除期间，请等任务结束再开启对话。
  - 松手后可以继续对话。静默 30 秒后自动结束。
  - 按名称查找本机和市场中可用的固件，可以继续说出筛选条件。
  - 按当前结果的序号查看详情。切换栏目或退出结果后，原序号失效。
  - 收藏／取消收藏：仅语音或触屏；服务器确认后才显示成功
- 系统信息 → 启动器更新 · 圆点表示有新版。请先完成或取消当前安装。启动器也会在空闲时自动更新，无法启动时可在网站用 USB 恢复。
- 重启设备即可返回启动器。

## 逐板对应

| Board | 屏幕及呈现 | 按键/触控 | 独立完整说明 |
|---|---|---|---|
| bread-compact-wifi | 128×32 · 小单色屏：单行显示当前项 | 上键／下键选择；BOOT / 副键执行，双击返回 | [bread-compact-wifi](boards.zh-CN.md#board-bread-compact-wifi) |
| bread-compact-esp32-128x32 | 128×32 · 小单色屏：单行显示当前项 | 上键／下键选择；BOOT执行，双击返回 | [bread-compact-esp32-128x32](boards.zh-CN.md#board-bread-compact-esp32-128x32) |
| bread-compact-ml307 | 128×32 · 小单色屏：单行显示当前项 | 上键／下键选择；BOOT / 副键执行，双击返回 | [bread-compact-ml307](boards.zh-CN.md#board-bread-compact-ml307) |
| bread-compact-nt26 | 128×32 · 小单色屏：单行显示当前项 | 上键／下键选择；BOOT / 副键执行，双击返回 | [bread-compact-nt26](boards.zh-CN.md#board-bread-compact-nt26) |
| wk-esp32s3-dev | 128×32 · 小单色屏：单行显示当前项 | 上键／下键选择；BOOT执行，双击返回 | [wk-esp32s3-dev](boards.zh-CN.md#board-wk-esp32s3-dev) |
| bread-compact-wifi-128x64 | 128×64 · 单色屏：标题和摘要 | 上键／下键选择；BOOT / 副键执行，双击返回 | [bread-compact-wifi-128x64](boards.zh-CN.md#board-bread-compact-wifi-128x64) |
| bread-compact-esp32 | 128×64 · 单色屏：标题和摘要 | 上键／下键选择；BOOT执行，双击返回 | [bread-compact-esp32](boards.zh-CN.md#board-bread-compact-esp32) |
| bread-compact-ml307-128x64 | 128×64 · 单色屏：标题和摘要 | 上键／下键选择；BOOT / 副键执行，双击返回 | [bread-compact-ml307-128x64](boards.zh-CN.md#board-bread-compact-ml307-128x64) |
| hu-087 | 128×64 · 单色屏：标题和摘要 | 单击确认键选择，双击执行 | [hu-087](boards.zh-CN.md#board-hu-087) |
| kevin-box-2 | 128×64 · 单色屏：标题和摘要 | 上键／下键选择；BOOT执行，双击返回 | [kevin-box-2](boards.zh-CN.md#board-kevin-box-2) |
| eda-robot-pro | 128×64 · 单色屏：标题和摘要 | 下键选择；BOOT执行，双击返回 | [eda-robot-pro](boards.zh-CN.md#board-eda-robot-pro) |
| xingzhi-cube-0.96oled-wifi | 128×64 · 单色屏：标题和摘要 | 上键／下键选择；BOOT执行，双击返回 | [xingzhi-cube-0.96oled-wifi](boards.zh-CN.md#board-xingzhi-cube-0.96oled-wifi) |
| xingzhi-cube-0.96oled-ml307 | 128×64 · 单色屏：标题和摘要 | 上键／下键选择；BOOT执行，双击返回 | [xingzhi-cube-0.96oled-ml307](boards.zh-CN.md#board-xingzhi-cube-0.96oled-ml307) |
| xmini-c3 | 128×64 · 单色屏：标题和摘要 | 单击BOOT选择，双击执行 | [xmini-c3](boards.zh-CN.md#board-xmini-c3) |
| xmini-c3-v3 | 128×64 · 单色屏：标题和摘要 | 单击BOOT选择，双击执行 | [xmini-c3-v3](boards.zh-CN.md#board-xmini-c3-v3) |
| xmini-c3-4g | 128×64 · 单色屏：标题和摘要 | 单击BOOT选择，双击执行 | [xmini-c3-4g](boards.zh-CN.md#board-xmini-c3-4g) |
| esp32-s3-rgb-matrix | 64×64 · 点阵屏：聚焦当前项 | 单击BOOT选择，双击执行 | [esp32-s3-rgb-matrix](boards.zh-CN.md#board-esp32-s3-rgb-matrix) |
| esp-hi | 160×80 · 小彩屏：逐项显示标题和摘要 | 单击BOOT选择，双击执行 | [esp-hi](boards.zh-CN.md#board-esp-hi) |
| bread-compact-wifi-lcd-st7735-80x160 | 160×80 · 小彩屏：逐项显示标题和摘要 | 单击BOOT选择，双击执行 | [bread-compact-wifi-lcd-st7735-80x160](boards.zh-CN.md#board-bread-compact-wifi-lcd-st7735-80x160) |
| bread-compact-wifi-lcd-st7735-80x160-3key | 160×80 · 小彩屏：逐项显示标题和摘要 | 上键／下键选择；BOOT执行，双击返回 | [bread-compact-wifi-lcd-st7735-80x160-3key](boards.zh-CN.md#board-bread-compact-wifi-lcd-st7735-80x160-3key) |
| bread-compact-wifi-lcd | 240×320 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [bread-compact-wifi-lcd](boards.zh-CN.md#board-bread-compact-wifi-lcd) |
| bread-compact-esp32-lcd | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [bread-compact-esp32-lcd](boards.zh-CN.md#board-bread-compact-esp32-lcd) |
| bread-compact-wifi-s3cam | 240×320 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [bread-compact-wifi-s3cam](boards.zh-CN.md#board-bread-compact-wifi-s3cam) |
| chd-esp32s3-eye | 240×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [chd-esp32s3-eye](boards.zh-CN.md#board-chd-esp32s3-eye) |
| du-chatx | 128×160 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [du-chatx](boards.zh-CN.md#board-du-chatx) |
| esp-sparkbot | 240×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp-sparkbot](boards.zh-CN.md#board-esp-sparkbot) |
| esp-box | 320×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp-box](boards.zh-CN.md#board-esp-box) |
| esp-box-3 | 320×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp-box-3](boards.zh-CN.md#board-esp-box-3) |
| esp-box-lite | 320×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [esp-box-lite](boards.zh-CN.md#board-esp-box-lite) |
| genjutech-s3-1.54tft | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [genjutech-s3-1.54tft](boards.zh-CN.md#board-genjutech-s3-1.54tft) |
| kevin-sp-v4-dev | 240×280 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [kevin-sp-v4-dev](boards.zh-CN.md#board-kevin-sp-v4-dev) |
| labplus-ledong-v2 | 320×172 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [labplus-ledong-v2](boards.zh-CN.md#board-labplus-ledong-v2) |
| labplus-mpython-v3 | 320×172 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [labplus-mpython-v3](boards.zh-CN.md#board-labplus-mpython-v3) |
| lc-s3-wifi-1.54tft | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [lc-s3-wifi-1.54tft](boards.zh-CN.md#board-lc-s3-wifi-1.54tft) |
| eda-tv-pro | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [eda-tv-pro](boards.zh-CN.md#board-eda-tv-pro) |
| lichuang-c3-dev | 320×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [lichuang-c3-dev](boards.zh-CN.md#board-lichuang-c3-dev) |
| minsi-k08-dual | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [minsi-k08-dual](boards.zh-CN.md#board-minsi-k08-dual) |
| mixgo-nova | 128×160 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [mixgo-nova](boards.zh-CN.md#board-mixgo-nova) |
| xingzhi-abs-2.0 | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [xingzhi-abs-2.0](boards.zh-CN.md#board-xingzhi-abs-2.0) |
| xingzhi-cube-1.54tft-ml307 | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [xingzhi-cube-1.54tft-ml307](boards.zh-CN.md#board-xingzhi-cube-1.54tft-ml307) |
| xingzhi-cube-1.54tft-wifi | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [xingzhi-cube-1.54tft-wifi](boards.zh-CN.md#board-xingzhi-cube-1.54tft-wifi) |
| nulllab-ai-vox-v3 | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [nulllab-ai-vox-v3](boards.zh-CN.md#board-nulllab-ai-vox-v3) |
| quandong-s3-dev | 320×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [quandong-s3-dev](boards.zh-CN.md#board-quandong-s3-dev) |
| surfer-c3-1.14tft | 240×135 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [surfer-c3-1.14tft](boards.zh-CN.md#board-surfer-c3-1.14tft) |
| esp32-c6-lcd-0.85 | 128×128 · 彩屏：列表浏览 | 下键选择；BOOT执行，双击返回 | [esp32-c6-lcd-0.85](boards.zh-CN.md#board-esp32-c6-lcd-0.85) |
| esp32-c6-lcd-1.69 | 240×280 · 彩屏：列表浏览 | 下键选择；BOOT执行，双击返回 | [esp32-c6-lcd-1.69](boards.zh-CN.md#board-esp32-c6-lcd-1.69) |
| esp32-cgc | 128×128 · 彩屏：列表浏览 | 下键选择；BOOT执行，双击返回 | [esp32-cgc](boards.zh-CN.md#board-esp32-cgc) |
| esp32-cgc-144 | 128×128 · 彩屏：列表浏览 | 下键选择；BOOT执行，双击返回 | [esp32-cgc-144](boards.zh-CN.md#board-esp32-cgc-144) |
| zhengchen-1.54tft-ml307 | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [zhengchen-1.54tft-ml307](boards.zh-CN.md#board-zhengchen-1.54tft-ml307) |
| zhengchen-1.54tft-wifi | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [zhengchen-1.54tft-wifi](boards.zh-CN.md#board-zhengchen-1.54tft-wifi) |
| m5stack-cardputer | 240×135 · 彩屏：列表浏览 | ;/.选择；回车键打开；删除键返回 · 回车键 ×2 ↩ | [m5stack-cardputer](boards.zh-CN.md#board-m5stack-cardputer) |
| m5stack-cardputer-adv | 240×135 · 彩屏：列表浏览 | ;/.选择；回车键打开；删除键返回 · 回车键 ×2 ↩ | [m5stack-cardputer-adv](boards.zh-CN.md#board-m5stack-cardputer-adv) |
| magiclick-c3-v2 | 128×128 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [magiclick-c3-v2](boards.zh-CN.md#board-magiclick-c3-v2) |
| esp32-s3-lcd-0.85 | 128×128 · 彩屏：列表浏览 | 上键／下键选择；确认键执行，双击返回 | [esp32-s3-lcd-0.85](boards.zh-CN.md#board-esp32-s3-lcd-0.85) |
| atk-dnesp32s3 | 320×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [atk-dnesp32s3](boards.zh-CN.md#board-atk-dnesp32s3) |
| atoms3-echo-base | 128×128 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [atoms3-echo-base](boards.zh-CN.md#board-atoms3-echo-base) |
| atoms3r-echo-base | 128×128 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [atoms3r-echo-base](boards.zh-CN.md#board-atoms3r-echo-base) |
| atoms3r-echo-pyramid | 128×128 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [atoms3r-echo-pyramid](boards.zh-CN.md#board-atoms3r-echo-pyramid) |
| zhengchen-cam | 320×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [zhengchen-cam](boards.zh-CN.md#board-zhengchen-cam) |
| zhengchen-cam-ml307 | 320×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [zhengchen-cam-ml307](boards.zh-CN.md#board-zhengchen-cam-ml307) |
| m5stack-stick-s3 | 135×240 · 彩屏：列表浏览 | 下键选择；BOOT执行，双击返回 | [m5stack-stick-s3](boards.zh-CN.md#board-m5stack-stick-s3) |
| yunliao-s3 | 320×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [yunliao-s3](boards.zh-CN.md#board-yunliao-s3) |
| magiclick-2p4 | 128×128 · 彩屏：列表浏览 | 上键／下键选择；确认键执行，双击返回 | [magiclick-2p4](boards.zh-CN.md#board-magiclick-2p4) |
| magiclick-c3 | 128×128 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [magiclick-c3](boards.zh-CN.md#board-magiclick-c3) |
| xingzhi-cube-0.85tft-wifi | 128×128 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [xingzhi-cube-0.85tft-wifi](boards.zh-CN.md#board-xingzhi-cube-0.85tft-wifi) |
| xingzhi-cube-0.85tft-ml307 | 128×128 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [xingzhi-cube-0.85tft-ml307](boards.zh-CN.md#board-xingzhi-cube-0.85tft-ml307) |
| aipi-lite | 128×128 · 彩屏：列表浏览 | 选择键选择；BOOT执行，双击返回 | [aipi-lite](boards.zh-CN.md#board-aipi-lite) |
| atk-dnesp32s3-box0 | 240×240 · 彩屏：列表浏览 | 上键／下键选择；确认键执行，双击返回 | [atk-dnesp32s3-box0](boards.zh-CN.md#board-atk-dnesp32s3-box0) |
| esp32-s3-cam-1.83 | 240×284 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp32-s3-cam-1.83](boards.zh-CN.md#board-esp32-s3-cam-1.83) |
| esp32-s3-cam-2 | 240×320 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp32-s3-cam-2](boards.zh-CN.md#board-esp32-s3-cam-2) |
| esp32-s3-cam-2.8 | 240×320 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp32-s3-cam-2.8](boards.zh-CN.md#board-esp32-s3-cam-2.8) |
| esp32-s3-cam-3.5 | 320×480 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp32-s3-cam-3.5](boards.zh-CN.md#board-esp32-s3-cam-3.5) |
| jiuchuan-s3 | 240×296 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [jiuchuan-s3](boards.zh-CN.md#board-jiuchuan-s3) |
| atk-dnesp32s3-box | 320×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [atk-dnesp32s3-box](boards.zh-CN.md#board-atk-dnesp32s3-box) |
| atk-dnesp32s3-box2-wifi | 240×320 · 彩屏：列表浏览 | 上键／下键选择；确认键执行，双击返回 | [atk-dnesp32s3-box2-wifi](boards.zh-CN.md#board-atk-dnesp32s3-box2-wifi) |
| atk-dnesp32s3-box2-4g | 240×320 · 彩屏：列表浏览 | 上键／下键选择；确认键执行，双击返回 | [atk-dnesp32s3-box2-4g](boards.zh-CN.md#board-atk-dnesp32s3-box2-4g) |
| otto-robot | 240×240 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [otto-robot](boards.zh-CN.md#board-otto-robot) |
| magiclick-2p5 | 128×128 · 彩屏：列表浏览 | 上键／下键选择；确认键执行，双击返回 | [magiclick-2p5](boards.zh-CN.md#board-magiclick-2p5) |
| ai-passport | 240×320 · 彩屏：列表浏览 | 上键／下键选择；确认键执行，双击返回 | [ai-passport](boards.zh-CN.md#board-ai-passport) |
| esp-s3-lcd-ev-board-1p4 | 480×480 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp-s3-lcd-ev-board-1p4](boards.zh-CN.md#board-esp-s3-lcd-ev-board-1p4) |
| esp-s3-lcd-ev-board-1p5 | 480×480 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp-s3-lcd-ev-board-1p5](boards.zh-CN.md#board-esp-s3-lcd-ev-board-1p5) |
| df-k10 | 240×320 · 彩屏：列表浏览 | A选择；B执行，双击返回 | [df-k10](boards.zh-CN.md#board-df-k10) |
| kevin-yuying-313lcd | 960×376 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [kevin-yuying-313lcd](boards.zh-CN.md#board-kevin-yuying-313lcd) |
| esp32-s3-audio-board | 320×172 · 彩屏：列表浏览 | 单击BOOT选择，双击执行 | [esp32-s3-audio-board](boards.zh-CN.md#board-esp32-s3-audio-board) |
| esp32s3-korvo2-v3 | 280×240 · 彩屏：列表浏览 | 上键/下键选择；确认键打开；确认键返回 · 确认键 ×2 ↩ | [esp32s3-korvo2-v3](boards.zh-CN.md#board-esp32s3-korvo2-v3) |
| atk-dnesp32s3-box3 | 320×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT执行，双击返回 | [atk-dnesp32s3-box3](boards.zh-CN.md#board-atk-dnesp32s3-box3) |
| esp32s3-korvo2-v3-rndis | 280×240 · 彩屏：列表浏览 | 上键/下键选择；确认键打开；确认键返回 · 确认键 ×2 ↩ | [esp32s3-korvo2-v3-rndis](boards.zh-CN.md#board-esp32s3-korvo2-v3-rndis) |
| bread-compact-wifi-s3cam-st7789-240x240-4key | 240×240 · 彩屏：列表浏览 | 上键／下键选择；BOOT / 副键执行，双击返回 | [bread-compact-wifi-s3cam-st7789-240x240-4key](boards.zh-CN.md#board-bread-compact-wifi-s3cam-st7789-240x240-4key) |
| chd-esp32s3-box | 320×240 · 触屏：点击打开，滑动浏览 | 上键/下键选择；BOOT打开；确认键返回 · BOOT ×2 ↩ | [chd-esp32s3-box](boards.zh-CN.md#board-chd-esp32s3-box) |
| freenove-esp32s3-display-2.8-lcd | 320×240 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [freenove-esp32s3-display-2.8-lcd](boards.zh-CN.md#board-freenove-esp32s3-display-2.8-lcd) |
| lichuang-dev | 320×240 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [lichuang-dev](boards.zh-CN.md#board-lichuang-dev) |
| xingzhi-metal-1.54-wifi | 240×240 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [xingzhi-metal-1.54-wifi](boards.zh-CN.md#board-xingzhi-metal-1.54-wifi) |
| rymcu-bigsmart | 320×240 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [rymcu-bigsmart](boards.zh-CN.md#board-rymcu-bigsmart) |
| sp-esp32-s3-1.54-muma | 240×240 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [sp-esp32-s3-1.54-muma](boards.zh-CN.md#board-sp-esp32-s3-1.54-muma) |
| esp32-c5-touch-lcd-1.69 | 240×280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c5-touch-lcd-1.69](boards.zh-CN.md#board-esp32-c5-touch-lcd-1.69) |
| esp32-c6-touch-lcd-1.54 | 240×240 · 触屏：点击打开，滑动浏览 | 下键选择；BOOT执行，双击返回 | [esp32-c6-touch-lcd-1.54](boards.zh-CN.md#board-esp32-c6-touch-lcd-1.54) |
| esp32-c6-touch-lcd-1.83 | 240×284 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c6-touch-lcd-1.83](boards.zh-CN.md#board-esp32-c6-touch-lcd-1.83) |
| esp32-s3-touch-lcd-1.83 | 240×284 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-1.83](boards.zh-CN.md#board-esp32-s3-touch-lcd-1.83) |
| esp32-s3-touch-lcd-3.5 | 480×320 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-3.5](boards.zh-CN.md#board-esp32-s3-touch-lcd-3.5) |
| esp32-touch-lcd-3.5 | 480×320 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-touch-lcd-3.5](boards.zh-CN.md#board-esp32-touch-lcd-3.5) |
| esp32-s3-touch-lcd-1.54 | 240×240 · 触屏：点击打开，滑动浏览 | 上键／下键选择；确认键执行，双击返回 | [esp32-s3-touch-lcd-1.54](boards.zh-CN.md#board-esp32-s3-touch-lcd-1.54) |
| esp-sensairshuttle | 284×240 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp-sensairshuttle](boards.zh-CN.md#board-esp-sensairshuttle) |
| lilygo-t-cameraplus-s3 | 240×240 · 触屏：点击打开，滑动浏览 | 下键选择；BOOT执行，双击返回 | [lilygo-t-cameraplus-s3](boards.zh-CN.md#board-lilygo-t-cameraplus-s3) |
| lilygo-t-cameraplus-s3-v1.2 | 240×240 · 触屏：点击打开，滑动浏览 | 下键选择；BOOT执行，双击返回 | [lilygo-t-cameraplus-s3-v1.2](boards.zh-CN.md#board-lilygo-t-cameraplus-s3-v1.2) |
| esp32-s3-spi-4.0 | 320×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-spi-4.0](boards.zh-CN.md#board-esp32-s3-spi-4.0) |
| esp32-c6-touch-amoled-1.8 | 368×448 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c6-touch-amoled-1.8](boards.zh-CN.md#board-esp32-c6-touch-amoled-1.8) |
| esp32-s3-touch-amoled-1.8 | 368×448 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-amoled-1.8](boards.zh-CN.md#board-esp32-s3-touch-amoled-1.8) |
| esp32-s3-touch-amoled-2.06 | 410×502 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-amoled-2.06](boards.zh-CN.md#board-esp32-s3-touch-amoled-2.06) |
| esp32-c6-touch-amoled-2.06 | 410×502 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c6-touch-amoled-2.06](boards.zh-CN.md#board-esp32-c6-touch-amoled-2.06) |
| esp32-c6-touch-amoled-2.16 | 480×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c6-touch-amoled-2.16](boards.zh-CN.md#board-esp32-c6-touch-amoled-2.16) |
| esp32-c6-touch-amoled-1.8-v2 | 368×448 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c6-touch-amoled-1.8-v2](boards.zh-CN.md#board-esp32-c6-touch-amoled-1.8-v2) |
| esp32-s3-touch-amoled-1.8-v2 | 368×448 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-amoled-1.8-v2](boards.zh-CN.md#board-esp32-s3-touch-amoled-1.8-v2) |
| esp32-s3-touch-amoled-2.16 | 480×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-amoled-2.16](boards.zh-CN.md#board-esp32-s3-touch-amoled-2.16) |
| lcdwiki-es3c35p | 320×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [lcdwiki-es3c35p](boards.zh-CN.md#board-lcdwiki-es3c35p) |
| esp32-s3-qspi-3.5 | 320×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-qspi-3.5](boards.zh-CN.md#board-esp32-s3-qspi-3.5) |
| guition-jc4827w543 | 480×272 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [guition-jc4827w543](boards.zh-CN.md#board-guition-jc4827w543) |
| guition-jc4827w543-ext-amp | 480×272 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [guition-jc4827w543-ext-amp](boards.zh-CN.md#board-guition-jc4827w543-ext-amp) |
| esp32-c5-touch-lcd-2.8 | 240×320 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c5-touch-lcd-2.8](boards.zh-CN.md#board-esp32-c5-touch-lcd-2.8) |
| esp32-c6-touch-lcd-2.8 | 240×320 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c6-touch-lcd-2.8](boards.zh-CN.md#board-esp32-c6-touch-lcd-2.8) |
| esp32-s3-touch-lcd-3.49 | 172×640 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-3.49](boards.zh-CN.md#board-esp32-s3-touch-lcd-3.49) |
| esp32-s3-touch-lcd-3.49-v2 | 172×640 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-3.49-v2](boards.zh-CN.md#board-esp32-s3-touch-lcd-3.49-v2) |
| chd-esp32s3-box-lcd35 | 480×320 · 触屏：点击打开，滑动浏览 | 上键/下键选择；BOOT打开；确认键返回 · BOOT ×2 ↩ | [chd-esp32s3-box-lcd35](boards.zh-CN.md#board-chd-esp32s3-box-lcd35) |
| m5stack-core-s3 | 320×240 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [m5stack-core-s3](boards.zh-CN.md#board-m5stack-core-s3) |
| stackchan | 320×240 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [stackchan](boards.zh-CN.md#board-stackchan) |
| esp32-s3-touch-lcd-4.3c | 800×480 · 触屏：点击打开，滑动浏览 | 点击固件打开，滑动浏览或返回。 在常驻页左滑到下一页，右滑到上一页。 列表显示语音按钮时，点按开始，再点按结束。 | [esp32-s3-touch-lcd-4.3c](boards.zh-CN.md#board-esp32-s3-touch-lcd-4.3c) |
| esp32-s3-touch-lcd-7c | 800×480 · 触屏：点击打开，滑动浏览 | 点击固件打开，滑动浏览或返回。 在常驻页左滑到下一页，右滑到上一页。 列表显示语音按钮时，点按开始，再点按结束。 | [esp32-s3-touch-lcd-7c](boards.zh-CN.md#board-esp32-s3-touch-lcd-7c) |
| esp-s3-lcd-ev-board-2 | 800×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp-s3-lcd-ev-board-2](boards.zh-CN.md#board-esp-s3-lcd-ev-board-2) |
| esp32-s3-touch-lcd-4b | 480×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-4b](boards.zh-CN.md#board-esp32-s3-touch-lcd-4b) |
| esp32-c5-touch-lcd-3.5 | 320×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-c5-touch-lcd-3.5](boards.zh-CN.md#board-esp32-c5-touch-lcd-3.5) |
| esp32-s3-touch-lcd-3.5b | 480×320 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-3.5b](boards.zh-CN.md#board-esp32-s3-touch-lcd-3.5b) |
| lilygo-t-display-s3-pro-mvsrlora | 222×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [lilygo-t-display-s3-pro-mvsrlora](boards.zh-CN.md#board-lilygo-t-display-s3-pro-mvsrlora) |
| esp32-p4-function-ev-board | 1024×600 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-function-ev-board](boards.zh-CN.md#board-esp32-p4-function-ev-board) |
| esp32-p4x-function-ev-board | 1024×600 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-function-ev-board](boards.zh-CN.md#board-esp32-p4x-function-ev-board) |
| esp32-p4-wifi6-touch-lcd-3.5 | 320×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-3.5](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-3.5) |
| esp32-p4x-wifi6-touch-lcd-3.5 | 320×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-3.5](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-3.5) |
| esp32-p4-nano-10.1-a | 800×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-nano-10.1-a](boards.zh-CN.md#board-esp32-p4-nano-10.1-a) |
| esp32-p4x-nano-10.1-a | 800×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-nano-10.1-a](boards.zh-CN.md#board-esp32-p4x-nano-10.1-a) |
| esp32-p4-wifi6-touch-lcd-7b | 1024×600 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-7b](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-7b) |
| esp32-p4x-wifi6-touch-lcd-7b | 1024×600 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-7b](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-7b) |
| esp32-p4-wifi6-touch-lcd-8 | 800×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-8](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-8) |
| esp32-p4x-wifi6-touch-lcd-8 | 800×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-8](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-8) |
| esp32-p4-wifi6-touch-lcd-10.1 | 800×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-10.1](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-10.1) |
| esp32-p4x-wifi6-touch-lcd-10.1 | 800×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-10.1](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-10.1) |
| esp32-p4-wifi6-touch-lcd-4b | 720×720 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-4b](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-4b) |
| esp32-p4x-wifi6-touch-lcd-4b | 720×720 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-4b](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-4b) |
| esp32-p4-wifi6-touch-lcd-4.3 | 480×800 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-4.3](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-4.3) |
| esp32-p4x-wifi6-touch-lcd-4.3 | 480×800 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-4.3](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-4.3) |
| esp32-p4-wifi6-touch-lcd-5 | 720×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-5](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-5) |
| esp32-p4x-wifi6-touch-lcd-5 | 720×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-5](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-5) |
| esp32-p4-wifi6-touch-lcd-7 | 720×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-7](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-7) |
| esp32-p4x-wifi6-touch-lcd-7 | 720×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-7](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-7) |
| m5stack-corep4x | 480×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [m5stack-corep4x](boards.zh-CN.md#board-m5stack-corep4x) |
| m5stack-tab5 | 720×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [m5stack-tab5](boards.zh-CN.md#board-m5stack-tab5) |
| m5stack-tab5-p4x | 720×1280 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [m5stack-tab5-p4x](boards.zh-CN.md#board-m5stack-tab5-p4x) |
| esp32-s31-korvo-1 | 800×480 · 触屏：点击打开，滑动浏览 | 单击BOOT选择，双击执行 | [esp32-s31-korvo-1](boards.zh-CN.md#board-esp32-s31-korvo-1) |
| esp-mosaico | 480×480 · 触屏：点击打开，滑动浏览 | 单击确认键选择，双击执行 | [esp-mosaico](boards.zh-CN.md#board-esp-mosaico) |
| movecall-cuican-esp32s3 | 240×240 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [movecall-cuican-esp32s3](boards.zh-CN.md#board-movecall-cuican-esp32s3) |
| movecall-moji-esp32s3 | 240×240 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [movecall-moji-esp32s3](boards.zh-CN.md#board-movecall-moji-esp32s3) |
| electron-bot | 240×240 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [electron-bot](boards.zh-CN.md#board-electron-bot) |
| sp-esp32-s3-1.28-box | 240×240 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [sp-esp32-s3-1.28-box](boards.zh-CN.md#board-sp-esp32-s3-1.28-box) |
| esp32-c6-touch-amoled-1.43 | 466×466 · 圆屏：内容避开不可见边缘 | 上键/下键选择；BOOT打开；返回键返回 · BOOT ×2 ↩ | [esp32-c6-touch-amoled-1.43](boards.zh-CN.md#board-esp32-c6-touch-amoled-1.43) |
| esp32-c6-touch-amoled-1.32 | 466×466 · 圆屏：内容避开不可见边缘 | PWR选择；BOOT执行，双击返回 | [esp32-c6-touch-amoled-1.32](boards.zh-CN.md#board-esp32-c6-touch-amoled-1.32) |
| esp32-s3-touch-amoled-1.32 | 466×466 · 圆屏：内容避开不可见边缘 | PWR选择；BOOT执行，双击返回 | [esp32-s3-touch-amoled-1.32](boards.zh-CN.md#board-esp32-s3-touch-amoled-1.32) |
| esp32-s3-touch-amoled-1.43c | 466×466 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-s3-touch-amoled-1.43c](boards.zh-CN.md#board-esp32-s3-touch-amoled-1.43c) |
| movecall-moji2-esp32c5 | 360×360 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [movecall-moji2-esp32c5](boards.zh-CN.md#board-movecall-moji2-esp32c5) |
| esp32-s3-touch-amoled-1.75 | 466×466 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-s3-touch-amoled-1.75](boards.zh-CN.md#board-esp32-s3-touch-amoled-1.75) |
| esp32-s3-touch-amoled-1.75c | 466×466 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-s3-touch-amoled-1.75c](boards.zh-CN.md#board-esp32-s3-touch-amoled-1.75c) |
| lilygo-t-circle-s3 | 160×160 · 圆屏：内容避开不可见边缘 | 转动选择；BOOT：执行，双击返回 | [lilygo-t-circle-s3](boards.zh-CN.md#board-lilygo-t-circle-s3) |
| lilygo-t-circle-s3-v11 | 160×160 · 圆屏：内容避开不可见边缘 | 转动选择；BOOT：执行，双击返回 | [lilygo-t-circle-s3-v11](boards.zh-CN.md#board-lilygo-t-circle-s3-v11) |
| esp32-s3-touch-lcd-1.46 | 412×412 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-1.46](boards.zh-CN.md#board-esp32-s3-touch-lcd-1.46) |
| esp32-s3-touch-lcd-1.85 | 360×360 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-1.85](boards.zh-CN.md#board-esp32-s3-touch-lcd-1.85) |
| esp32-s3-touch-lcd-1.85b | 360×360 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-1.85b](boards.zh-CN.md#board-esp32-s3-touch-lcd-1.85b) |
| esp32-s3-touch-lcd-1.85c | 360×360 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-s3-touch-lcd-1.85c](boards.zh-CN.md#board-esp32-s3-touch-lcd-1.85c) |
| cyber-vocat-v2.0 | 360×360 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [cyber-vocat-v2.0](boards.zh-CN.md#board-cyber-vocat-v2.0) |
| taiji-pi-s3 | 360×360 · 圆屏：内容避开不可见边缘 | 点击固件打开，滑动浏览或返回。 在常驻页左滑到下一页，右滑到上一页。 列表显示语音按钮时，点按开始，再点按结束。 | [taiji-pi-s3](boards.zh-CN.md#board-taiji-pi-s3) |
| taiji-pi-s3-pdm | 360×360 · 圆屏：内容避开不可见边缘 | 点击固件打开，滑动浏览或返回。 在常驻页左滑到下一页，右滑到上一页。 列表显示语音按钮时，点按开始，再点按结束。 | [taiji-pi-s3-pdm](boards.zh-CN.md#board-taiji-pi-s3-pdm) |
| cyber-vocat-v2.1 | 360×360 · 圆屏：内容避开不可见边缘 | 点击固件打开，滑动浏览或返回。 在常驻页左滑到下一页，右滑到上一页。 列表显示语音按钮时，点按开始，再点按结束。 | [cyber-vocat-v2.1](boards.zh-CN.md#board-cyber-vocat-v2.1) |
| m5stack-stopwatch | 466×466 · 圆屏：内容避开不可见边缘 | 下键选择；确认键执行，双击返回 | [m5stack-stopwatch](boards.zh-CN.md#board-m5stack-stopwatch) |
| sensecap-watcher | 412×412 · 圆屏：内容避开不可见边缘 | 转动选择；旋钮：执行，双击返回 | [sensecap-watcher](boards.zh-CN.md#board-sensecap-watcher) |
| esp32-p4-wifi6-touch-lcd-3.4c | 800×800 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-3.4c](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-3.4c) |
| esp32-p4x-wifi6-touch-lcd-3.4c | 800×800 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-3.4c](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-3.4c) |
| esp32-p4-wifi6-touch-lcd-4c | 720×720 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-p4-wifi6-touch-lcd-4c](boards.zh-CN.md#board-esp32-p4-wifi6-touch-lcd-4c) |
| esp32-p4x-wifi6-touch-lcd-4c | 720×720 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp32-p4x-wifi6-touch-lcd-4c](boards.zh-CN.md#board-esp32-p4x-wifi6-touch-lcd-4c) |
| esp-vocat | 360×360 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp-vocat](boards.zh-CN.md#board-esp-vocat) |
| esp-vocat-v1.0 | 360×360 · 圆屏：内容避开不可见边缘 | 单击BOOT选择，双击执行 | [esp-vocat-v1.0](boards.zh-CN.md#board-esp-vocat-v1.0) |
| esp32-s3-epaper-1.54-v1 | 200×200 · 电子纸：静态文字，完整换行说明 | 单击BOOT选择，双击执行 | [esp32-s3-epaper-1.54-v1](boards.zh-CN.md#board-esp32-s3-epaper-1.54-v1) |
| esp32-s3-epaper-1.54-v2 | 200×200 · 电子纸：静态文字，完整换行说明 | 单击BOOT选择，双击执行 | [esp32-s3-epaper-1.54-v2](boards.zh-CN.md#board-esp32-s3-epaper-1.54-v2) |
| esp32-c6-epaper-1.54 | 200×200 · 电子纸：静态文字，完整换行说明 | 单击BOOT选择，双击执行 | [esp32-c6-epaper-1.54](boards.zh-CN.md#board-esp32-c6-epaper-1.54) |
| maza-ai-esp32-s3 | 296×128 · 电子纸：静态文字，完整换行说明 | 上键／下键选择；BOOT执行，双击返回 | [maza-ai-esp32-s3](boards.zh-CN.md#board-maza-ai-esp32-s3) |
| esp32-s3-epaper-3.97 | 800×480 · 电子纸：静态文字，完整换行说明 | 单击BOOT选择，双击执行 | [esp32-s3-epaper-3.97](boards.zh-CN.md#board-esp32-s3-epaper-3.97) |
| zectrix-s3-epaper-4.2 | 400×300 · 电子纸：静态文字，完整换行说明 | 上键／下键选择；BOOT执行，双击返回 | [zectrix-s3-epaper-4.2](boards.zh-CN.md#board-zectrix-s3-epaper-4.2) |
| maza-ai-esp32-s31 | 296×128 · 电子纸：静态文字，完整换行说明 | 上键／下键选择；BOOT执行，双击返回 | [maza-ai-esp32-s31](boards.zh-CN.md#board-maza-ai-esp32-s31) |
| esp32-s3-rlcd-4.2 | 400×300 · 反射屏：支持文字滚动 | 单击BOOT选择，双击执行 | [esp32-s3-rlcd-4.2](boards.zh-CN.md#board-esp32-s3-rlcd-4.2) |
