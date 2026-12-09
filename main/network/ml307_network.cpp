#include "Ml307Baud.hpp"
#include "ml307_network.hpp"
#include "Ml307Protocol.hpp"
#include "network_handoff.h"

#include "driver/gpio.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/ssl.h"
#include "psa/crypto.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <new>
#include <sys/time.h>

namespace {
constexpr char kTag[] = "ml307_net";
int64_t Deadline(unsigned ms) {
  return esp_timer_get_time() + int64_t(ms) * 1000;
}
unsigned Remaining(int64_t deadline) {
  const int64_t left = deadline - esp_timer_get_time();
  return left <= 0 ? 0 : unsigned((left + 999) / 1000);
}
} // namespace

bool Ml307Network::Pump(unsigned timeout_ms) {
  uart_event_t event{};
  while (uart_events_ && xQueueReceive(uart_events_, &event, 0) == pdTRUE) {
    if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
        event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR) {
      // AT 线路丢字节后不能继续拼接响应或把迟到的 OK 归给下一条命令。
      fault_ = true;
    }
  }
  if (fault_) {
    ready_ = socket_ = false;
    return false;
  }
  uint8_t bytes[256];
  // UART ISR 保存网络突发数据；解析在当前 HTTP 调用任务执行，便于确定所有权。
  const int count = uart_read_bytes(kUart, bytes, sizeof(bytes),
                                    pdMS_TO_TICKS(std::min(timeout_ms, 50u)));
  if (count < 0) {
    fault_ = true;
    return false;
  }
  for (int i = 0; i < count; ++i) {
    if (bytes[i] == '\n') {
      if (!fault_)
        Line({line_.data(), line_size_});
      line_size_ = 0;
    } else if (line_size_ < line_.size()) {
      line_[line_size_++] = char(bytes[i]);
    } else {
      // 不能丢掉前缀后将尾部的 OK/AT 文本当作新的有效响应。
      fault_ = true;
    }
  }
  if (fault_) {
    ready_ = false;
    socket_ = false;
    return false;
  }
  return true;
}

