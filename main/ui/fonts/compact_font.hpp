#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#ifndef XIAOKE_LANGUAGE_FONT_DATA
#include "cjk12_compact_data.hpp"
#endif

namespace xiaoke_font {
// No heap, mutable cache or shared decoder state. Only the requested glyph's
// 18 original bytes leave this function, so concurrent canvases cannot race.
inline bool compact_glyph(size_t glyph, uint8_t output[18]) {
    if (!output || glyph >= kCompactGlyphs) return false;
    const size_t group = glyph / kCompactGroup;
    const auto offset = [](size_t index) -> size_t {
#ifdef XIAOKE_SPLIT_HUFFMAN_ROWS
        const auto *bytes = kCompactOffsets + index * 3;
        return bytes[0] | (size_t(bytes[1]) << 8) | (size_t(bytes[2]) << 16);
#else
        return kCompactOffsets[index];
#endif
    };
    const size_t first = offset(group);
    const size_t end = offset(group + 1);
    if (first >= end || end > sizeof(kCompactData)) return false;
    const size_t wanted = (glyph % kCompactGroup) * 12;
    size_t bit = first * 8;
    std::memset(output, 0, 18);
#ifdef XIAOKE_SPLIT_HUFFMAN_ROWS
    uint16_t previous = 0;
    constexpr size_t stride = kCompactCodeStride;
#else
    constexpr size_t stride = sizeof(kCompactCount) / sizeof(kCompactCount[0]);
#endif
    const auto decode = [&](size_t context) -> int {
        uint32_t code = 0;
#ifdef XIAOKE_HUFFMAN_ROW_BANDS
        size_t index = kCompactRowStart[context / stride];
#endif
        for (size_t length = 1; length < stride; ++length) {
            if (bit >= end * 8) return -1;
            code = (code << 1) | ((kCompactData[bit / 8] >> (7 - bit % 8)) & 1);
            ++bit;
            const size_t entry = context + length;
#ifdef XIAOKE_HUFFMAN_ROW_BANDS
            const auto count = kCompactCount[entry];
            if (code < count)
                return index + code < kCompactRowCount ? kCompactRows[index + code] : -1;
            code -= count;
            index += count;
#else
            if (code >= kCompactFirst[entry] && code - kCompactFirst[entry] < kCompactCount[entry]) {
                const size_t index = kCompactBase[entry] + code - kCompactFirst[entry];
                return index < sizeof(kCompactRows) / sizeof(kCompactRows[0])
                    ? kCompactRows[index] : -1;
            }
#endif
        }
        return -1;
    };
    for (size_t row = 0; row < wanted + 12; ++row) {
#ifdef XIAOKE_SPLIT_HUFFMAN_ROWS
        const size_t glyph_row = row % 12;
#ifdef XIAOKE_HUFFMAN_ROW_BANDS
        constexpr size_t bands = XIAOKE_HUFFMAN_ROW_BANDS;
#else
        constexpr size_t bands = 1;
#endif
        constexpr size_t segment_contexts = 1 + 16 * bands;
        const size_t band = glyph_row ? 1 + 16 * ((glyph_row - 1) * bands / 11) : 0;
        const int left = decode((band + (glyph_row ? ((previous >> 7) & 15) : 0)) * stride);
        const int right = decode((segment_contexts + band + (glyph_row ? ((previous >> 1) & 15) : 0)) * stride);
        if (left < 0 || right < 0) return false;
        const int pixels = (left << 7) | right;
        previous = pixels;
#else
        const int pixels = decode(0);
        if (pixels < 0) return false;
#endif
        if (row >= wanted) {
            const size_t position = (row - wanted) * 12;
            for (unsigned col = 0; col < 12; ++col)
                if (pixels & (1u << (11 - col))) output[(position + col) / 8] |= 0x80u >> ((position + col) % 8);
        }
    }
    return true;
}
} // namespace xiaoke_font
