// Registry-only tests run with legacy partitions that have no display records.
#include "LocalAppDisplay.hpp"
namespace local_display {
bool summary(const InstalledAppRecord &, char *, size_t, char *, size_t) { return false; }
bool icon(const InstalledAppRecord &, CardIcon &) { return false; }
bool save_icon(const InstalledAppRecord &, const CardIcon &) { return false; }
}
