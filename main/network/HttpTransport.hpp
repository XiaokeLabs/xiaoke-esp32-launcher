#pragma once

#include "board.h"
#include "esp_http_client.h"
#include "esp_transport.h"

// IDF 的自定义 transport 由调用方拥有，http_client_cleanup 只关闭它。
// 声明在 HTTP client 之前，确保销毁顺序是 client cleanup -> transport destroy。
class HttpTransport {
public:
  ~HttpTransport() {
    if (handle_)
      esp_transport_destroy(handle_);
  }
  HttpTransport() = default;
  HttpTransport(const HttpTransport &) = delete;
  HttpTransport &operator=(const HttpTransport &) = delete;
  bool UsesNativeTls() const { return handle_ == nullptr; }
  bool Configure(esp_http_client_config_t &config) {
    auto &board = Board::GetInstance();
    if (!board.NeedsHttpTransport())
      return true;
#if CONFIG_ESP_HTTP_CLIENT_ENABLE_CUSTOM_TRANSPORT
    handle_ = board.CreateHttpTransport();
    if (!handle_)
      return false; // 分配失败不能退回另一种未配置网络。
    config.transport = handle_;
    return true;
#else
    return false;
#endif
  }

private:
  esp_transport_handle_t handle_ = nullptr;
};
