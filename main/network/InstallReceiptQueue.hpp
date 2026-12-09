#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

// Bounded, durable at-least-once receipts. A device binding change discards the
// previous scope so an offline result cannot be attributed to another account.
namespace install_receipts {
struct Receipt {
  char event_id[65]{};
  char app_id[64]{};
  char version[32]{};
  char sha256[65]{};
  char board[128]{};
};
struct Queue {
  uint32_t version = 2;
  uint32_t count = 0;
  char scope[65]{};
  Receipt items[8]{};
  // The board code is normally identical for every receipt in a device's
  // queue. Keep the first one, then only the per-install fields of later rows.
  static constexpr size_t row_bytes = offsetof(Receipt, board);
  static_assert(std::is_standard_layout_v<Receipt> && std::is_trivially_copyable_v<Receipt>);
  size_t pack() {
    const size_t header = offsetof(Queue, items);
    for (uint32_t i = 1; i < count; ++i)
      if (std::strcmp(items[i].board, items[0].board))
        return header + count * sizeof(Receipt); // Preserve mixed legacy rows.
    version = 3;
    auto *tail = reinterpret_cast<uint8_t *>(this) + header + sizeof(Receipt);
    for (uint32_t i = 1; i < count; ++i)
      std::memmove(tail + (i - 1) * row_bytes, &items[i], row_bytes);
    return header + sizeof(Receipt) + (count - 1) * row_bytes;
  }
  bool unpack(size_t bytes) {
    if (count > 8) return false;
    const size_t header = offsetof(Queue, items);
    if (version == 2)
      return bytes == sizeof(Queue) || bytes == header + count * sizeof(Receipt);
    if (version != 3 || !count ||
        bytes != header + sizeof(Receipt) + (count - 1) * row_bytes) return false;
    auto *rows = reinterpret_cast<uint8_t *>(this) + header;
    const auto *tail = rows + sizeof(Receipt);
    for (uint32_t i = count - 1; i > 0; --i) {
      std::memmove(rows + i * sizeof(Receipt), tail + (i - 1) * row_bytes, row_bytes);
      std::memcpy(items[i].board, items[0].board, sizeof(items[0].board));
    }
    version = 2;
    return true;
  }
  static bool hex64(const char *p) {
    for (size_t i = 0; i < 64; ++i)
      if (!((p[i] >= '0' && p[i] <= '9') ||
            (p[i] >= 'a' && p[i] <= 'f') ||
            (p[i] >= 'A' && p[i] <= 'F'))) return false;
    return p[64] == 0;
  }
  template <size_t N> static bool text(const char (&p)[N]) {
    return p[0] && std::memchr(p, 0, N);
  }
  bool valid() const {
    if (version != 2 || count > 8 || !hex64(scope)) return false;
    for (uint32_t i = 0; i < count; ++i) {
      const auto &r = items[i];
      if (!hex64(r.event_id) || !hex64(r.sha256) || !text(r.app_id) ||
          !text(r.version) || !text(r.board)) return false;
    }
    return true;
  }
  void bind(const char *token_scope) {
    if (!valid() || std::strcmp(scope, token_scope)) {
      *this = Queue{};
      std::memcpy(scope, token_scope, sizeof(scope));
    }
  }
  void pop() {
    if (!count) return;
    for (uint32_t i = 1; i < count; ++i) items[i - 1] = items[i];
    items[--count] = Receipt{};
  }
  void push(const Receipt &r) {
    if (count == 8) pop();
    items[count++] = r;
  }
  bool contains(const char *event) const {
    for (uint32_t i = 0; i < count; ++i)
      if (!std::strcmp(items[i].event_id, event)) return true;
    return false;
  }
};
} // namespace install_receipts
