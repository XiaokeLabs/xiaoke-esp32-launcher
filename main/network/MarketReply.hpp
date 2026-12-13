#pragma once

#include "cJSON.h"
#include <cstdint>
#include <cstring>
#include <memory>

namespace market_reply {

enum class RegistrationState { Invalid, Revoked, Bound, Code };

struct Registration {
  RegistrationState state = RegistrationState::Invalid;
  const char *value = nullptr;
  uint32_t valid_ms = 0;
  uint32_t expires_at = 0;
};

inline Registration registration(const cJSON *json) {
  if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json, "revoked")))
    return {RegistrationState::Revoked};
  const auto *bound = cJSON_GetObjectItemCaseSensitive(json, "bound");
  if (cJSON_IsTrue(bound)) {
    const auto *token = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json, "token"));
    return token && *token ? Registration{RegistrationState::Bound, token} : Registration{};
  }
  const auto *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json, "code"));
  if (!cJSON_IsFalse(bound) || !code || std::strlen(code) != 6 ||
      std::strspn(code, "0123456789") != 6) return {};
  const auto *ttl = cJSON_GetObjectItemCaseSensitive(json, "timeout_ms");
  const auto *expires = cJSON_GetObjectItemCaseSensitive(json, "expires_at");
  const double utc = cJSON_IsNumber(expires) ? expires->valuedouble : 0;
  return {RegistrationState::Code, code,
          cJSON_IsNumber(ttl) && ttl->valueint > 0 ? uint32_t(ttl->valueint) : 0,
          utc >= 1000000000 && utc <= UINT32_MAX && utc == uint32_t(utc) ? uint32_t(utc) : 0};
}

inline bool favorite(const char *body, const char *id, bool expected) {
  const std::unique_ptr<cJSON, decltype(&cJSON_Delete)> json(
      cJSON_ParseWithOpts(body, nullptr, true), cJSON_Delete);
  const auto *returned = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json.get(), "id"));
  const auto *saved = cJSON_GetObjectItemCaseSensitive(json.get(), "favorited");
  return returned && !std::strcmp(returned, id) &&
      cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json.get(), "completed")) &&
      (expected ? cJSON_IsTrue(saved) : cJSON_IsFalse(saved));
}

} // namespace market_reply
