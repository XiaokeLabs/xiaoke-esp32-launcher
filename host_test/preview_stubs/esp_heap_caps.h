#pragma once
#ifndef HOST_TEST
#error "Preview stub is not firmware code"
#endif
#include <cstdlib>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
inline void *heap_caps_malloc(size_t bytes, unsigned caps) {
    if ((caps & MALLOC_CAP_SPIRAM) && std::getenv("XIAOKE_PREVIEW_NO_PSRAM")) return nullptr;
    return std::malloc(bytes);
}
inline void heap_caps_free(void *ptr) { std::free(ptr); }
