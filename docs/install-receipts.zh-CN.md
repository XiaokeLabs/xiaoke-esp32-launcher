# 安装结果回执

Base在镜像/资源验证、应用登记、启动目标设置及pending请求清理全部成功之后，才向固定Hub HTTPS端点 `/api/v1/device/install-events` 回报 `installed`。HTTP超时或服务故障不改变本次安装结果；网页下载与推送不算安装。

绑定令牌仅放Authorization请求头，保留证书校验、不跟随跳转。事件包含随机64位十六进制ID、清单中的公开App ID/版本/整体SHA、精确board；同一待发事件重试复用ID。Hub复查当前绑定，并以设备+事件ID去重。

NVS队列最多8条，写入后才发送；成功安装和后续市场请求每次尝试一条，Socket超时1500ms、响应最多1024字节。队列满时丢最旧项。每条队列限定当前令牌的SHA256作用域，换令牌不会把旧事件发给新账户。未绑定的公开安装不追溯到以后账户。队列不保存登录密码或重复存放令牌。当前只发安装成功回执，不把网络重试当失败安装。

`main/network/InstallReceiptQueue.hpp`是有界数据结构，`install_receipts.cpp`负责持久化和传输；通用路径复用既有HTTP传输能力，不维护Hub板型白名单。`scripts/tests/test_install_receipts.py`在ASan/UBSan下执行生产发送代码的替身回归：先提交、丢失响应重试、绑定切换、提交失败、离线容量和损坏记录。

2026-11-05新增回执路径已对Freenove S3、Magiclick C3、Korvo S31和Tab5 P4真实编译并打包，摘要证据在 `install-receipts-builds-2026-11-05.json`。原32音频端口、157待适配及34包历史证据保留，没有把四板复编当作全部板型最新源码复编。这些记录是构建证据。音频和云端对话效果取决于具体开发板。
