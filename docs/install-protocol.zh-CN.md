# 安装协议 v2

Base 与 App 是分别构建的原生完整固件。板卡身份使用上游精确 `build.name`。

## 发布包

- 基座 OTA 入口选择 `base.bin`。它是包含源分区表和基座程序的合并包，浏览器从中读取程序偏移、长度和摘要，生成设备安装时使用的清单。
- 小智可上传原版 `merged-binary.bin`。Hub 上传页解析程序段、原分区名和容量，并将原文件直传 COS。独立可执行 BIN 适用于仅依赖默认 NVS 的固件。
- 对原包中的两个非空程序槽，上传页分别校验镜像，再逐字节比较。两份相同且上传者确认所有所选板型均已验证单槽启动时，安装清单只记录一个程序槽。空备用槽自动跳过。原包校验失败时，上传页在申请上传授权前显示原因。
- 基座 Full 入口选择 `factory/full.bin`。网页刷机从地址 0 写入这份整片镜像，用于首次安装和恢复。

协议元数据使用 `schema_version: 2`，固件版本使用字符串 `version`，不能在同一 JSON 中重复
写两个不同类型的 `version`。设备索引顶层仍使用 `version: 2` 表示索引协议。

单个 App 在市场中只显示一个聚合条目。多板卡发布时，镜像相关字段放在 `variants`，
设备端按自己的精确 `board_type` 选择一个 variant；不能把多个板卡的下载物并列当成多个 App：

```json
{
  "version": 2,
  "apps": [{
    "id": "xiaozhi", "name": "Xiaozhi",
    "supported_boards": ["bread-compact-wifi", "bread-compact-wifi-lcd"],
    "variants": [
      {"supported_boards": ["bread-compact-wifi"], "version": "2.5.3",
       "target": "esp32s3", "layout_id": "<sha256>", "bin_url": "https://.../oled.bin",
       "size": 10000000, "sha256": "<sha256>", "install": {"app": {}, "partitions": []}},
      {"supported_boards": ["bread-compact-wifi-lcd"], "version": "2.5.1",
       "target": "esp32s3", "layout_id": "<sha256>", "bin_url": "https://.../lcd.bin",
       "size": 12000000, "sha256": "<sha256>", "install": {"app": {}, "partitions": []}}
    ]
  }]
}
```

单板卡发布仍可使用兼容的扁平对象：

```json
{
  "schema_version": 2,
  "id": "xiaozhi",
  "name": "Xiaozhi",
  "version": "2.5.3",
  "supported_boards": ["bread-compact-wifi"],
  "target": "esp32s3",
  "layout_id": "<source-table-sha256>",
  "bin_url": "https://xiaoke.click/artifacts/xiaozhi.bin",
  "size": 10000000,
  "sha256": "<merged-image-sha256>",
  "category": "assistant",
  "featured": true,
  "install": {
    "app": {"label": "ota_0", "source_offset": 131072, "image_size": 3000000,
            "partition_size": 6291456, "sha256": "<raw-app-sha256>"},
    "partitions": [{"type": "data", "subtype": "spiffs", "label": "assets",
                    "source_offset": 8519680, "copy_size": 1000000,
                    "size": 1003520, "sha256": "<packed-assets-sha256>"}]
  }
}
```

源布局给出应用镜像和资源在 BIN 中的位置。Base 保留设备自己的系统区，按 App 实际长度选择
64 KiB 对齐的起始地址，再分别为数据选择 4 KiB 对齐的空隙。未启用 Secure Boot V1 时，
新 4 MiB 恢复布局和携带本机展示资料的局域网安装均按 4 KiB 对齐 App 长度。其它情况按 64 KiB 对齐，
资源长度始终按4 KiB取整。安装器校验源表、整包摘要及镜像和资源各自的摘要，
目标分区全部位于基座动态池。原包的 NVS 和 PHY 数据写入该应用自己的分区。
从 Hub 安装时，启动器读取 App BIN 的 `install.nvs`。其中 `partition` 是目标 NVS 分区，`namespace` 是命名空间，`keys` 是上传时勾选的来源及对应的目标键名。来源有 `wifi_ssid`、`wifi_password`、`language` 和 `theme`，值以字符串写入。安装前，启动器列出 Hub 配置的共享项。用户可选「不共享，继续安装」或「共享并安装」。续装沿用已记录的选择。用户同意后，启动器将所列设置的可用值写入应用私有 NVS。目标键已存在时保留原值。通过设备网页本地安装时，只传应用声明的语言和主题，Wi-Fi 配置继续由应用自行处理。升级同一 App 时，同名且容量相同的私有 NVS 保留原址和内容。表情等资源保留原包声明的容量。
下载必须为 HTTPS，Range 响应必须是 206；镜像最后仍由 IDF `esp_ota_end` 校验。

