#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace registration_audio {
inline bool ValidCode(const char *code) {
  if (!code) return false;
  for (int i = 0; i < 6; ++i)
    if (code[i] < '0' || code[i] > '9') return false;
  return code[6] == '\0';
}

struct Clip {
  const uint8_t *data = nullptr;
  unsigned samples = 0;
};

inline unsigned Word(const uint8_t *p) {
  return static_cast<unsigned>(p[0]) | (static_cast<unsigned>(p[1]) << 8);
}

inline bool ReadClips(const uint8_t *data, size_t size, Clip (&clips)[10]) {
  for (auto &clip : clips) {
    if (size < 4) return false;
    const unsigned samples = Word(data);
    const size_t bytes = 4 + samples / 2;
    if (!samples || bytes > size) return false;
    clip = {data + 2, samples};
    data += bytes;
    size -= bytes;
  }
  return size == 0;
}

template <typename Write, typename Continue>
bool Play(const uint8_t *data, size_t size, const char *code,
          Write write, Continue keep_playing) {
  constexpr int steps[] = {
      7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34,
      37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157,
      173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598,
      658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878,
      2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
      5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
      15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
  };
  constexpr int changes[] = {-1, -1, -1, -1, 2, 4, 6, 8};
  Clip clips[10];
  if (!ValidCode(code) || !ReadClips(data, size, clips)) return false;
  for (const char *digit = code; *digit; ++digit) {
    const auto &clip = clips[*digit - '0'];
    int previous = static_cast<int16_t>(Word(clip.data));
    int index = 0;
    unsigned used = 0;
    int16_t pcm[320];
    for (unsigned i = 0; i < clip.samples; ++i) {
      int current = previous;
      if (i != 0) {
        const unsigned p = i - 1;
        const int nibble = (clip.data[2 + p / 2] >> (4 * (p % 2))) & 15;
        const int step = steps[index];
        const int delta = (step >> 3) + ((nibble & 4) ? step : 0) +
                          ((nibble & 2) ? step >> 1 : 0) +
                          ((nibble & 1) ? step >> 2 : 0);
        current = std::clamp(previous + ((nibble & 8) ? -delta : delta),
                             -32768, 32767);
        index = std::clamp(index + changes[nibble & 7], 0, 88);
      }
      pcm[used++] = (previous + current) / 2;
      pcm[used++] = current;
      previous = current;
      if (used == 320 || i + 1 == clip.samples) {
        if (!keep_playing() || !write(pcm, used)) return false;
        used = 0;
      }
    }
  }
  return true;
}
} // namespace registration_audio
