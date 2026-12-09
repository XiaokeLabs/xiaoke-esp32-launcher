# AppManager

`AppManager` 只封装 Base 所需的官方 OTA 写入、安装交接与启动 API，没有旧的单槽
整包写入/裸擦除入口，也不维护第二套 Writing/Valid 状态机。

1. 安装器保留已确认身份、版本、SHA-256 的下载请求，规划动态池并写表，重启 factory。
2. IDF 重新加载分区表；`begin_write(target, image_size)` 只接受 factory 外的真实 OTA 分区。
3. 每约 4 KiB 调用 `write_chunk()`，累计长度并计算 SHA-256。
4. `finish_write()` 比对摘要，再调用 `esp_ota_end()` 验证镜像。end 会消费 OTA 句柄，包括失败路径；
   它返回后不能再 abort 已释放的句柄。下载/写入/摘要失败时由 `abort_write()` 释放仍活动的句柄。
5. 写入资源、校验资源摘要、登记安装后切启动指针。失败保留 factory 和重试/取消入口。

Base bootloader 和 App 均不启用 OTA 回滚状态机，不要求 App 确认启动。
Core 1.1.0更新先下载到暂存OTA槽，校验并持久记录复制请求后启动暂存Core。
暂存Core在外设/界面启动前使用SDK复制API更新非运行factory，校验成功才切回factory；
新factory回收暂存槽并清除请求，不把新版Core长期当作普通App。
旧安装器登记的Core槽有迁移路径。App返回factory因此返回已更新Core。
没有更新请求的正常factory启动不额外依赖更新模块的加密初始化成功，保留离线入口。
普通App安装仍由factory执行，不能覆盖正在运行的代码。
详见[Core更新与容量预算](../../docs/core-update.zh-CN.md)。
动态表写坏时使用网页 full.bin 全量恢复，不声称改表具备掉电原子性。

持久注册表关联发布者隔离的 App ID、版本、分区 label 和数据区。OTA subtype 在增删后连续重排，
启动时按真实表刷新。用户可明确卸载其它 App 释放空间；系统不自动删除其它 App。
App 返回 Base 只需找到 factory、设置启动分区并重启。
