// Registry fixture for slots that have no reserved display storage.
#include "LocalAppDisplay.hpp"
namespace local_display {
bool read(const InstalledAppRecord &, InstalledDisplay &) { return false; }
WriteResult repair(const InstalledAppRecord &, const InstalledDisplay &, uint32_t) {
    return WriteResult::Unavailable;
}
}
