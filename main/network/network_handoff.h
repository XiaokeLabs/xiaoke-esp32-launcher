#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Base 与独立 App 的稳定交接合同。ready 只有在 Base 已经拿到 IP/注册网络
 * 后才置 1；App 只读取，不启动 Base 的网络栈，也不写回凭据。
 */
bool network_handoff_publish(const char *transport, const char *ssid,
                             const char *password, const char *apn);
bool network_handoff_clear(void);

#ifdef __cplusplus
}
#endif
