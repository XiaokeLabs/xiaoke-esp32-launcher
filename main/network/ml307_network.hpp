#pragma once

#include "driver/uart.h"
#include "esp_transport.h"
#include <array>
#include <cstdint>
#include <mutex>
#include <string_view>

// 仅 UART/TCP 网络职责。AT 命令及 TLS 共用调用任务，没有跨任务裸指针回调。
class Ml307Network {
public:
  Ml307Network(int tx, int rx, int dtr) : tx_(tx), rx_(rx), dtr_(dtr) {}
  bool Start();
  bool Connected();
  bool SynchronizeClock();
  esp_transport_handle_t CreateTlsTransport();

private:
  struct Session;
  friend struct Session;
  bool Command(std::string_view text, unsigned timeout_ms = 3000);
  bool Pump(unsigned timeout_ms);
  void Line(std::string_view text);
  bool Wait(bool &flag, unsigned timeout_ms);
  bool Open(const char *host, int port);
  void Close();
  int Send(const unsigned char *data, size_t length);
  int Receive(unsigned char *data, size_t length, unsigned timeout_ms);

  static constexpr uart_port_t kUart = UART_NUM_1;
  int tx_, rx_, dtr_;
  std::mutex start_mutex_;
  QueueHandle_t uart_events_ = nullptr;
  bool initialized_ = false, ready_ = false, sim_ = false, registered_ = false;
  bool ok_ = false, error_ = false, fault_ = false, socket_ = false;
  bool opened_ = false, sent_ = false, leased_ = false;
  bool closed_ = false, state_known_ = false, initial_ = false;
  size_t expected_send_ = 0;
  std::array<char, 8192> line_{};
  size_t line_size_ = 0;
  std::array<uint8_t, 32768> received_{};
  size_t read_ = 0, size_ = 0;
  std::array<char, 40> clock_{};
};
