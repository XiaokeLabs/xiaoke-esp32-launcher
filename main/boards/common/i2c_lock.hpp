#pragma once
#include <mutex>
// One lock for masked updates across independent device handles on Base buses.
namespace base_i2c { inline std::mutex registers_mutex; }