void Ml307Network::Line(std::string_view line) {
  line = ml307::Trim(line);
  if (line == "MATREADY" || line == "RDY" || line == "POWER DOWN") {
    // 模组重启使 TCP/TLS 上下文失效，后台连接任务会重新同步 AT。
    fault_ = true;
    ready_ = socket_ = sim_ = registered_ = false;
    return;
  }
  if (line == "OK") {
    ok_ = true;
    return;
  }
  if (line == "ERROR" || line.starts_with("+CME ERROR:") ||
      line.starts_with("+CMS ERROR:")) {
    error_ = true;
    return;
  }
  const auto colon = line.find(':');
  if (colon == line.npos)
    return;
  const auto kind = line.substr(0, colon);
  ml307::Fields fields;
  if (!fields.Parse(line.substr(colon + 1))) {
    if (kind == "+MIPURC" || kind == "+MIPOPEN" || kind == "+MIPSEND")
      fault_ = true;
    return;
  }
  uint32_t first = 0, second = 0;
  if (kind == "+CPIN") {
    sim_ = fields.count == 1 && fields.values[0] == "READY";
  } else if (kind == "+CEREG") {
    // 查询格式 n,stat；URC 格式 stat,"tac","ci"。
    uint32_t candidate = 0;
    const size_t index = fields.count >= 2 && !fields.quoted[1] &&
                                 ml307::Unsigned(fields.values[1], candidate)
                             ? 1
                             : 0;
    if (!ml307::Unsigned(fields.values[index], first))
      return;
    registered_ = first == 1 || first == 5;
    if (!registered_)
      ready_ = false;
  } else if (kind == "+MIPCALL") {
    // 与上游 ML307 原生板一致：必须实际查询到 PDP 地址才发布 ready。
    if (fields.count < 2 || !ml307::Unsigned(fields.values[0], first) ||
        !ml307::Unsigned(fields.values[1], second))
      return;
    if (second == 0) {
      ready_ = socket_ = false;
      return;
    }
    if (fields.count < 3)
      return;
    const auto ip = fields.values[2];
    bool valid =
        !ip.empty() && ip.size() <= 45 && ip != "0.0.0.0" && ip != "::";
    for (char c : ip)
      valid &= (ml307::Hex(c) >= 0 || c == '.' || c == ':');
    ready_ = sim_ && registered_ && second == 1 && valid;
  } else if (kind == "+CCLK") {
    if (fields.count == 1 && fields.values[0].size() < clock_.size()) {
      clock_.fill(0);
      std::memcpy(clock_.data(), fields.values[0].data(),
                  fields.values[0].size());
    }
  } else if (kind == "+MIPOPEN") {
    if (fields.count != 2 || !ml307::Unsigned(fields.values[0], first) ||
        !ml307::Unsigned(fields.values[1], second)) {
      fault_ = true;
      return;
    }
    if (first == 0) {
      socket_ = second == 0;
      opened_ = socket_;
      error_ |= !socket_;
    }
  } else if (kind == "+MIPSEND") {
    if (fields.count != 2 || !ml307::Unsigned(fields.values[0], first) ||
        !ml307::Unsigned(fields.values[1], second)) {
      fault_ = true;
      return;
    }
    if (first == 0) {
      sent_ = second == expected_send_;
      error_ |= !sent_;
    }
  } else if (kind == "+MIPSTATE") {
    if (fields.count == 5 && ml307::Unsigned(fields.values[0], first) &&
        first == 0) {
      initial_ = fields.values[4] == "INITIAL";
      state_known_ = true;
    }
  } else if (kind == "+MIPCLOSE") {
    if (fields.count >= 1 && ml307::Unsigned(fields.values[0], first) &&
        first == 0) {
      socket_ = false;
      closed_ = true;
    }
  } else if (kind == "+MIPURC") {
    if (fields.count < 2 || !ml307::Unsigned(fields.values[1], first)) {
      fault_ = true;
      return;
    }
    if (first != 0)
      return;
    if (fields.values[0] == "disconn") {
      socket_ = false;
      return;
    }
    if (fields.values[0] == "drop") {
      fault_ = true; // TCP 字节已丢失，必须放弃当前 TLS 会话。
      return;
    }
    if (fields.values[0] != "rtcp")
      return;
    uint8_t data[2048];
    size_t count = 0;
    if (!socket_)
      return; // 丢弃跨固件重启后旧连接的迟到数据，绝不交给新 TLS 会话。
    if (!ml307::TcpPayload(fields, data, sizeof(data), count) ||
        count > received_.size() - size_) {
      fault_ = true;
      return;
    }
    for (size_t i = 0; i < count; ++i)
      received_[(read_ + size_ + i) % received_.size()] = data[i];
    size_ += count;
  }
}

bool Ml307Network::Wait(bool &flag, unsigned timeout_ms) {
  const auto until = Deadline(timeout_ms);
  while (!flag && !error_ && !fault_ && Remaining(until))
    if (!Pump(Remaining(until)))
      return false;
  return flag && !error_ && !fault_;
}

bool Ml307Network::Command(std::string_view text, unsigned timeout_ms) {
  if (fault_ || text.empty() || text.size() > 2048 ||
      text.find_first_of("\r\n") != text.npos)
    return false;
  ok_ = error_ = false;
  if (uart_write_bytes(kUart, text.data(), text.size()) != int(text.size()) ||
      uart_write_bytes(kUart, "\r\n", 2) != 2) {
    fault_ = true;
  } else if (Wait(ok_, timeout_ms)) {
    return true;
  } else if (error_ && !fault_) {
    // ERROR 是完整响应（例如关闭未打开的 socket）；由调用方决定是否允许。
    return false;
  } else {
    // 超时后标记流不同步，后续命令不能消费前一个命令迟到的 OK。
    fault_ = true;
  }
  ready_ = socket_ = false;
  return false;
}

