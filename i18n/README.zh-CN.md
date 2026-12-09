# 设备 i18n

[English](README.md) | [简体中文](README.zh-CN.md)

每个 ESP 固件只编译一种屏幕语言。十种完整屏幕语言是 `en`、`zh-CN`、
`ja`、`zh-TW`、`ko`、`de`、`fr`、`es`、`pt-BR`、`ru`：

```bash
python scripts/build_board.py <精确板型名> --language zh-CN
python scripts/build_board.py <精确板型名> --language zh-CN --theme dark
```

彩屏默认浅色，深色产物位于对应板型和语言目录下的 `themes/dark`。
单色墨水屏、OLED 和反射式 LCD 使用一个黑白版本 `mono`，沿用原默认产物路径。
直接使用 CMake 时可传入 `-DXIAOKE_UI_THEME=auto|light|dark|mono`，默认为
`auto`。运行 `python scripts/build_board.py --list-combinations` 查看所有
板型、语言和配色组合。

Kconfig 选择的也是单一编译语言。CMake 在各自构建目录中生成该语言的
文案，不改写仓库中的宿主预览文件。英文源 key 保留作查找和后备文本。
运行时请求其它语言仍保留本 bin 的编译语言。同一构建语言分别选择对应
字库；市场动态标题、简介等也必须覆盖，不能只验证静态 UI 字符集合。

每种语言均有完整 `device` 和 `ui`。可选的 `ui_compact` 使用相同英文源key，
提供适合窄像素宽度的自然短版；空间够时优先完整文案，不截词，不把一组
动作按钮拆成多页。是否采用短版由渲染器按实际像素宽度判断。

设备使用同一字系。基本字母、数字使用参考稿的 Noto Sans SC，扩展拉丁和
西里尔字母采用 Noto Sans。简体、
繁体、日文及韩文采用对应地区的 Noto Sans CJK。字库保留动态应用名和
简介所需的脚本范围。正文采用 12 px 行格，标题和操作按屏幕和信息层级
确定字号。空间充分的固件按布局带原生 12 至 32 px 字模，4 MB 固件从同一
字源的无损压缩字库放大。发行包中的 `font-profile.json` 记录字形范围、
来源、哈希和原生字号。配网网页有独立的语言选项。

仓库中的 `main/i18n/i18n_strings.{h,c}` 用于宿主测试和设计预览：

```bash
./i18n/sync.sh
```

宿主集合默认按上述顺序包含十语；`I18N_DEVICE_LANGS` 可选受支持语言的子集，
保留英文后备。
它既不决定固件语言，也不会让 bin 混入其它语言的完整译文表。
如需显式生成一个语言，可使用 `--single-lang`：

```bash
python i18n/scripts/gen_device_i18n.py --locales i18n/locales \
  --out-dir /tmp/xiaoke-i18n-zh-CN --single-lang zh-CN
```
