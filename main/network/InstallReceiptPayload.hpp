#pragma once
#include "InstallReceiptQueue.hpp"
#include "cJSON.h"

namespace install_receipts {
inline cJSON *payload_for(const Receipt &receipt) {
  auto *payload = cJSON_CreateObject();
  if (payload && cJSON_AddStringToObject(payload, "event_id", receipt.event_id) &&
      cJSON_AddStringToObject(payload, "app_id", receipt.app_id) &&
      cJSON_AddStringToObject(payload, "version", receipt.version) &&
      cJSON_AddStringToObject(payload, "sha256", receipt.sha256) &&
      cJSON_AddStringToObject(payload, "board", receipt.board) &&
      cJSON_AddStringToObject(payload, "status", "installed"))
    return payload;
  cJSON_Delete(payload);
  return nullptr;
}
} // namespace install_receipts