bool Ml307Network::Start() {
  const std::lock_guard<std::mutex> lock(start_mutex_);
  if (leased_)
    return false;
  if (!initialized_) {
    if (dtr_ >= 0) {
      gpio_config_t pin{};
      pin.pin_bit_mask = UINT64_C(1) << dtr_;
      pin.mode = GPIO_MODE_OUTPUT;
      if (gpio_config(&pin) != ESP_OK ||
          gpio_set_level(gpio_num_t(dtr_), 0) != ESP_OK)
        return false;
    }
    uart_config_t cfg{};
    cfg.baud_rate = 921600;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_param_config(kUart, &cfg) != ESP_OK ||
        uart_set_pin(kUart, tx_, rx_, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) !=
            ESP_OK ||
        uart_driver_install(kUart, 16384, 0, 32, &uart_events_, 0) != ESP_OK)
      return false;
    initialized_ = true;
  }
  ready_ = sim_ = registered_ = socket_ = false;
  const bool detected = ml307::ConfigureBaud(
      [&](int baud) {
        if (uart_set_baudrate(kUart, baud) != ESP_OK)
          return false;
        vTaskDelay(pdMS_TO_TICKS(250));
        if (uart_flush_input(kUart) != ESP_OK)
          return false;
        xQueueReset(uart_events_);
        fault_ = false;
        line_size_ = read_ = size_ = 0;
        return true;
      },
      [&] { return Command("AT", 1500); },
      [&] { return Command("AT+IPR=921600", 2000); });
  if (!detected || !Command("ATE0") || !Command("AT+CPIN?") || !sim_ ||
      !Command("AT+CEREG=2"))
    return false;
  // 使用本模组已配置的 SIM 运营商自动 APN，不写入猜测的 PPP/拨号命令。
  const auto until = Deadline(60000);
  while (Remaining(until)) {
    if (!Command("AT+CEREG?") || !Command("AT+MIPCALL?"))
      return false;
    if (ready_)
      return network_handoff_publish("ml307", "", "", "");
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
  ESP_LOGW(kTag, "SIM/PDP not ready");
  return false;
}

bool Ml307Network::Connected() {
  const std::unique_lock<std::mutex> lock(start_mutex_, std::try_to_lock);
  if (!lock.owns_lock() || !initialized_ || fault_)
    return false;
  (void)Pump(0);
  return ready_;
}

bool Ml307Network::SynchronizeClock() {
  if (!Connected() || leased_)
    return false;
  clock_.fill(0);
  if (!Command("AT+CCLK?"))
    return false;
  int year, month, day, hour, minute, second, zone, consumed = 0;
  char sign = 0;
  if (sscanf(clock_.data(), "%2d/%2d/%2d,%2d:%2d:%2d%c%2d%n", &year, &month,
             &day, &hour, &minute, &second, &sign, &zone, &consumed) != 8 ||
      consumed != int(std::strlen(clock_.data())) || year < 24 || year > 99 ||
      month < 1 || month > 12 || day < 1 || hour < 0 || hour > 23 ||
      minute < 0 || minute > 59 || second < 0 || second > 59 ||
      (sign != '+' && sign != '-') || zone < 0 || zone > 56)
    return false;
  const int full_year = 2000 + year;
  auto leap = [](int y) {
    return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
  };
  const int days_per_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (day > days_per_month[month - 1] + (month == 2 && leap(full_year)))
    return false;
  int64_t days = day - 1;
  for (int y = 1970; y < full_year; ++y)
    days += 365 + leap(y);
  for (int m = 1; m < month; ++m)
    days += days_per_month[m - 1] + (m == 2 && leap(full_year));
  timeval time{};
  time.tv_sec = days * 86400 + hour * 3600 + minute * 60 + second -
                (sign == '+' ? 1 : -1) * zone * 15 * 60;
  return settimeofday(&time, nullptr) == 0;
}

