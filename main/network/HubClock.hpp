#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <sys/time.h>

namespace hub_clock {

inline constexpr std::time_t kFirstValidUtc = 1704067200; // 2024-01-01 UTC
inline std::atomic<bool> synchronized{false};

inline std::time_t parse_date(const char *value) {
  if (!value || std::strlen(value) != 29)
    return 0;
  std::tm date{};
  const char *end = strptime(value, "%a, %d %b %Y %H:%M:%S GMT", &date);
  const int year = date.tm_year + 1900;
  if (!end || *end || year < 2024 || year >= 2100 || date.tm_mon < 0 ||
      date.tm_mon > 11 || date.tm_hour > 23 || date.tm_min > 59 ||
      date.tm_sec > 59)
    return 0;
  constexpr int month_starts[] = {0,   31,  59,  90,  120, 151, 181,
                                  212, 243, 273, 304, 334, 365};
  const bool leap = year % 4 == 0;
  const int month_start = month_starts[date.tm_mon];
  const int month_length = month_starts[date.tm_mon + 1] - month_start +
                           (leap && date.tm_mon == 1);
  if (date.tm_mday < 1 || date.tm_mday > month_length)
    return 0;
  const int days = (year - 1970) * 365 + (year - 1969) / 4 + month_start +
                   (leap && date.tm_mon > 1) + date.tm_mday - 1;
  if ((days + 4) % 7 != date.tm_wday) // 1970-01-01 was a Thursday.
    return 0;
  return static_cast<std::time_t>(int64_t{days} * 86400 + date.tm_hour * 3600 +
                                  date.tm_min * 60 + date.tm_sec);
}

class DateHeader {
public:
  void observe(const char *value) {
    utc_ = seen_ ? 0 : parse_date(value);
    seen_ = true;
  }

  std::time_t fallback(std::time_t current) const {
    return current < kFirstValidUtc ? utc_ : 0;
  }

  void use_if_unset() const {
    if (use_if_unset(std::time(nullptr), [](std::time_t utc) {
          const timeval time{utc, 0};
          return settimeofday(&time, nullptr) == 0;
        }))
      synchronized = true;
  }

  template <class SetClock>
  bool use_if_unset(std::time_t current, SetClock set_clock) const {
    const auto utc = fallback(current);
    return utc && set_clock(utc);
  }

private:
  std::time_t utc_ = 0;
  bool seen_ = false;
};

} // namespace hub_clock
