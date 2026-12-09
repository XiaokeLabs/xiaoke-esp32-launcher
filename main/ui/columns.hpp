#pragma once
#include <cstdint>
#include <cstring>
namespace terminal {
enum class Column : uint8_t {
  Installed,
  Mine,
  Latest,
  Curated,
  Downloads,
  System,
  Count
};
inline const char *column_id(Column c) {
  static constexpr const char *v[] = {
      "installed", "mine", "latest", "curated", "downloads", "system"};
  return v[unsigned(c) % unsigned(Column::Count)];
}
inline const char *column_title(Column c) {
  static constexpr const char *v[] = {"XIAOKE", "Mine", "Latest",
                                      "Community picks", "Downloads", "System information"};
  return v[unsigned(c) % unsigned(Column::Count)];
}
inline Column column_from(const char *id) {
  for (unsigned i = 0; i < unsigned(Column::Count); ++i)
    if (!strcmp(id, column_id(Column(i))))
      return Column(i);
  return Column::Count;
}
} // namespace terminal