bool Ml307Network::Open(const char *host, int port) {
  if (!host || !ml307::Hostname(host) || port < 1 || port > 65535 ||
      !Connected())
    return false;
  // 固定 socket 0，先关闭跨 Base/App 重启后可能遗留的模组连接。
  state_known_ = false;
  if (!Command("AT+MIPSTATE=0") || !Wait(state_known_, 5000))
    return false;
  if (!initial_)
    Close();
  if (fault_)
    return false;
  socket_ = opened_ = false;
  read_ = size_ = 0;
  if (!Command("AT+MIPCFG=\"ssl\",0,0,0") ||
      !Command("AT+MIPCFG=\"encoding\",0,1,1"))
    return false;
  char command[320];
  const int written =
      snprintf(command, sizeof(command), "AT+MIPOPEN=0,\"TCP\",\"%s\",%d,30,0",
               host, port);
  if (written < 0 || written >= int(sizeof(command)) || !Command(command))
    return false;
  return Wait(opened_, 30000);
}

void Ml307Network::Close() {
  if (initialized_ && !fault_) {
    closed_ = false;
    if (Command("AT+MIPCLOSE=0") && !Wait(closed_, 10000))
      fault_ = true;
  }
  socket_ = false;
  read_ = size_ = 0;
}

int Ml307Network::Send(const unsigned char *data, size_t length) {
  if (!socket_ || fault_ || !data)
    return -1;
  // ML307 HEX 发送大小与原生上游相同；不因 TLS 记录大小分配巨型 AT 字符串。
  const size_t count = std::min(length, size_t(730));
  char command[1536];
  const int prefix =
      snprintf(command, sizeof(command), "AT+MIPSEND=0,%u,", unsigned(count));
  if (prefix < 0 || size_t(prefix) + count * 2 >= sizeof(command))
    return -1;
  static constexpr char hex[] = "0123456789ABCDEF";
  for (size_t i = 0; i < count; ++i) {
    command[prefix + i * 2] = hex[data[i] >> 4];
    command[prefix + i * 2 + 1] = hex[data[i] & 15];
  }
  command[prefix + count * 2] = 0;
  sent_ = false;
  expected_send_ = count;
  if (!Command(command, 5000) || !Wait(sent_, 5000))
    return -1;
  return int(count);
}

int Ml307Network::Receive(unsigned char *data, size_t length,
                          unsigned timeout_ms) {
  const auto until = Deadline(timeout_ms);
  while (!size_ && socket_ && !fault_ && Remaining(until))
    if (!Pump(Remaining(until)))
      return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
  if (fault_)
    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
  if (!size_)
    return socket_ ? MBEDTLS_ERR_SSL_TIMEOUT : 0;
  const size_t count = std::min(size_, length);
  for (size_t i = 0; i < count; ++i)
    data[i] = received_[(read_ + i) % received_.size()];
  read_ = (read_ + count) % received_.size();
  size_ -= count;
  return int(count);
}

