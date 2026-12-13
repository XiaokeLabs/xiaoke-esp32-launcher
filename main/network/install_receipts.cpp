#include "install_receipts.h"
#include "AppManager.hpp"
#include "InstallReceiptPayload.hpp"
#include "HttpTransport.hpp"
#include "market_auth.h"
#include "config.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "nvs.h"
#include "../app_manager/NvsCacheBudget.hpp"
#include "psa/crypto.h"
#include <cstdio>
#include <memory>
#include <mutex>
#include <new>

namespace {
constexpr char kTag[] = "install_receipts";
constexpr int kReceiptTimeoutMs = 5000;
std::mutex receipt_mutex;
constexpr char kNamespace[] = "xiaoke_market";
constexpr char kKey[] = "receipts_v1";
static_assert(sizeof(kKey) - 1 <= 15, "NVS receipt key exceeds SDK limit");
using install_receipts::Queue;
using install_receipts::Receipt;
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
void hex(const uint8_t *bytes, char out[65]) {
  for (size_t i = 0; i < 32; ++i) std::snprintf(out + i * 2, 3, "%02x", bytes[i]);
}
bool scope_for(uint64_t user, uint64_t device, char scope[65]) {
  const uint64_t binding[] = {user, device};
  uint8_t digest[32]{};
  size_t size = 0;
  if (psa_hash_compute(PSA_ALG_SHA_256,
        reinterpret_cast<const uint8_t *>(binding), sizeof(binding), digest,
        sizeof(digest), &size) != PSA_SUCCESS || size != sizeof(digest)) return false;
  hex(digest, scope);
  return true;
}
bool save(nvs_handle_t handle, Queue &queue, AppManager *committed_manager = nullptr) {
  // NVS needs room for the replacement before reclaiming the previous blob.
  // Store only occupied slots, and release the whole blob after the last ACK.
  const size_t size = queue.count ? queue.pack() : 0;
  if (queue.count && !size) return false;
  esp_err_t err = size ? nvs_cache::write_required(handle, kKey, &queue, size)
                       : nvs_erase_key(handle, kKey);
  if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE && size && committed_manager &&
      committed_manager->release_committed_manifest())
    err = nvs_set_blob(handle, kKey, &queue, size);
  if (err == ESP_ERR_NVS_NOT_FOUND && !queue.count) return true;
  if (err == ESP_OK) err = nvs_commit(handle);
  if (err != ESP_OK)
    ESP_LOGW(kTag, "Cannot persist %u install receipts (NVS=%d)", unsigned(queue.count), int(err));
  return err == ESP_OK;
}
bool post(const Receipt &r, const char *token) {
  if (std::strncmp(PLATFORM_BASE_URL, "https://", 8)) return false;
  Json payload(install_receipts::payload_for(r), cJSON_Delete);
  if (!payload) return false;
  std::unique_ptr<char, decltype(&cJSON_free)> body(cJSON_PrintUnformatted(payload.get()), cJSON_free);
  if (!body) return false;
  size_t response_bytes = 0;
  esp_http_client_config_t config{};
  config.url = PLATFORM_BASE_URL "/api/v1/device/install-events";
  config.method = HTTP_METHOD_POST;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  // Allow the Hub to commit the receipt before its acknowledgement arrives.
  config.timeout_ms = kReceiptTimeoutMs;
  // Valid device tokens can be up to 512 bytes; leave room for all normal
  // POST headers without relying on IDF's smaller default transmit buffer.
  config.buffer_size_tx = 2048;
  config.disable_auto_redirect = true;
  config.user_data = &response_bytes;
  config.event_handler = [](esp_http_client_event_t *event) -> esp_err_t {
    if (event->event_id == HTTP_EVENT_ON_DATA) {
      auto &size = *static_cast<size_t *>(event->user_data);
      if (event->data_len < 0 || static_cast<size_t>(event->data_len) > 1024 - size) return ESP_FAIL;
      size += static_cast<size_t>(event->data_len);
    }
    return ESP_OK;
  };
  HttpTransport transport;
  if (!transport.Configure(config)) return false;
  auto client = esp_http_client_init(&config);
  if (!client) return false;
  auto cleanup = [](esp_http_client *p) { esp_http_client_cleanup(p); };
  std::unique_ptr<esp_http_client, decltype(cleanup)> owned(client, cleanup);
  char header[520]{};
  if (std::snprintf(header, sizeof(header), "Bearer %s", token) >= static_cast<int>(sizeof(header)) ||
      esp_http_client_set_header(client, "Authorization", header) != ESP_OK ||
      esp_http_client_set_header(client, "Content-Type", "application/json") != ESP_OK ||
      esp_http_client_set_post_field(client, body.get(), std::strlen(body.get())) != ESP_OK) return false;
  const esp_err_t result = esp_http_client_perform(client);
  const int status = esp_http_client_get_status_code(client);
  if (result != ESP_OK || status != 201)
    ESP_LOGW(kTag, "Install receipt remains queued (transport=%d HTTP=%d)", result, status);
  return result == ESP_OK && status == 201;
}
bool process(const PendingLayout *install, AppManager *committed_manager = nullptr) {
  // Serialize NVS updates. A background refresh may skip a busy queue; an
  // actual installation must always wait long enough to persist its receipt.
  std::unique_lock<std::mutex> guard(receipt_mutex, std::defer_lock);
  if (install) guard.lock();
  else if (!guard.try_lock()) return true;
  char token[513]{}, scope[65]{};
  uint64_t user = 0, device = 0;
  const bool bound = market_auth_get(token, sizeof(token)) &&
                     market_auth_token_binding(token, user, device);
  if (install) {
    if (!install->install_user || !install->install_device ||
        (bound && (user != install->install_user || device != install->install_device)))
      return true;
    user = install->install_user;
    device = install->install_device;
  } else if (!bound) {
    return true;
  }
  if (!scope_for(user, device, scope)) return false;
  nvs_handle_t handle = 0;
  if (nvs_open(kNamespace, NVS_READWRITE_PURGE, &handle) != ESP_OK) return false;
  auto close = [](nvs_handle_t *h) { nvs_close(*h); };
  std::unique_ptr<nvs_handle_t, decltype(close)> opened(&handle, close);
  std::unique_ptr<Queue> pending(new (std::nothrow) Queue{});
  if (!pending) return false;
  auto &queue = *pending;
  size_t size = sizeof(queue);
  const esp_err_t read_result = nvs_get_blob(handle, kKey, &queue, &size);
  if (read_result != ESP_OK && read_result != ESP_ERR_NVS_NOT_FOUND &&
      read_result != ESP_ERR_NVS_INVALID_LENGTH) return false;
  if (read_result != ESP_OK || !queue.unpack(size)) {
    if (read_result != ESP_ERR_NVS_NOT_FOUND) {
      if (nvs_erase_key(handle, kKey) != ESP_OK || nvs_commit(handle) != ESP_OK) return false;
    }
    queue = Queue{};
  }
  // With no current token keep an already persisted queue for another binding.
  if (install && !bound && queue.valid() && std::strcmp(queue.scope, scope)) return true;
  if (!install && queue.count && std::strcmp(queue.scope, scope)) {
    queue = Queue{};
    return save(handle, queue);
  }
  queue.bind(scope);
  if (install) {
    Receipt receipt{};
    hex(install->receipt_nonce, receipt.event_id);
    if (queue.contains(receipt.event_id)) return true;
    std::snprintf(receipt.app_id, sizeof(receipt.app_id), "%s", install->app_id);
    std::snprintf(receipt.version, sizeof(receipt.version), "%s", install->release_version);
    std::snprintf(receipt.sha256, sizeof(receipt.sha256), "%s", install->artifact_sha256);
    const char *board = Board::GetInstance().name();
    if (std::strlen(board) >= sizeof(receipt.board)) return false;
    std::snprintf(receipt.board, sizeof(receipt.board), "%s", board);
    queue.push(receipt);
    return save(handle, queue, committed_manager);
  }
  // One receipt per call. Lost acknowledgments reuse the same event ID.
  if (queue.count && Board::GetInstance().NetworkConnected() && post(queue.items[0], token)) {
    queue.pop();
    save(handle, queue);
  }
  return true;
}
} // namespace
bool market_stage_install_receipt(const PendingLayout &install, AppManager *committed_manager) {
  return process(&install, committed_manager);
}
void market_retry_install_receipt() { process(nullptr); }
