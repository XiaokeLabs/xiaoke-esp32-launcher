#pragma once
#include "board.h"
#include "theme.hpp"
#include "sand_art.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <numeric>

namespace base_ui::sand {
inline constexpr int full = sizeof(pictures) / sizeof(pictures[0]);
inline constexpr int count = full + sizeof(halves) / sizeof(halves[0]);
inline constexpr int seed_count = count * count;
static_assert(seed_count <= UINT16_MAX);
inline constexpr int drawing = 36, hold = 8, sweep = 11, pour = 7;
inline constexpr int frames = drawing + hold + sweep + pour, tick_us = 50000;

struct Tint { uint16_t ink, body, dust; };
constexpr Tint tint(unsigned ink, unsigned body, unsigned dust) {
  return {rgb565(ink), rgb565(body), rgb565(dust)};
}
// Light and dark variants. Only the boot seed selects the hue, never the frame or picture.
inline constexpr Tint tints[][2] = {
    {tint(0x85471f, 0xd3984f, 0xe6c392), tint(0xffdf98, 0xd3984f, 0x965c32)}, // Sand
    {tint(0x00449e, 0x1e6ef4, 0x94c5ff), tint(0xbce4ff, 0x5cb8ff, 0x1564aa)}, // Blue
    {tint(0x006354, 0x00a993, 0x85d9c5), tint(0xb5ffea, 0x54dfcb, 0x007c6c)}, // Mint
    {tint(0x70208c, 0xb02fc2, 0xd9a6ee), tint(0xf6caff, 0xea8dff, 0x873a99)}, // Purple
    {tint(0x005778, 0x009dca, 0x8ed6ee), tint(0xc1f2ff, 0x6dd9ff, 0x007397)}, // Cyan
    {tint(0xa60e46, 0xe7124d, 0xffabc4), tint(0xffd1e6, 0xff8ac4, 0xad355c)}, // Pink
    {tint(0x333338, 0x6c6c70, 0xb5b5bc), tint(0xe5e5ea, 0xaeaeb2, 0x636366)}, // Graphite
};

inline constexpr Tint boot_tint(uint16_t motion, bool dark) {
  return tints[(motion - 1) % std::size(tints)][dark];
}

inline int phase_at(int64_t elapsed) {
  const int tick = (elapsed / tick_us) % (frames * count);
  const int frame = tick % frames;
  // The finished sketch needs only one flush while it is still.
  return frame > drawing && frame <= drawing + hold ? tick - frame + drawing : tick;
}

// A step coprime to the catalog size visits every sketch before looping.
inline int picture(uint16_t motion, int cycle) {
  int step = 1 + (motion - 1) / count;
  while (std::gcd(step, count) != 1) ++step;
  return ((motion - 1) % count + cycle * step) % count;
}

inline void draw(Board &b, int x, int y, int d, uint16_t fg, uint16_t bg, uint16_t motion, int phase) {
  const auto path_of = [](int id) { return id < full ? pictures[id] : halves[id - full]; };
  const int id = picture(motion, phase / frames);
  const Stroke *path = path_of(id);
  const int slots = id < full ? 18 : 9;
  const int frame = phase % frames;
  const bool mono = b.MonochromeDisplay();
  const auto [ink, body, dust] = mono ? Tint{fg, fg, fg} : boot_tint(motion, bg == 0);
  const auto grain = [&](int u, int v, uint16_t color) {
    if (unsigned(u) < unsigned(128 * d) && unsigned(v) < unsigned(128 * d))
      b.DisplayRect(x + u / 128, y + v / 128, 1, 1, color);
  };
  // Distribute time by stroke length. Regenerate the same grains at each
  // settled point so repainting the status text never disturbs the drawing.
  const auto samples = [d](Stroke p) {
    return (std::abs(p.cx - p.x) + std::abs(p.cy - p.y) +
            std::abs(p.end_x - p.cx) + std::abs(p.end_y - p.cy)) * d / 64;
  };
  int total = 0;
  for (int i = 0; i < slots; ++i) total += samples(path[i]);
  if (id >= full) total *= 2;
  int left = total * std::min(frame, drawing) / drawing;
  const int release = frame - drawing - hold;
  unsigned seed = motion;
  int u = path[0].x * d, v = path[0].y * d;
  for (int k = 0; k < 18 && left; ++k) {
    const auto &p = path[k % slots];
    const int n = samples(p);
    for (int i = 1; i <= n && left; ++i, --left) {
      const int t = i * 1024 / n, r = 1024 - t;
      const auto curve = [&](int a, int c, int e) {
        return ((r*r*a + 2*r*t*c + t*t*e) >> 10) * d >> 10;
      };
      u = curve(p.x, p.cx, p.end_x);
      if (k >= slots) u = 128 * d - u;
      v = curve(p.y, p.cy, p.end_y);
      seed = seed * 1664525u + 1013904223u;
      const int dx = int(seed >> 28) - 8, dy = int(seed >> 24 & 15) - 8;
      // Release the sand in the same order as the original pen strokes.
      if (release > 0) {
        const int fall = std::max(0, release - sweep * (total - left) / total);
        v += fall * fall * (15 + dy) * d / 2;
      }
      grain(u, v, ink);
      if (!mono) {
        grain(u + dx * d / 5, v + dy * d / 5, body);
        grain(u + dx * d / 2, v + dy * d / 2, dust);
      }
    }
  }
  // A short falling stream narrows above the tip and scatters on landing.
  if (frame >= drawing) {
    if (release <= sweep) return;
    // The next stream arrives while the last grains are still falling.
    const auto &start = path_of(picture(motion, phase / frames + 1))[0];
    u = start.x * d;
    v = start.y * d * (release - sweep) / pour;
  }
  for (int i = 0; i < 36; ++i) {
    const int age = (i * 13 + frame * 11) % 36;
    const int height = 32 - age * age / 38;
    seed = seed * 1664525u + 1013904223u;
    const int spread = int(seed >> 28) - 8;
    grain(u + spread * d / (1 + height / 3), v - height * std::min(d, v / 32), age % 3 ? body : dust);
  }
}
} // namespace base_ui::sand
