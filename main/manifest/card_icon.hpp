#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <memory>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

// RGB565 palette followed by two row-major pixel indices per byte.
struct CardIcon {
  enum State : uint8_t { Unspecified, Missing, Available };
  State state = Unspecified;
  unsigned side = 0;
  std::shared_ptr<uint8_t[]> data;

  static constexpr size_t bytes(unsigned width) { return 32 + width * width / 2; }
  static constexpr size_t encoded_size(unsigned width) { return (bytes(width) + 2) / 3 * 4; }
  static constexpr unsigned sizes[] = {16, 32, 48, 64, 88, 112};

  uint16_t pixel(unsigned x, unsigned y) const {
    const unsigned i = y * side + x;
    const unsigned color = (data[32 + i / 2] >> (4 * (i % 2))) & 15;
    return data[2 * color] | uint16_t(data[2 * color + 1]) << 8;
  }

private:
  struct FreePixels {
    void operator()(uint8_t *p) const { std::free(p); }
  };
  using PixelBuffer = std::unique_ptr<uint8_t[], FreePixels>;

  static PixelBuffer pixel_buffer(size_t size) {
#ifdef ESP_PLATFORM
    // Page caches hold up to three batches. Preserve the internal heap for TLS
    // and Wi-Fi when the board provides external RAM.
    if (auto *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))
      return PixelBuffer(static_cast<uint8_t *>(p));
#endif
    return PixelBuffer(static_cast<uint8_t *>(std::malloc(size)));
  }

public:
  void parse(const char *encoded, unsigned wanted = 0) {
    *this = {};
    if (!encoded) return;
    if (!*encoded) { state = Missing; return; }
    const size_t length = std::strlen(encoded);
    unsigned width = 0;
    for (unsigned candidate : sizes)
      if (encoded_size(candidate) == length) width = candidate;
    if (!width) return;
    const size_t count = bytes(width);
    const size_t digits = (count * 8 + 5) / 6;
    for (size_t i = digits; i < length; ++i)
      if (encoded[i] != '=') return;
    auto decoded = pixel_buffer(count);
    if (!decoded) return;
    unsigned accumulator = 0, bits = 0;
    size_t index = 0;
    for (size_t i = 0; i < digits; ++i) {
      const char c = encoded[i];
      const int value = c >= 'A' && c <= 'Z' ? c - 'A'
                      : c >= 'a' && c <= 'z' ? c - 'a' + 26
                      : c >= '0' && c <= '9' ? c - '0' + 52
                      : c == '+' ? 62 : c == '/' ? 63 : -1;
      if (value < 0) return;
      accumulator = (accumulator << 6) | unsigned(value);
      bits += 6;
      if (bits >= 8) {
        bits -= 8;
        decoded[index++] = accumulator >> bits;
      }
    }
    if (index != count || (accumulator & ((1u << bits) - 1)) != 0) return;
    if (wanted && wanted != width) {
      bool supported = false;
      for (unsigned candidate : sizes) {
        if (candidate == wanted) supported = true;
      }
      if (!supported) return;
      auto fitted = pixel_buffer(bytes(wanted));
      if (!fitted) return;
      std::memcpy(fitted.get(), decoded.get(), 32);
      const auto *source = decoded.get() + 32;
      auto *dest = fitted.get() + 32;
      if (wanted > width) {
        // Center a small icon at native resolution on its corner color.
        const unsigned border = (wanted - width) / 2;
        std::memset(dest, (source[0] & 15) * 17, wanted * wanted / 2);
        for (unsigned y = 0; y < width; ++y)
          std::memcpy(dest + ((border + y) * wanted + border) / 2, source + y * width / 2, width / 2);
      } else {
        auto sample = [=](unsigned value) { return (2 * value + 1) * width / (2 * wanted); };
        for (unsigned y = 0; y < wanted; ++y) {
          const unsigned row = sample(y) * width;
          for (unsigned x = 0; x < wanted; x += 2) {
            const unsigned left = row + sample(x), right = row + sample(x + 1);
            const unsigned low = (source[left / 2] >> (4 * (left % 2))) & 15;
            const unsigned high = (source[right / 2] >> (4 * (right % 2))) & 15;
            dest[(y * wanted + x) / 2] = uint8_t(low | (high << 4));
          }
        }
      }
      decoded = std::move(fitted);
      width = wanted;
    }
    data = std::move(decoded);
    side = width;
    state = Available;
  }
};

// Maximum of the list and detail footprints for the board's actual layout.
unsigned device_card_icon_side();
