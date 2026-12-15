# ESP32-S31 构建要求与板卡限制

构建 ESP32-S31 时，使用 [SDK 锁定文件](../contracts/sdk-lock.json) 指定的 ESP-IDF `release/v6.1` 提交，并启用预览目标 `esp32s31`。ESP-IDF 6.0.2 和 6.0.3 的[目标清单](https://github.com/espressif/esp-idf/blob/76f5dedd9950a3012fee8fb7d5586df21fc67802/tools/idf_py_actions/constants.py)缺少该目标。

## 上游配置

- [小智中文 README](https://github.com/78/xiaozhi-esp32/blob/a78ca19d5bc9a12ee0853b9f509530276d36aa03/README_zh.md#近期更新) 明确区分：项目最低为 **6.0.1**，推荐 **`release/v6.1` 分支**，**S31 变体最低为 6.1**。
- [上游 CI](https://github.com/78/xiaozhi-esp32/blob/a78ca19d5bc9a12ee0853b9f509530276d36aa03/.github/workflows/build.yml) 使用 `espressif/idf:release-v6.1`；三个板型配置另行声明 `idf_version: >=6.1`。

| 候选 | 上游配置路径 | 上游最低 SDK |
| --- | --- | --- |
| `esp-mosaico` | `main/boards/espressif/esp-mosaico/config.json` | `>=6.1` |
| `esp32-s31-korvo-1` | `main/boards/espressif/esp32-s31-korvo-1/config.json` | `>=6.1`；README 指定 `release/v6.1` 或更新版本 |
| `maza-ai-esp32-s31` | `main/boards/maza-ai/esp32-s31/config.json` | `>=6.1` |

## 输入与显示

| 板型 | 启动器输入与显示 | 限制 |
| --- | --- | --- |
| maza-ai-esp32-s31 | SPI3墨水屏、三实体键、电源保持 | 显示和按键效果取决于具体模块 |
| esp32-s31-korvo-1 | 800x480 RGB、GT1151触控、BOOT | ADC梯形按键未启用 |
| esp-mosaico | eFuse版本识别、CO5300 QSPI、CST9220触控与AI键手势 | 未启用电量计，未知硬件版本拒绝初始化 |

构建完成后，按板卡型号核对启动器刷机包和启动器更新包。显示、输入和语音效果需要在对应实物上验证。