4 MiB新恢复包的factory取完整Core镜像向上64 KiB对齐的最小容量，实际值与
分配策略写入recovery.json，并由CSV摘要绑定。只有全量恢复才采用较小factory；
安装器始终保护设备当前加载的factory与系统区，不通过App安装改写恢复边界。
新源包的 64 KiB factory 是占位区。整包校验涵盖这段字节，暂存时跳过它。安装器核对源分区的位置、大小、校验值、重叠情况和各段边界。
旧安装器要求源factory与其自身大小一致。Core 1.1.0更新源保留2MiB占位以兼容旧安装器，
可在空间允许时先OTA升级安装器；新4MiB App能否装入仍取决于设备实际动态池。
只有全量恢复才能采用更小factory、获得新增空间，恢复会清除设备应用与设置。
这里尚未进行任何烧录。

## 安装和升级

1. Base 获取 `index.json?board_type=<variant>&sort=<featured|popular|likes|favorites|name|newest>`。
2. 校验 variant、芯片 target、容量、资源类型/label/范围与摘要。
3. 在线安装先按构建清单和设备当前分区表计算空间。设备为目标分区留出容量，再为源分区表、应用镜像和资源预留暂存空间，各段按 4 KiB 对齐。如果独立暂存空间不足，但目标应用槽空闲，设备可以把镜像正文直接放入该槽，首个扇区仍单独暂存。两种方式都放不下时，设备提示腾空间，此时尚未领取 COS 下载地址。
4. 设备领取地址，从 COS 顺序下载一次 BIN，边读边计算整包 SHA-256，只暂存安装所需的数据。整包摘要和源分区表均通过校验后，才保存交接记录、写入目标分区表并重启到 factory。
5. 重启后，设备从本地读取镜像和资源，核对各自的摘要。已暂存在目标槽的镜像只需补写首个扇区，再由 ESP-IDF 校验完整镜像。应用和资源均通过后才登记安装。完成或取消安装后，设备清除交接记录，释放暂存空间。
6. 完成安装后回到应用列表。手动选择应用或倒计时结束时，基座在 0x12000 保存管理分区表，并在 0x13000 写入一次性启动记录。应用只看到自己的程序、NVS 和按原名映射的资源。下次复位由引导程序恢复管理分区表，先进入基座。

空间不足时显示失败原因，用户在“Remove an app”选择并确认删除，再安装。
分区表删除时将 OTA subtype 从 ota_0 开始连续重排；注册表使用 label 关联当前编号。
IDF 6.0.x 要求 OTA 编号连续，不能在删除中间槽后直接使用有空洞的编号。

## Hub 发布

Core 1.1.0自身更新在原下载/OTA校验后增加“启动暂存Core、复制非运行factory、
校验并切回、回收暂存分区”的流程，不再长期登记为普通App。App返回factory入口不变。
在线更新只比较新镜像与设备实际factory容量，不改变恢复边界，也不自动删除其他App。
复制中断保留暂存启动选择和请求供重试；分配/回收阶段的分区表改写仍非掉电原子操作。
详见[Core更新与容量预算](core-update.zh-CN.md)。

App 发布使用 `kind=app`。上传者选择应用对象、版本和兼容板型，浏览器从原始 BIN 生成安装信息。个人和管理端分别在 Full 入口选择 `factory/full.bin`，在 OTA 入口选择合并的 `base.bin`。浏览器用所选 BIN 和表单生成登记数据，大小和 SHA-256 以最终上传字节为准。官方固件另填英文操作步骤并提供匹配该构建的原生 PNG 截图。官方发布分别使用 `factory`、`ota`，个人发布分别使用 `user-full`、`user-ota`。两种镜像分别归属于清单中的基座 code，可以使用同一版本号，也可以单独发布。

