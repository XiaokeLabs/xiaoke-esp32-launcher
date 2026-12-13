#pragma once
#include <cstddef>
using nvs_handle_t = int;
constexpr int ESP_OK = 0, ESP_ERR_NO_MEM = 1, ESP_ERR_NVS_NOT_FOUND = 2,
              NVS_READONLY = 0, NVS_READWRITE = 1, NVS_READWRITE_PURGE = 2;
using esp_err_t = int;
constexpr int ESP_ERR_NVS_NOT_ENOUGH_SPACE = 4357;
struct nvs_stats_t {
  size_t available_entries;
};
inline size_t cache_available = 630;
inline int nvs_get_stats(const char *, nvs_stats_t *stats) {
  stats->available_entries = cache_available;
  return ESP_OK;
}
inline int nvs_erase_all(nvs_handle_t) { return ESP_ERR_NVS_NOT_FOUND; }

#include <cstring>
#include <map>
#include <string>
#include <vector>
using Bytes = std::vector<unsigned char>;
inline std::map<std::string, Bytes> durable, pending;
inline size_t write_budget = 512, last_write = 0;
inline int commits = 0, fail_commit = 0, open_error = 0, erase_error = 0,
           purge_error = 0, write_error = 0, erases = 0;
inline int nvs_open(const char *ns, int, nvs_handle_t *h) {
  *h = !strcmp(ns, "xiaoke_apps") ? 1 : !strcmp(ns, "xk_display") ? 3 : 2;
  return open_error;
}
inline std::string key(nvs_handle_t h, const char *k) {
  return h == 1 ? k : std::string(h == 3 ? "icon/" : "app-info/") + k;
}
inline int nvs_get_blob(nvs_handle_t h, const char *k, void *out,
                        size_t *size) {
  auto it = durable.find(key(h, k));
  if (it == durable.end())
    return ESP_ERR_NVS_NOT_FOUND;
  if (!out) {
    *size = it->second.size();
    return 0;
  }
  if (*size < it->second.size())
    return 3;
  *size = it->second.size();
  memcpy(out, it->second.data(), *size);
  return 0;
}
inline int nvs_set_blob(nvs_handle_t h, const char *k, const void *in,
                        size_t size) {
  last_write = size;
  if (write_error)
    return write_error;
  if (size > write_budget)
    return 4357;
  auto *b = (const unsigned char *)in;
  pending[key(h, k)] = Bytes(b, b + size);
  return 0;
}
inline int nvs_erase_key(nvs_handle_t h, const char *k) {
  ++erases;
  if (erase_error)
    return erase_error;
  if (!durable.count(key(h, k)))
    return ESP_ERR_NVS_NOT_FOUND;
  pending[key(h, k)] = {};
  return 0;
}
inline int nvs_purge_all(nvs_handle_t) { return purge_error; }
inline int nvs_commit(nvs_handle_t) {
  if (++commits == fail_commit) {
    pending.clear();
    return 7;
  }
  for (auto &[k, v] : pending) {
    if (v.empty())
      durable.erase(k);
    else
      durable[k] = v;
  }
  pending.clear();
  return 0;
}
inline void nvs_close(nvs_handle_t) { pending.clear(); }
