#pragma once

#include "nvs.h"
#include <string>
#include <string_view>

namespace credential_storage {
enum class Domain { Wifi, Hub };

esp_err_t Read(nvs_handle_t handle, const char *key, size_t limit, std::string &value,
               bool *legacy = nullptr, Domain domain = Domain::Wifi);
esp_err_t Write(nvs_handle_t handle, const char *key, std::string_view value, Domain domain = Domain::Wifi);
void Wipe(void *buffer, size_t length);
} // namespace credential_storage