struct Ml307Network::Session {
  Ml307Network &modem;
  mbedtls_ssl_context ssl{};
  mbedtls_ssl_config config{};
  bool owns = false;
  int64_t deadline = 0;
  explicit Session(Ml307Network &network) : modem(network) {
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&config);
  }
  ~Session() {
    Close();
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&config);
  }
  void Close() {
    if (owns) {
      modem.Close();
      modem.leased_ = false;
      owns = false;
    }
  }
  static Session &Get(esp_transport_handle_t t) {
    return *static_cast<Session *>(esp_transport_get_context_data(t));
  }
  static int BioSend(void *arg, const unsigned char *data, size_t size) {
    auto &self = *static_cast<Session *>(arg);
    if (!Remaining(self.deadline))
      return MBEDTLS_ERR_SSL_TIMEOUT;
    const int count = self.modem.Send(data, size);
    return count < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : count;
  }
  static int BioRead(void *arg, unsigned char *data, size_t size) {
    auto &self = *static_cast<Session *>(arg);
    return self.modem.Receive(data, size, Remaining(self.deadline));
  }
  static int Connect(esp_transport_handle_t t, const char *host, int port,
                     int timeout) {
    auto &s = Get(t);
    if (s.modem.leased_) {
      errno = EBUSY;
      return -1;
    }
    s.modem.leased_ = s.owns = true;
    s.deadline = Deadline(unsigned(std::clamp(timeout, 1, 60000)));
    mbedtls_ssl_free(&s.ssl);
    mbedtls_ssl_config_free(&s.config);
    mbedtls_ssl_init(&s.ssl);
    mbedtls_ssl_config_init(&s.config);
    if (psa_crypto_init() != PSA_SUCCESS || !s.modem.Open(host, port) ||
        mbedtls_ssl_config_defaults(&s.config, MBEDTLS_SSL_IS_CLIENT,
                                    MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT) != 0 ||
        esp_crt_bundle_attach(&s.config) != ESP_OK) {
      s.Close();
      return -1;
    }
    // 证书链、有效期、域名和 SNI 均在 ESP32 内验证；绝不沿用模组 auth=0。
    mbedtls_ssl_conf_authmode(&s.config, MBEDTLS_SSL_VERIFY_REQUIRED);
    if (mbedtls_ssl_setup(&s.ssl, &s.config) != 0 ||
        mbedtls_ssl_set_hostname(&s.ssl, host) != 0) {
      s.Close();
      return -1;
    }
    mbedtls_ssl_set_bio(&s.ssl, &s, BioSend, BioRead, nullptr);
    int result;
    do {
      result = mbedtls_ssl_handshake(&s.ssl);
    } while ((result == MBEDTLS_ERR_SSL_WANT_READ ||
              result == MBEDTLS_ERR_SSL_WANT_WRITE) &&
             Remaining(s.deadline));
    if (result != 0 || mbedtls_ssl_get_verify_result(&s.ssl) != 0) {
      ESP_LOGW(kTag, "TLS certificate/handshake rejected: -0x%x", -result);
      s.Close();
      return -1;
    }
    return 0;
  }
  static int Read(esp_transport_handle_t t, char *data, int size, int timeout) {
    auto &s = Get(t);
    if (!s.owns || size < 0)
      return -1;
    s.deadline = Deadline(unsigned(std::clamp(timeout, 1, 60000)));
    const int n =
        mbedtls_ssl_read(&s.ssl, reinterpret_cast<unsigned char *>(data), size);
    if (n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
      return 0;
    if (n < 0) {
      errno = n == MBEDTLS_ERR_SSL_TIMEOUT ? ETIMEDOUT : EIO;
      return -1;
    }
    return n;
  }
  static int Write(esp_transport_handle_t t, const char *data, int size,
                   int timeout) {
    auto &s = Get(t);
    if (!s.owns || size < 0)
      return -1;
    s.deadline = Deadline(unsigned(std::clamp(timeout, 1, 60000)));
    const int n = mbedtls_ssl_write(
        &s.ssl, reinterpret_cast<const unsigned char *>(data), size);
    if (n < 0) {
      errno = EIO;
      return -1;
    }
    return n;
  }
  static int PollRead(esp_transport_handle_t t, int timeout) {
    auto &s = Get(t);
    if (!s.owns)
      return -1;
    if (mbedtls_ssl_get_bytes_avail(&s.ssl))
      return 1;
    const auto until = Deadline(unsigned(std::clamp(timeout, 0, 60000)));
    do {
      if (s.modem.size_)
        return 1;
      if (!s.modem.Pump(std::min(Remaining(until), 50u)) || !s.modem.socket_)
        return -1;
    } while (Remaining(until));
    return 0;
  }
  static int PollWrite(esp_transport_handle_t t, int) {
    auto &s = Get(t);
    return s.owns && s.modem.socket_ && !s.modem.fault_ ? 1 : -1;
  }
};

esp_transport_handle_t Ml307Network::CreateTlsTransport() {
  auto *session = new (std::nothrow) Session(*this);
  if (!session)
    return nullptr;
  auto handle = esp_transport_init();
  if (!handle) {
    delete session;
    return nullptr;
  }
  esp_transport_set_context_data(handle, session);
  esp_transport_set_default_port(handle, 443);
  esp_transport_set_func(
      handle, Session::Connect, Session::Read, Session::Write,
      [](esp_transport_handle_t t) {
        Session::Get(t).Close();
        return 0;
      },
      Session::PollRead, Session::PollWrite,
      [](esp_transport_handle_t t) {
        delete &Session::Get(t);
        return 0;
      });
  return handle;
}
