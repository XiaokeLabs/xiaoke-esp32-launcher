#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

#ifdef ESP_PLATFORM
#include "../app_manager/NvsCacheBudget.hpp"
#endif

namespace title_glyphs {

inline constexpr size_t batch_size = 16;
inline constexpr size_t max_bitmap = 272;
inline constexpr size_t record_header = 9;

struct Request {
  uint8_t size = 0;
  uint8_t count = 0;
  uint32_t codepoints[batch_size]{};
};

struct Reply {
  size_t length = 0;
  uint8_t data[batch_size * (record_header + max_bitmap)]{};
};

struct Glyph {
  uint32_t codepoint = 0;
  uint16_t length = 0;
  uint8_t size = 0, width = 0, top = 0, bottom = 0;
  std::array<uint8_t, max_bitmap> data{};

  bool valid() const {
    if (size != 12 && size != 18 && size != 22 && size != 28 && size != 32) return false;
    if (codepoint < 0x80 || codepoint > 0x10ffff || width == 0 || width > size ||
        top >= bottom || bottom > size || !length || length > data.size()) return false;
    // The original atlas's literal/zero byte runs must cover the glyph cell.
    const unsigned bytes = (unsigned(width) * (bottom - top) + 3) / 4;
    unsigned expanded = 0;
    for (size_t i = 0; i < length;) {
      const auto run = data[i++];
      const unsigned count = (run & 127) + 1;
      if (!(run & 128)) {
        if (i + count > length) return false;
        i += count;
      }
      expanded += count;
      if (expanded > bytes) return false;
    }
    return expanded == bytes;
  }
};

class Cache {
public:
  const Glyph *find(uint32_t cp, uint8_t size) {
    load();
    for (auto &entry : entries_) {
      if (entry.glyph.codepoint == cp && entry.glyph.size == size) {
        entry.used = ++clock_;
        return &entry.glyph;
      }
    }
    return nullptr;
  }

  void request(uint32_t cp, uint8_t size) {
    if (cp < 0x80 || pending_.count == batch_size ||
        (pending_.count && pending_.size != size)) return;
    for (const auto &known : unavailable_)
      if (known.codepoint == cp && known.size == size) return;
    if (std::find(pending_.codepoints, pending_.codepoints + pending_.count, cp) !=
        pending_.codepoints + pending_.count) return;
    pending_.size = size;
    pending_.codepoints[pending_.count++] = cp;
  }

  const Request &pending() const { return pending_; }
  void clear_pending() { pending_ = {}; }

  bool apply(const Request &request, const Reply &reply) {
    if (!request.count || request.count > batch_size || reply.length > sizeof(reply.data)) return false;
    std::unique_ptr<Glyph[]> parsed(new (std::nothrow) Glyph[request.count]{});
    if (!parsed) return false;
    size_t offset = 0;
    while (offset < reply.length) {
      if (reply.length - offset < record_header) return false;
      const uint8_t *p = reply.data + offset;
      const uint32_t cp = uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
      const auto *end = request.codepoints + request.count;
      const auto *match = std::find(request.codepoints, end, cp);
      if (match == end) return false;
      auto &glyph = parsed[size_t(match - request.codepoints)];
      if (glyph.codepoint) return false;
      glyph.codepoint = cp;
      glyph.size = request.size;
      glyph.width = p[4]; glyph.top = p[5]; glyph.bottom = p[6];
      glyph.length = uint16_t(p[7]) | uint16_t(p[8]) << 8;
      offset += record_header;
      if (glyph.length > glyph.data.size() || glyph.length > reply.length - offset) return false;
      memcpy(glyph.data.data(), reply.data + offset, glyph.length);
      if (!glyph.valid()) return false;
      offset += glyph.length;
    }
    load();
    for (size_t i = 0; i < request.count; ++i) {
      if (parsed[i].codepoint)
        store(parsed[i]);
      else
        unavailable_[unavailable_cursor_++ % unavailable_.size()] = {request.codepoints[i], request.size};
    }
    return true;
  }

private:
  struct Entry { Glyph glyph; uint32_t used = 0; };
  struct Unavailable { uint32_t codepoint = 0; uint8_t size = 0; };
  // At most 24 individually replaceable glyph records in the settings store.
  std::array<Entry, 24> entries_{};
  std::array<Unavailable, 24> unavailable_{};
  size_t unavailable_cursor_ = 0;
  uint32_t clock_ = 0;
  bool loaded_ = false;
  Request pending_{};

  void load() {
    if (loaded_) return;
    loaded_ = true;
#ifdef ESP_PLATFORM
    nvs_handle_t handle;
    if (nvs_open("xk_title_v1", NVS_READONLY, &handle) != ESP_OK) return;
    for (size_t i = 0; i < entries_.size(); ++i) {
      auto &entry = entries_[i];
      char key[5];
      snprintf(key, sizeof(key), "g%02u", unsigned(i));
      size_t length = sizeof(Glyph);
      if (nvs_get_blob(handle, key, &entry.glyph, &length) != ESP_OK ||
          length != offsetof(Glyph, data) + entry.glyph.length || !entry.glyph.valid()) {
        entry = {};
        continue;
      }
      entry.used = ++clock_;
    }
    nvs_close(handle);
#endif
  }

  void store(const Glyph &glyph) {
    if (find(glyph.codepoint, glyph.size)) return;
    const auto slot = std::min_element(entries_.begin(), entries_.end(),
        [](const Entry &a, const Entry &b) { return a.used < b.used; });
    *slot = {glyph, ++clock_};
#ifdef ESP_PLATFORM
    const size_t length = offsetof(Glyph, data) + glyph.length;
    // Keep free NVS entries available for network and device state. RAM
    // rendering still works if the optional persistent cache is full.
    if (!nvs_cache::can_cache(length))
      return;
    nvs_handle_t handle;
    if (nvs_open("xk_title_v1", NVS_READWRITE, &handle) != ESP_OK) return;
    char key[5];
    snprintf(key, sizeof(key), "g%02u", unsigned(slot - entries_.begin()));
    if (nvs_set_blob(handle, key, &glyph, length) == ESP_OK)
      (void)nvs_commit(handle);
    nvs_close(handle);
#endif
  }
};

inline Cache cache;

}  // namespace title_glyphs
