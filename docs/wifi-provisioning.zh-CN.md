# Wi-Fi 配网与启动器语言

[English](wifi-provisioning.md)

## 用手机配网

1. 首次使用且没有已保存网络时，启动器会显示配网说明。要更换网络，在「系统信息」选择「重配 Wi-Fi」。一页模式下，入口在本机列表末尾。
2. 用手机加入设备屏幕上显示的免密热点。若配网页未自动打开，访问 `http://192.168.4.1/`。选择要连接的 Wi-Fi，在密码框填写该网络的密码。
3. 等待手机显示连接成功。连接或保存失败时，可在原表单重试。在设备上选择「返回」可先离线使用，手机仍能通过同一热点继续配网。

配网成功后，启动器会检查登记状态。已登记设备会同时获取[启动器更新](core-update.zh-CN.md)结果。

## 重新连接

启动检查期间设备忽略按键和触控。RST 仍可复位。已保存的网络都无法连接时，仍可打开本机固件。启动器在后台每次连接失败后等待 5 秒再试，手动打开配网热点会暂停补连。

- 只有一个已保存的网络时，优先尝试上次成功连接的信道。路由器更换信道后仍可扫描其他信道。
- 有多个已保存的网络时，先扫描一次，再按保存的优先级连接。
- 启动时，仅在认证报文超时后立即重试当前网络，最多重试 5 次。找不到热点或认证被拒绝时，直接尝试下一个网络。

## 保存设置与共享网络

启动器在 `wifi/profiles` 保存最多 10 个网络。排序和删除操作重启后仍然生效。高级设置可调整发射功率、BSSID 记忆和省电选项。

手机提交成功后，启动器保存网络设置并更新 `xiaoke_net` 交接记录。成功页请求 `/exit` 后，设备关闭配网热点。启动器用软件 AES-GCM 加密已保存的网络清单和交接记录中的 Wi-Fi 密码。密钥由固件种子和设备出厂 MAC 派生。用户同意共享后，独立固件按安装配置取得所需字段。

## 选择语言和构建

每个启动器只编译一种屏幕语言。配网页默认使用该语言，手机上可单独切换网页语言。用第一条命令查看当前板卡型号、语言和主题的可用组合。

```sh
python3 scripts/build_board.py --list-combinations
python3 scripts/build_board.py bread-compact-wifi-lcd-st7735-80x160-3key --language zh-CN --theme light
```

首次安装和全量恢复使用启动器刷机包 `factory/full.bin`，在线更新使用启动器更新包 `base.bin`。在 Hub 选择与文件一致的语言和主题。详见[发布教程](https://xiaoke.click/docs/develop.html#base-files)。

## 配网页来源与验证

配网页基于小智固件锁定的 [78/esp-wifi-connect 3.3.1](https://github.com/78/esp-wifi-connect/tree/cc103899ea8199b0fbf18c9b6e65152d9a92091e)。本地改动包括按纯文本显示已保存的 SSID，以及与 Hub 对齐浅色、深色和控件尺寸。网页由设备离线提供，保留语言选择、网络列表、已保存网络管理、高级页、连接等待和成功反馈。来源、改动和文件摘要见 `main/network/wifi_portal/SOURCE.json`。

修改网页后运行 `python3 scripts/compress_wifi_portal.py`，再用 `python3 scripts/compress_wifi_portal.py --check` 核对嵌入的 gzip 文件。设备通过 `Content-Encoding: gzip` 提供页面。

在 [host_test/wifi_portal](../host_test/wifi_portal) 安装开发依赖并运行 `npm test`。浏览器测试使用启动器的请求处理和存储代码，模拟无线电与 NVS，覆盖各语言的连接失败、重试、保存与退出。实机验证时，用手机配网后重启设备，确认能重新连接并完成登记检查。
