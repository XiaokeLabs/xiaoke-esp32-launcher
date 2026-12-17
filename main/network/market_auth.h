#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 设备绑定令牌只用于访问 Hub 的私有设备市场接口，不放进下载 URL。 */
bool market_auth_get(char *out, size_t capacity);
bool market_auth_clear(void);
bool market_auth_identity(char *out, size_t capacity);
/* 返回 1 表示已领取令牌，0 表示等待用户输入六位码，-1 表示失败。
 * 设备随机密钥仅存 NVS，并通过固定 Hub HTTPS 端点发送。 */
int market_auth_pair(char code[7]);
// 1: committed, -2: registration revoked, -1: unavailable.
int market_auth_favorite(const char *id, bool favorite);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
#include <atomic>
#include <cstdint>
#include "LauncherUpdateHint.hpp"
int market_auth_pair(char code[7], uint32_t &valid_ms, uint32_t *expires_at = nullptr,
                     LauncherUpdateHint *update = nullptr);
// Local task association only. Hub still verifies the complete device token.
bool market_auth_binding(uint64_t &user, uint64_t &device);
bool market_auth_token_binding(const char *token, uint64_t &user, uint64_t &device);
bool market_auth_clear_if(const char *token);
bool market_auth_is_current(const char *token);
// A single server-driven registration session. 2: interrupted/reconnect;
// -2: explicitly revoked, -1: network/service error. No periodic status poll.
int market_auth_wait(char code[7], bool bound,
                     const std::atomic<bool> &interrupt, uint32_t *valid_ms = nullptr,
                     uint32_t *expires_at = nullptr, LauncherUpdateHint *update = nullptr);
#endif
