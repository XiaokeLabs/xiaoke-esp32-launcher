#pragma once
#include <cstddef>
#include <cstring>

inline void esp_fill_random(void *buffer, std::size_t size) {
    std::memset(buffer, 0x5a, size);
}
