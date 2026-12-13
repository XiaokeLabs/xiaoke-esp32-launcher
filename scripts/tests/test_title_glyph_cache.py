#!/usr/bin/env python3
"""Verify native glyph validation and persistence across an offline restart."""
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]


class TitleGlyphCache(unittest.TestCase):
    def test_fetch_validate_and_read_after_restart(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            (folder / 'nvs.h').write_text(r'''
#pragma once
#include <cstddef>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using nvs_handle_t = int;
struct nvs_stats_t { size_t free_entries, available_entries; };
using esp_err_t = int;
constexpr int ESP_ERR_NVS_NOT_ENOUGH_SPACE = 4357;
inline int nvs_erase_all(nvs_handle_t) { return -1; }
constexpr int ESP_OK = 0, NVS_READONLY = 0, NVS_READWRITE = 1, NVS_READWRITE_PURGE = 2;
inline std::map<std::string, std::vector<unsigned char>> blobs;
inline size_t available = 300;
inline int nvs_open(const char *ns, int, nvs_handle_t *out) {
    if (std::strcmp(ns, "xk_title_v1") != 0) return -1;
    *out = 1;
    return ESP_OK;
}
inline int nvs_get_blob(nvs_handle_t, const char *key, void *p, size_t *length) {
    const auto it = blobs.find(key);
    if (it == blobs.end() || it->second.size() > *length) return -1;
    *length = it->second.size();
    std::memcpy(p, it->second.data(), *length);
    return ESP_OK;
}
inline int nvs_set_blob(nvs_handle_t, const char *key, const void *p, size_t length) {
    const auto *data = static_cast<const unsigned char *>(p);
    blobs[key] = {data, data + length};
    return ESP_OK;
}
inline int nvs_get_stats(const char *, nvs_stats_t *stats) { stats->free_entries = available + 126; stats->available_entries = available; return ESP_OK; }
inline int nvs_commit(nvs_handle_t) { return ESP_OK; }
inline void nvs_close(nvs_handle_t) {}
''')
            source = folder / 'test.cpp'
            source.write_text(r'''
#include "title_glyphs.hpp"
#include <cassert>

int main() {
    using namespace title_glyphs;
    constexpr uint32_t rare = 0x9f98;
    Cache online;
    assert(!online.find(rare, 18));
    online.request(rare, 18);
    online.request(rare, 18);
    online.request(rare, 22);
    assert(online.pending().count == 1 && online.pending().size == 18);
    const uint8_t accepted[] = {0x98, 0x9f, 0, 0, 4, 3, 4, 2, 0, 0, 0xff};
    Reply reply{};
    reply.length = sizeof(accepted);
    std::memcpy(reply.data, accepted, sizeof(accepted));

    auto invalid = reply;
    invalid.data[9] = 1; // literal run exceeds the record
    assert(!online.apply(online.pending(), invalid));
    invalid = reply;
    invalid.data[0] = 0x99; // reply contains a code point not in the request
    assert(!online.apply(online.pending(), invalid));
    assert(blobs.empty());

    assert(online.apply(online.pending(), reply));
    assert(blobs.size() == 1);
    Cache restarted;
    const Glyph *glyph = restarted.find(rare, 18);
    assert(glyph && glyph->size == 18 && glyph->data[1] == 0xff);
    assert(!restarted.find(rare, 22));

    available = 0;
    restarted.request(rare + 1, 18);
    reply.data[0] = 0x99;
    assert(restarted.apply(restarted.pending(), reply));
    assert(restarted.find(rare + 1, 18));
    assert(blobs.size() == 1); // retain free space for device settings
}
''')
            program = folder / 'test'
            subprocess.run(['c++', '-std=c++17', '-DESP_PLATFORM', '-I', folder,
                            '-I', ROOT / 'main/ui', source, '-o', program], check=True)
            subprocess.run([program], check=True)


if __name__ == '__main__':
    unittest.main()
