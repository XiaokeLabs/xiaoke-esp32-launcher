# ESP32-S31 SDK 迁移与验证状态

锁定上游 `a78ca19d5bc9a12ee0853b9f509530276d36aa03` 中，三个候选的
`config.json` 均声明 `target: esp32s31`、`preview: true` 和 `idf_version: >=6.1`。
上游构建 CI 使用 `espressif/idf:release-v6.1`，不是已验证的 6.0.x 构建。

## 为什么 GitHub 小智支持，而本项目的 6.0.x 不支持

2026-11-04 从 GitHub 重新获取固定上游提交的原始文件核对：

- [小智中文 README](https://github.com/78/xiaozhi-esp32/blob/a78ca19d5bc9a12ee0853b9f509530276d36aa03/README_zh.md#近期更新) 明确区分：项目最低为 **6.0.1**，推荐 **`release/v6.1` 分支**，**S31 变体最低为 6.1**。
- [上游 CI](https://github.com/78/xiaozhi-esp32/blob/a78ca19d5bc9a12ee0853b9f509530276d36aa03/.github/workflows/build.yml) 使用 `espressif/idf:release-v6.1`；三个板型配置另行声明 `idf_version: >=6.1`。

因此，上游是在支持 S31 的 6.1 SDK 上提供这些板型支持；不是通过 6.0.2/6.0.3 构建 S31。
“小智最低支持 6.0.1”不等于“小智每个板型都能用 6.0.x”，也不能把推荐开发分支等同于所有已发布 6.1.x 标签的验证结果。
用户已于 2026-11-04 明确授权同步上游推荐 release/v6.1，取代旧 6.0.x 限制。SDK 锁定提交为 `9a97f6c54ec638111ce55cd36581b3c192f15207`；主仓库已获取并核对，依赖安装与真实构建仍在进行。

## 三个候选的实际要求

| 候选 | 上游配置路径 | 上游最低 SDK |
| --- | --- | --- |
| `esp-mosaico` | `main/boards/espressif/esp-mosaico/config.json` | `>=6.1` |
| `esp32-s31-korvo-1` | `main/boards/espressif/esp32-s31-korvo-1/config.json` | `>=6.1`；README 指定 `release/v6.1` 或更新版本 |
| `maza-ai-esp32-s31` | `main/boards/maza-ai/esp32-s31/config.json` | `>=6.1` |

ESP-IDF **6.0.2 和 6.0.3 都没有 `esp32s31` 构建目标**。分别核对：

- `v6.0.2`：`7101770dc6db2667b3c477cc31365dd1acd6db4e`，已安装的 SDK 目标清单与下列列表一致。
- `v6.0.3`：`76f5dedd9950a3012fee8fb7d5586df21fc67802`，官方标签源码目标清单如下。

2026-11-04 核对官方最新 6.0.x 标签 `v6.0.3`，剥离标签后的源码提交为
`76f5dedd9950a3012fee8fb7d5586df21fc67802`。
[官方目标清单](https://github.com/espressif/esp-idf/blob/76f5dedd9950a3012fee8fb7d5586df21fc67802/tools/idf_py_actions/constants.py)
列出如下目标：

```text
SUPPORTED_TARGETS: esp32 esp32s2 esp32c3 esp32s3 esp32c2 esp32c6 esp32h2 esp32p4 esp32c5 esp32c61
PREVIEW_TARGETS: linux esp32h21 esp32h4
```

两组均不包含 `esp32s31`。锁定的小智上游要求这类板使用 6.1，6.0.x 的少量预留头文件并不构成完整 SoC、启动链、驱动与工具链支持。

## 当前迁移结果（2026-11-04）

迁移目标为 release/v6.1。锁定提交 `9a97f6c54ec638111ce55cd36581b3c192f15207`，
官方标签描述为 `v6.1-829-g9a97f6c54e`，预览目标含 `esp32s31`。
三个候选现均有真实 Base 端口，已完成编译、更新包和16MiB全量恢复包校验。

| 板型 | Base 输入与显示 | 限制 |
| --- | --- | --- |
| maza-ai-esp32-s31 | SPI3墨水屏、三实体键、电源保持 | 显示和按键效果取决于具体模块 |
| esp32-s31-korvo-1 | 800x480 RGB、GT1151触控、BOOT | ADC梯形按键未启用 |
| esp-mosaico | eFuse版本识别、CO5300 QSPI、CST9220触控与AI键手势 | 未启用电量计，未知硬件版本拒绝初始化 |

S31作为预览目标构建，并未伪装成S3。三个S31小智完整App/资源包与Tab5 P4代表包也已构建及校验通过，
基座编译成功不表示每块开发板的语音效果一致。`hardware_verified` 保持 false。
