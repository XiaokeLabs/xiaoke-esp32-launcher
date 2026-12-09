#pragma once

#include "card_icon.hpp"

inline void preview_app_icon(const char *id, CardIcon &out) {
    out = {};
    if (!id || !*id) return;

    // Draw synthetic artwork at the largest preview size.
    unsigned seed = 0;
    for (const char *ch = id; *ch; ++ch) seed = seed * 31u + static_cast<unsigned char>(*ch);
    constexpr unsigned side = 112;
    out.side = side;
    out.state = CardIcon::Available;
    out.data.reset(new uint8_t[CardIcon::bytes(side)]{});

    constexpr uint16_t accent[] = {0x3c9e, 0x262d, 0xa317, 0xec88, 0x653a, 0xd451};
    const uint16_t palette[] = {0x18e5, accent[(seed / 7) % 6], 0xffff};
    for (unsigned i = 0; i < 3; ++i) {
        out.data[2 * i] = static_cast<uint8_t>(palette[i]);
        out.data[2 * i + 1] = static_cast<uint8_t>(palette[i] >> 8);
    }
    for (unsigned y = 0; y < side; ++y) {
        for (unsigned x = 0; x < side; ++x) {
            if (x < 18 || x >= 94 || y < 18 || y >= 94) continue;
            const bool stripe = ((x + (seed % 3 + 1) * y) / 12) % 5 == 0;
            const unsigned index = y * side + x;
            out.data[32 + index / 2] |= (stripe ? 2 : 1) << (4 * (index % 2));
        }
    }
}