`GET /index.json` 提供公开应用目录。设备登记后，通过 `GET /api/v1/device/ota` 查询基座更新。Hub 核对登记账号、板型、基座 code、语言和主题，返回该账号可访问的最高 OTA 版本。应用目录和搜索独立于 OTA。
设备绑定后，Base 使用 HTTPS `Authorization: Bearer <device-token>` 请求
`/api/v1/device/index.json`，Hub 返回公开条目与该账号拥有/获授权的私有或未发布条目并集；
MAC、board_type 或下载 URL 都不能代替授权。设备令牌不放进 bin URL。App 下载使用 30 分钟、绑定具体包及身份的下载票据，入口复核权限后 307 跳转 HTTPS 对象存储。积分/扣费/解锁业务已移除。
首次连接账户：在 Base 设置选择“Connect account”，设备经 HTTPS `/api/v1/device/pair`
提交本机随机密钥，屏幕显示十分钟有效的六位码。用户在 Hub 设备页输入该码，再在 Base
选择“I have entered the code”；Base 领取独立只读设备令牌，之后商店合并公开与账号获授权应用。
Hub 只保存随机密钥摘要；MAC 不是凭据，不能读取其他设备的绑定码、修改归属或取得私有目录。
绑定码以 Redis NX 创建并通过 GETDEL 一次领取，数据库禁止并发绑定抢占已有设备；
绑定尝试按账户限流，配对请求按连接来源限流。解绑使已签发的设备令牌失效。
令牌一年到期后可在同一设置入口凭设备密钥重新领取；恢复出厂擦除密钥时，用户先在 Hub
解绑旧记录再配对新 Base。用户也可手工从自己的设备卡片生成令牌粘贴到配网门户。

Hub 接受分类/精选和六种排序；板卡私有优化在 Base board 目录中调用统一业务，不上传 GPIO 逻辑。

设备清单、搜索和语音连接通过 `card_icons=<边长>` 选择设备方图。Hub 支持 16、32、48、64、88 和 112 像素。Core 按当前板型列表和详情的较大显示尺寸请求，图标只允许原尺寸或缩小绘制。Hub 只读取该应用的专用图标，原图不足请求尺寸时不生成放大版本。`card_icon` 是 Base64 编码的位图，前 32 字节为 16 个小端 RGB565 调色值，随后是逐行像素索引，每字节左侧像素占低半字节。解码长度为 `32 + 边长² / 2`。空字符串表示无可用图标。

Hub 下载的局域网安装清单内含摘要和同格式的 `card_icon`。摘要为空时使用应用介绍。图标采用原图能覆盖的最大设备规格，上限为 112 像素。Core 按板型的显示区域缩小，大于原图的区域将原图居中显示。登记应用前，Core 将摘要、作者和适配后的图标写入本机 Flash。原程序槽的对齐余量足够时，资料放在已校验镜像之后。余量不足时，优先在动态池空隙中为该 App 单独分配资料区。每份记录绑定安装标识，更新时保留上一份有效记录。断网启动时设备直接读取。旧清单可以省略图标，空字符串表示确无图标。带有非空图标的清单必须成功解码才能开始安装。

## 游戏分类

游戏元数据使用 `"category":"games"`。可选的 `subcategory` 使用以下稳定标识。

| 标识 | 显示名称 |
| --- | --- |
| `collections` | 合集 |
| `arcade` | 街机 |
| `puzzle` | 解谜 |
| `text` | 文字游戏 |
| `board-card` | 棋盘和纸牌 |

设备在「切换页面 → 游戏」中选择分组，使用 `category=games` 和可选的 `subcategory` 查询目录。Hub 按设备授权和板型确定可见版本，再筛选和分页。只传一级分类时会显示全部游戏。

发布者可在 Hub 的「编辑详情」中调整自己的 App 归组，变更同步到该 App 的发布版本元数据。固件由其原有版本与 SHA-256 标识。新增或调整分组结构时，在 Hub 和 Core 的版本中维护固定选项与显示文案。

## Web Serial 恢复

在 `/tools/web-flasher/` 选择板型、基座、语言和主题。直接连接设备时，页面使用该组合下可访问的最新 full 镜像。下载弹窗默认选中该版本，也可以选择同一组合的历史版本。
浏览器使用本地固定版本的 esptool-js，校验文件大小、SHA-256、芯片型号和 JEDEC Flash 容量后从地址 0 写入。成功后设备复位，失败后释放串口，可重新连接。
全量刷写会清除全部 App 和网络配置。已启用 eFuse 安全启动或 Flash 加密的设备需要使用各自授权的恢复流程。
普通未签名 full.bin 不能绕过这些硬件保护。

已安装的独立 App BIN 可以通过同一局域网安装会话向 `POST /install/display` 提交匹配清单。设备校验应用 code、版本、程序长度和完整 SHA-256，并核对实际镜像边界。补写只使用该 App 槽末尾已擦除或属于同次安装显示记录的扇区。若旧槽的两块区域已有其他数据，设备拒绝覆盖。可通过常规安装流程上传同版本 BIN 和新的 JSON。对应 App 的私有 NVS 标签和容量匹配时，安装器原位保留它。浏览器用现有 `/install/state` 读取结果。正常安装仍用 `/install/start`。
