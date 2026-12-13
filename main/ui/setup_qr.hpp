#pragma once

#include "board.h"
#include "preview_elements.hpp"
#include "qr/qrcodegen.h"
#include <cstdio>
#include <cstring>

namespace base_ui {
// UI-owned, stack-bounded. No QR payload, bitmap or credential survives a frame.
class SetupQR {
 public:
  static constexpr int quiet = 4;
  static constexpr int min_pitch = 2;
  static constexpr int min_side = (21 + 2 * quiet) * min_pitch;

  bool wifi(const char *ssid) {
    if (!ssid || !*ssid || strlen(ssid) > 32) return false;
    char escaped[65];
    char *out = escaped;
    for (const char *p = ssid; *p; ++p) {
      if (strchr("\\;,:\"", *p)) *out++ = '\\';
      *out++ = *p;
    }
    *out = 0;
    return encode("WIFI:T:nopass;S:%s;;", escaped);
  }

  bool registration(const char *origin, const char *code, uint32_t expires_at) {
    if (!origin || strncmp(origin, "https://", 8) || !origin[8] ||
        strpbrk(origin + 8, "/?#@\\ \t\r\n") ||
        expires_at < 1000000000 || !code || strlen(code) != 6 || strspn(code, "0123456789") != 6)
      return false;
    // The production URL stays within version 4-M (62 bytes), including UTC expiry.
    return encode("%s/account/?view=devices#r=%s.%lu", origin, code, static_cast<unsigned long>(expires_at));
  }

  int modules() const { return qrcodegen_getSize(matrix_) + 2 * quiet; }

  void draw(Board &board, int x, int y, int pitch) const {
    const int side = modules() * pitch;
    preview_element("setup-qr", x, y, side, side, "", pitch);
    board.DisplayRect(x, y, side, side, 0xffff);
    const int size = qrcodegen_getSize(matrix_);
    for (int row = 0; row < size; ++row) {
      for (int col = 0; col < size;) {
        if (!qrcodegen_getModule(matrix_, col, row)) {
          ++col;
          continue;
        }
        const int start = col++;
        while (col < size && qrcodegen_getModule(matrix_, col, row)) ++col;
        board.DisplayRect(x + (quiet + start) * pitch, y + (quiet + row) * pitch,
                          (col - start) * pitch, pitch, 0);
      }
    }
  }

 private:
  static constexpr int max_version = 6;
  uint8_t matrix_[qrcodegen_BUFFER_LEN_FOR_VERSION(max_version)];

  template<class... Args>
  bool encode(const char *format, Args... args) {
    uint8_t data[sizeof(matrix_)];
    const int n = snprintf(reinterpret_cast<char *>(data), sizeof(data), format, args...);
    return n > 0 && size_t(n) < sizeof(data) &&
           qrcodegen_encodeBinary(data, n, matrix_, qrcodegen_Ecc_MEDIUM,
                                  1, max_version, qrcodegen_Mask_AUTO, true);
  }
};
} // namespace base_ui
